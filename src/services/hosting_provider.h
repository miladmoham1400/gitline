#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <functional>

enum class HostingAction { Account, Repository, Pulls, Create, Pull, Comments, Checks, Statuses, Attention };

struct HostingRequest
{
    QUrl url;
    QByteArray body;
};

using HostingHeaders = QList<QPair<QByteArray, QByteArray>>;

struct HostingReply
{
    int status = 0;
    HostingHeaders headers;
    QByteArray body;
    bool tlsError = false;
};

struct HostingResult
{
    QString error;
    QVariantMap data;
};

class HostingProvider
{
public:
    virtual ~HostingProvider() = default;
    virtual QUrl endpoint() const = 0;
    virtual QString repositoryName(const QString &input) const = 0;
    virtual QUrl issueUrl(const QString &repository, int number) const = 0;
    static bool validToken(const QString &input);
    virtual HostingRequest request(HostingAction action, const QString &repository = {},
                                   const QString &item = {}, int page = 1,
                                   const QVariantMap &fields = {}) const = 0;
    virtual HostingResult decode(HostingAction action, const HostingRequest &request,
                                 const HostingReply &reply) const = 0;
};

class GitHubProvider final : public HostingProvider
{
public:
    QUrl endpoint() const override { return QUrl(QStringLiteral("https://api.github.com")); }
    QString repositoryName(const QString &input) const override;
    QUrl issueUrl(const QString &repository, int number) const override;
    HostingRequest request(HostingAction action, const QString &repository = {},
                           const QString &item = {}, int page = 1,
                           const QVariantMap &fields = {}) const override;
    HostingResult decode(HostingAction action, const HostingRequest &request,
                         const HostingReply &reply) const override;
};
