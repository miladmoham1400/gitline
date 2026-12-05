#pragma once

#include "hosting_provider.h"
#include <QObject>

class QNetworkAccessManager;

class HostingTransport final : public QObject
{
public:
    explicit HostingTransport(const QUrl &endpoint = QUrl(QStringLiteral("https://api.github.com")), bool gitLab = false);
    using Completion = std::function<void(HostingReply)>;
    void send(const HostingRequest &request, const QString &token, Completion complete);

private:
    const QUrl endpoint_;
    const bool gitLab_;
    QNetworkAccessManager *manager_ = nullptr;
};
