#include "repo_settings.h"

#include "private_log.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QLockFile>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace gitlane {
namespace {

QString settingsPath(const QString &key)
{
    const QString config = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (config.isEmpty())
        return {};

    if (key.isEmpty())
        return QDir(config).filePath(QStringLiteral("settings.json"));

    const auto digest = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QDir(config).filePath(QStringLiteral("repositories/%1.json").arg(QString::fromLatin1(digest)));
}

QJsonObject readSettings(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return {};
    if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024) {
        logGitEvent(GitLogEvent::SettingsInvalid);
        return {};
    }
    const auto document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject())
        logGitEvent(GitLogEvent::SettingsInvalid);
    return document.object();
}

} // namespace

QJsonObject readJsonSettings(const QString &key)
{
    const auto path = settingsPath(key);
    return path.isEmpty() ? QJsonObject{} : readSettings(path);
}

bool repositorySidebarVisible(const QString &key)
{
    return readJsonSettings(key).value(QStringLiteral("sidebarVisible")).toBool(true);
}

bool updateJsonSetting(const QString &key, const QString &name, const QJsonValue &value)
{
    const QString path = settingsPath(key);
    if (path.isEmpty() || QFileInfo(path).isSymLink() || !QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QLockFile lock(path + ".lock");
    if (!lock.tryLock(1000))
        return false;
    QJsonObject object;
    QFile existing(path);
    if (existing.exists()) {
        if (!existing.open(QIODevice::ReadOnly) || existing.size() > 64 * 1024)
            return false;
        const auto document = QJsonDocument::fromJson(existing.readAll());
        if (!document.isObject())
            return false;
        object = document.object();
    }
    if (value.isUndefined())
        object.remove(name);
    else
        object.insert(name, value);
    const auto bytes = QJsonDocument(object).toJson();
    QSaveFile file(path);
    return bytes.size() <= 64 * 1024 && file.open(QIODevice::WriteOnly)
        && file.write(bytes) == bytes.size() && file.commit();
}

static void saveSetting(const QString &key, const QString &name, const QJsonValue &value)
{
    if (!updateJsonSetting(key, name, value))
        logGitEvent(GitLogEvent::SettingsInvalid);
}

void saveRepositorySidebarVisible(const QString &key, bool visible)
{
    saveSetting(key, QStringLiteral("sidebarVisible"), visible);
}

QStringList repositoryRefPreference(const QString &key, const QString &name)
{
    QStringList result;
    for (const auto &item : readJsonSettings(key).value(name).toArray())
        result << item.toString();
    return result;
}

void saveRepositoryRefPreference(const QString &key, const QString &name, const QStringList &values)
{
    saveSetting(key, name, QJsonArray::fromStringList(values));
}

} // namespace gitlane
