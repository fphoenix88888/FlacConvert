#include "conversion.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace {
const QList<Profile> builtins = {
    {"hi-res", 192000, 24, 5},
    {"source", 0, 0, 5},
    {"cd", 44100, 16, 5},
    {"studio", 96000, 24, 8},
};

QByteArray run(const QString &name, const QStringList &args, QString &error)
{
    const QDir application(QCoreApplication::applicationDirPath());
    QString filename = name;
#ifdef Q_OS_WIN
    filename += ".exe";
#endif
    QString executable;
#ifdef Q_OS_MACOS
    executable = application.absoluteFilePath("../Resources/ffmpeg/" + filename);
#endif
    if (!QFileInfo(executable).isFile() || !QFileInfo(executable).isExecutable())
        executable = application.absoluteFilePath("../lib/flac-convert/ffmpeg/" + filename);
    if (!QFileInfo(executable).isFile() || !QFileInfo(executable).isExecutable())
        executable = application.absoluteFilePath(filename);
    if (!QFileInfo(executable).isFile() || !QFileInfo(executable).isExecutable()) {
        const QString external = qEnvironmentVariable("FLAC_CONVERT_FFMPEG_DIR");
        if (!external.isEmpty())
            executable = QDir(external).absoluteFilePath(filename);
    }
    if (!QFileInfo(executable).isFile() || !QFileInfo(executable).isExecutable())
        executable = QStandardPaths::findExecutable(name);
    if (executable.isEmpty()) {
        error = QString("找不到 %1").arg(name);
        return {};
    }
    QProcess process;
    process.start(executable, args);
    if (!process.waitForStarted()) {
        error = process.errorString();
        return {};
    }
    process.closeWriteChannel();
    if (!process.waitForFinished(-1) || process.exitStatus() != QProcess::NormalExit
        || process.exitCode() != 0) {
        error = QString::fromUtf8(process.readAllStandardError()).trimmed();
        if (error.isEmpty())
            error = process.errorString();
        return {};
    }
    return process.readAllStandardOutput();
}

QList<Profile> customProfiles()
{
    QList<Profile> result;
    const auto array = QJsonDocument::fromJson(QSettings().value("profiles").toByteArray()).array();
    for (const auto &value : array) {
        const auto item = value.toObject();
        result.append({item["name"].toString(), item["rate"].toInt(),
                       item["bits"].toInt(), item["compression"].toInt()});
    }
    return result;
}

QJsonArray streams(const QJsonObject &probe, const QString &type)
{
    QJsonArray result;
    const auto list = probe["streams"].toArray();
    for (const auto &value : list) {
        const auto stream = value.toObject();
        if (stream["codec_type"].toString() == type)
            result.append(stream);
    }
    return result;
}

QJsonArray covers(const QJsonObject &probe)
{
    QJsonArray result;
    const auto list = streams(probe, "video");
    for (const auto &value : list) {
        if (value.toObject()["disposition"].toObject()["attached_pic"].toInt())
            result.append(value);
    }
    return result;
}

void compareTags(const QJsonObject &source, const QJsonObject &destination,
                 const QString &scope, QStringList &issues)
{
    const auto original = source["tags"].toObject();
    const auto actual = destination["tags"].toObject();
    for (auto it = original.begin(); it != original.end(); ++it) {
        bool preserved = false;
        for (auto tag = actual.begin(); tag != actual.end(); ++tag) {
            if (tag.key().compare(it.key(), Qt::CaseInsensitive) == 0 && tag.value() == it.value()) {
                preserved = true;
                break;
            }
        }
        if (!preserved)
            issues.append(scope + " / " + it.key());
    }
}

QString publish(const QString &source, const QString &target, bool overwrite)
{
    if (!overwrite) {
        QFile staged(source);
        return staged.rename(target) ? QString{} : staged.errorString();
    }
    QFile staged(source);
    QSaveFile destination(target);
    if (!staged.open(QIODevice::ReadOnly))
        return staged.errorString();
    if (!destination.open(QIODevice::WriteOnly))
        return destination.errorString();
    while (!staged.atEnd()) {
        const auto chunk = staged.read(1024 * 1024);
        if (chunk.isEmpty())
            return staged.errorString();
        if (destination.write(chunk) != chunk.size())
            return destination.errorString();
    }
    return destination.commit() ? QString{} : destination.errorString();
}
}

