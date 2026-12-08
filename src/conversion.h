#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

struct Profile {
    QString name;
    int sampleRate;
    int bits;
    int compression;
};

enum class Conflict { Skip, Rename, Overwrite };

struct Result {
    QString output;
    QString backup;
    QString error;
    QStringList metadataIssues;
    bool skipped = false;
};

using ResolveConflict = std::function<Conflict(const QString &)>;

void initialize();
QList<Profile> profiles();
bool setProfile(const Profile &profile, bool remove, QString &error);
QJsonObject inspect(const QString &file, QString &error);
QString exportMetadata(const QString &file, const QJsonObject &metadata);
Result convert(const QString &file, const Profile &profile, bool json,
               const ResolveConflict &resolve);
