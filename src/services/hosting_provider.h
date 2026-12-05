#pragma once

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <functional>

enum class HostingAction { Account, Repository, Pulls, Create, Pull, Comments, Checks, Statuses };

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
    virtual HostingRequest request(HostingAction action, const QString &repository = {},
                                   const QString &item = {}, int page = 1,
                                   const QVariantMap &fields = {}) const = 0;
    virtual HostingResult decode(HostingAction action, const HostingRequest &request,
                                 const HostingReply &reply) const = 0;
};

class GitHubProvider final : public HostingProvider
{
public:
    static QString repositoryName(const QString &input);
    static bool validToken(const QString &input);
    HostingRequest request(HostingAction action, const QString &repository = {},
                           const QString &item = {}, int page = 1,
                           const QVariantMap &fields = {}) const override;
    HostingResult decode(HostingAction action, const HostingRequest &request,
                         const HostingReply &reply) const override;
};
