#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QVariantList>

namespace gitlane {

struct ProductivityCommand
{
    const char *id;
    const char *title;
    const char *keywords;
    const char *shortcut;
};

const QVector<ProductivityCommand> &productivityCommands();
QJsonObject effectiveProductivity(const QJsonObject &global, const QJsonObject &repository);
QString normalizeShortcut(const QString &shortcut);
QString shortcutOwner(const QJsonObject &effective, const QString &shortcut, const QString &except);
int commandMatch(const QString &haystack, const QString &query);
bool validProfileName(const QString &name);
bool validTheme(const QString &theme);

} // namespace gitlane
