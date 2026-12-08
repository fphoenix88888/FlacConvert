#include "conversion.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QTextStream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    initialize();
    QTextStream out(stdout), err(stderr), input(stdin);
    QCommandLineParser parser;
    parser.setApplicationDescription("使用 FFmpeg 轉換 FLAC 並查閱 metadata");
    parser.addHelpOption();
    parser.addPositionalArgument("command", "convert、inspect、profiles、profile-set 或 profile-remove");
    parser.addPositionalArgument("arguments", "來源路徑或設定檔參數", "[arguments...]");
    parser.addOptions({
        {"profile", "套用指定設定檔", "name", "hi-res"},
        {"conflict", "同名時使用 ask、skip、rename 或 overwrite", "action", "ask"},
        {"json", "在轉換之前匯出來源 metadata"},
        {"export", "將 inspect 的結果另存成 JSON", "file"},
    });
    parser.process(app);
    auto args = parser.positionalArguments();
    if (args.isEmpty())
        parser.showHelp(2);
    const auto command = args.takeFirst();
    if (command == "profiles" && args.isEmpty()) {
        for (const auto &p : profiles())
            out << p.name << '\t' << p.sampleRate << '\t' << p.bits << '\t' << p.compression << '\n';
        return 0;
    }
    if ((command == "profile-set" && args.size() == 4)
        || (command == "profile-remove" && args.size() == 1)) {
        Profile p{args[0].trimmed(), 0, 0, 0};
        const bool remove = command == "profile-remove";
        if (!remove) {
            bool rateOk, bitsOk, compressionOk;
            p.sampleRate = args[1].toInt(&rateOk);
            p.bits = args[2].toInt(&bitsOk);
            p.compression = args[3].toInt(&compressionOk);
            if (!rateOk || !bitsOk || !compressionOk) {
                err << "取樣率、位元深度和壓縮等級必須是整數\n";
                return 2;
            }
        }
        QString error;
        if (setProfile(p, remove, error))
            return 0;
        err << error << '\n';
        return 2;
    }
    if (command == "inspect" && args.size() == 1) {
        QString error;
        const auto metadata = inspect(args[0], error);
        if (error.isEmpty()) {
            if (parser.isSet("export")) {
                const auto target = parser.value("export");
                if (QFileInfo(target).canonicalFilePath() == QFileInfo(args[0]).canonicalFilePath())
                    error = "請為 JSON 選擇其他路徑";
                else
                    error = exportMetadata(target, metadata);
            } else {
                out << QString::fromUtf8(QJsonDocument(metadata).toJson());
            }
        }
        if (error.isEmpty())
            return 0;
        err << error << '\n';
        return 1;
    }
    if (command != "convert" || args.isEmpty())
        parser.showHelp(2);

    const auto all = profiles();
    const QString profileName = parser.value("profile");
    const Profile *profile = nullptr;
    for (const auto &candidate : all) {
        if (candidate.name == profileName)
            profile = &candidate;
    }
    const auto policy = parser.value("conflict");
    const QHash<QString, Conflict> policies{{"skip", Conflict::Skip}, {"rename", Conflict::Rename},
                                           {"overwrite", Conflict::Overwrite}};
    if (!profile || (policy != "ask" && !policies.contains(policy))) {
        err << "找不到指定設定檔，或同名處理方式無效\n";
        return 2;
    }
    bool failed = false;
    bool incomplete = false;
    for (const auto &file : args) {
        const auto result = convert(file, *profile, parser.isSet("json"), [&](const QString &path) {
            if (policy != "ask")
                return policies.value(policy);
            err << path << " 已存在。輸入 skip、rename 或 overwrite [skip] " << Qt::flush;
            return policies.value(input.readLine().trimmed().toLower(), Conflict::Skip);
        });
        if (!result.backup.isEmpty())
            out << result.backup << '\n';
        if (!result.output.isEmpty())
            out << result.output << '\n';
        if (result.skipped)
            out << "已跳過 " << file << '\n';
        if (!result.error.isEmpty()) {
            err << file << " — " << result.error << '\n';
            failed = true;
        }
        if (!result.metadataIssues.isEmpty()) {
            err << file << " — 有欄位未完整保留\n" << result.metadataIssues.join('\n') << '\n';
            incomplete = true;
        }
    }
    return failed ? 1 : (incomplete ? 3 : 0);
}
