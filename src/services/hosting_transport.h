#pragma once

#include "hosting_provider.h"
#include <QObject>

class QNetworkAccessManager;

class HostingTransport final : public QObject
{
public:
    using Completion = std::function<void(HostingReply)>;
    void send(const HostingRequest &request, const QString &token, Completion complete);

private:
    QNetworkAccessManager *manager_ = nullptr;
};
