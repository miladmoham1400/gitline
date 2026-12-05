#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace gitlane {

// An empty key reads or updates the application settings file.
QJsonObject readJsonSettings(const QString &key);
bool updateJsonSetting(const QString &key, const QString &name, const QJsonValue &value);

// Keys represent individual worktree paths, including linked worktrees.
bool repositorySidebarVisible(const QString &key);
void saveRepositorySidebarVisible(const QString &key, bool visible);

QStringList repositoryRefPreference(const QString &key, const QString &name);
void saveRepositoryRefPreference(const QString &key, const QString &name, const QStringList &values);

} // namespace gitlane
