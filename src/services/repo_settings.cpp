#include "repo_settings.h"

#include "private_log.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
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

bool repositorySidebarVisible(const QString &key)
{
    return readSettings(settingsPath(key)).value(QStringLiteral("sidebarVisible")).toBool(true);
}

static void saveSetting(const QString &key, const QString &name, const QJsonValue &value)
{
    const QString path = settingsPath(key);
    if (path.isEmpty())
        return;
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        logGitEvent(GitLogEvent::SettingsInvalid);
        return;
    }

    auto object = readSettings(path);
    object.insert(name, value);
    const auto bytes = QJsonDocument(object).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        logGitEvent(GitLogEvent::SettingsInvalid);
}

void saveRepositorySidebarVisible(const QString &key, bool visible)
{
    saveSetting(key, QStringLiteral("sidebarVisible"), visible);
}

QStringList repositoryRefPreference(const QString &key, const QString &name)
{
    QStringList result;
    for (const auto &item : readSettings(settingsPath(key)).value(name).toArray())
        result << item.toString();
    return result;
}

void saveRepositoryRefPreference(const QString &key, const QString &name, const QStringList &values)
{
    saveSetting(key, name, QJsonArray::fromStringList(values));
}

} // namespace gitlane
