#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <memory>

namespace gitlane {

struct WriteTarget;
struct ConflictPreview;

struct ModelPrompt
{
    QString instruction;
    QString context;
    QString error;
    QJsonObject responseFormat = {};
};

ModelPrompt readModelPrompt(const WriteTarget &target, const QString &git, const QString &action,
                            const QVariantMap &options, const std::shared_ptr<const ConflictPreview> &conflict);
QVariantMap parseModelSplit(const QString &response, const QStringList &paths);

} // namespace gitlane