void initialize()
{
    QCoreApplication::setOrganizationName("FlacConvert");
    QCoreApplication::setApplicationName("FlacConvert");
}

QList<Profile> profiles()
{
    return builtins + customProfiles();
}

bool setProfile(const Profile &profile, bool remove, QString &error)
{
    for (const auto &builtin : builtins) {
        if (builtin.name == profile.name) {
            error = "內建設定檔名稱不能修改";
            return false;
        }
    }
    const QString config = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (config.isEmpty() || !QDir().mkpath(config)) {
        error = "無法建立設定檔資料夾";
        return false;
    }
    QLockFile lock(QDir(config).filePath("profiles.lock"));
    if (!lock.tryLock(3000)) {
        error = "無法取得設定檔寫入權限";
        return false;
    }
    auto custom = customProfiles();
    const auto count = custom.removeIf([&](const Profile &p) { return p.name == profile.name; });
    if (remove && !count) {
        error = "找不到自訂設定檔";
        return false;
    }
    if (!remove) {
        const bool validRate = profile.sampleRate == 0
            || (profile.sampleRate >= 1000 && profile.sampleRate <= 655350);
        if (profile.name.trimmed().isEmpty() || !validRate
            || (profile.bits != 0 && profile.bits != 16 && profile.bits != 24)
            || profile.compression < 0 || profile.compression > 12) {
            error = "請檢查設定檔名稱、取樣率、位元深度和壓縮等級";
            return false;
        }
        custom.append(profile);
    }
    QJsonArray array;
    for (const auto &p : custom)
        array.append(QJsonObject{{"name", p.name}, {"rate", p.sampleRate},
                                 {"bits", p.bits}, {"compression", p.compression}});
    QSettings settings;
    settings.setValue("profiles", QJsonDocument(array).toJson(QJsonDocument::Compact));
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        error = "無法儲存設定檔";
        return false;
    }
    return true;
}

QJsonObject inspect(const QString &file, QString &error)
{
    if (!QFileInfo(file).isFile()) {
        error = QString("找不到檔案：%1").arg(file);
        return {};
    }
    const auto data = run("ffprobe", {"-v", "error", "-show_format", "-show_streams",
        "-show_chapters", "-show_programs", "-of", "json", QFileInfo(file).absoluteFilePath()}, error);
    if (!error.isEmpty())
        return {};
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(data, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject())
        error = "無法解析 ffprobe 的 JSON";
    return document.object();
}

QString exportMetadata(const QString &file, const QJsonObject &metadata)
{
    QSaveFile output(file);
    const auto data = QJsonDocument(metadata).toJson();
    if (!output.open(QIODevice::WriteOnly) || output.write(data) != data.size() || !output.commit())
        return output.errorString();
    return {};
}

