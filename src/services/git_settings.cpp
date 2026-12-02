#include "git_settings.h"

#include "private_log.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace gitlane {

QString configuredGitExecutable()
{
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (directory.isEmpty())
        return {};

    QFile file(QDir(directory).filePath(QStringLiteral("settings.json")));
    if (!file.exists())
        return {};

    if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024) {
        logGitEvent(GitLogEvent::SettingsInvalid);
        return {};
    }

    const auto document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        logGitEvent(GitLogEvent::SettingsInvalid);
        return {};
    }
    const auto executable = document.object().value(QStringLiteral("gitExecutable"));
    if (!executable.isUndefined() && !executable.isString())
        logGitEvent(GitLogEvent::SettingsInvalid);
    return executable.toString();
}

} // namespace gitlane
