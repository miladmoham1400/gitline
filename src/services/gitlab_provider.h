#pragma once

#include "hosting_provider.h"

class GitLabProvider final : public HostingProvider
{
public:
    explicit GitLabProvider(const QUrl &instance);
    static QUrl instanceUrl(const QString &input);
    static QString projectPath(const QString &input);

    QUrl endpoint() const override { return instance_; }
    QString repositoryName(const QString &input) const override;
    QUrl issueUrl(const QString &repository, int number) const override;

    HostingRequest request(HostingAction action, const QString &repository = {},
                           const QString &item = {}, int page = 1,
                           const QVariantMap &fields = {}) const override;
    HostingResult decode(HostingAction action, const HostingRequest &request,
                         const HostingReply &reply) const override;

private:
    QUrl instance_;
};