Result convert(const QString &file, const Profile &profile, bool json,
               const ResolveConflict &resolve)
{
    Result result;
    const QFileInfo input(file);
    const auto original = inspect(file, result.error);
    if (!result.error.isEmpty())
        return result;

    const auto audio = streams(original, "audio");
    const auto artwork = covers(original);
    const auto mainAudio = audio.isEmpty() ? QJsonObject{} : audio[0].toObject();
    QDir output(input.absoluteDir().filePath("output"));
    if (!QDir().mkpath(output.absolutePath())) {
        result.error = "無法建立 output 資料夾";
        return result;
    }
    if (output.canonicalPath() == input.absoluteDir().canonicalPath()) {
        result.error = "output 資料夾指向來源資料夾";
        return result;
    }
    QLockFile lock(output.filePath(".flac-convert.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        result.error = "另一個轉換正在寫入這個 output 資料夾";
        return result;
    }
    const QString stem = input.completeBaseName();
    QString target = output.filePath(stem + ".flac");
    const auto occupied = [json](const QString &path) {
        return QFileInfo::exists(path) || QFileInfo(path).isSymLink()
            || (json && (QFileInfo::exists(path + ".json") || QFileInfo(path + ".json").isSymLink()));
    };
    Conflict conflict = Conflict::Rename;
    if (occupied(target)) {
        conflict = resolve(target);
        if (conflict == Conflict::Skip) {
            result.skipped = true;
            return result;
        }
        if (conflict == Conflict::Rename) {
            for (int suffix = 2; occupied(target); ++suffix)
                target = output.filePath(QString("%1 (%2).flac").arg(stem).arg(suffix));
        }
    }
    if (QFileInfo(target).isSymLink() || (json && QFileInfo(target + ".json").isSymLink())) {
        result.error = "同名輸出指向符號連結，請使用另存新檔";
        return result;
    }
    QTemporaryDir staging(output.filePath(".flac-convert-XXXXXX"));
    if (!staging.isValid()) {
        result.error = staging.errorString();
        return result;
    }

    if (json) {
        const QString backup = target + ".json";
        const QString stagedBackup = staging.filePath("metadata.json");
        result.error = exportMetadata(stagedBackup, original);
        if (result.error.isEmpty())
            result.error = publish(stagedBackup, backup, conflict == Conflict::Overwrite);
        if (!result.error.isEmpty())
            return result;
        result.backup = backup;
    }
    if (audio.isEmpty()) {
        result.error = "來源檔案沒有音訊串流";
        return result;
    }

    const QString temporary = staging.filePath("audio.flac");
    QStringList args = {"-nostdin", "-v", "error", "-i", input.absoluteFilePath(),
                        "-map", "0:" + QString::number(mainAudio["index"].toInt()),
                        "-map_metadata", "0", "-map_chapters", "-1",
                        "-c:a", "flac", "-compression_level", QString::number(profile.compression)};
    if (profile.sampleRate)
        args << "-ar" << QString::number(profile.sampleRate);
    if (profile.bits)
        args << "-sample_fmt" << (profile.bits == 16 ? "s16" : "s32")
             << "-bits_per_raw_sample" << QString::number(profile.bits);
    for (const auto &value : artwork)
        args << "-map" << QString("0:%1").arg(value.toObject()["index"].toInt());
    if (!artwork.isEmpty())
        args << "-c:v" << "copy" << "-disposition:v" << "attached_pic";
    // FLAC stores textual tags in one Vorbis comment block.
    const auto global = original["format"].toObject()["tags"].toObject();
    const auto track = mainAudio["tags"].toObject();
    for (auto it = track.begin(); it != track.end(); ++it) {
        bool exists = false;
        for (auto tag = global.begin(); tag != global.end(); ++tag)
            exists |= tag.key().compare(it.key(), Qt::CaseInsensitive) == 0;
        if (!exists)
            args << "-metadata" << (it.key() + "=" + it.value().toString());
    }
    args << temporary;
    run("ffmpeg", args, result.error);
    if (!result.error.isEmpty())
        return result;

    const auto actual = inspect(temporary, result.error);
    if (!result.error.isEmpty())
        return result;
    const auto encoded = streams(actual, "audio");
    if (encoded.isEmpty()) {
        result.error = "輸出沒有音訊串流";
        return result;
    }
    const auto encodedAudio = encoded[0].toObject();
    if ((profile.sampleRate && encodedAudio["sample_rate"].toString().toInt() != profile.sampleRate)
        || (profile.bits && encodedAudio["bits_per_raw_sample"].toString().toInt() != profile.bits)) {
        result.error = "輸出規格與設定檔不符";
        return result;
    }
    const auto outputTags = actual["format"].toObject();
    compareTags(original["format"].toObject(), outputTags, "容器", result.metadataIssues);
    compareTags(mainAudio, outputTags, "音訊", result.metadataIssues);
    const auto outputCovers = covers(actual);
    if (artwork.size() != outputCovers.size())
        result.metadataIssues.append("封面數量");
    for (qsizetype i = 0; i < qMin(artwork.size(), outputCovers.size()); ++i)
        compareTags(artwork[i].toObject(), outputCovers[i].toObject(),
                    QString("封面 %1").arg(i + 1), result.metadataIssues);
    if (!original["chapters"].toArray().isEmpty())
        result.metadataIssues.append("章節");
    if (original["streams"].toArray().size() > 1 + artwork.size())
        result.metadataIssues.append("額外串流");
    if (!original["programs"].toArray().isEmpty())
        result.metadataIssues.append("節目資訊");
    result.error = publish(temporary, target, conflict == Conflict::Overwrite);
    if (result.error.isEmpty())
        result.output = target;
    return result;
}
