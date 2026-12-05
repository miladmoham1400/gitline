#include "hosting_transport.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QTimer>

namespace {
constexpr int ResponseLimit = 4 * 1024 * 1024;
constexpr int TimeoutMs = 20000;

bool compatibleQtTls()
{
    if (!QSslSocket::supportsSsl())
        return false;
    const QByteArray build = QSslSocket::sslLibraryBuildVersionString().toLatin1();
    const QByteArray runtime = QSslSocket::sslLibraryVersionString().toLatin1();
    // The distributed Qt 5.14 OpenSSL adapter targets the retired 1.1 ABI.
    if (build.startsWith("OpenSSL") || runtime.startsWith("OpenSSL"))
        return build.startsWith("OpenSSL 3.") && runtime.startsWith("OpenSSL 3.");
    return build.startsWith("Secure Transport") || build.startsWith("SecureTransport") ||
           build.startsWith("Schannel");
}

QByteArray curlValue(QByteArray value)
{
    value.replace("\\", "\\\\");
    value.replace("\"", "\\\"");
    value.replace("\n", "\\n");
    value.replace("\r", "\\r");
    return "\"" + value + "\"\n";
}

HostingReply parseCurl(QByteArray output)
{
    while (output.startsWith("HTTP/")) {
        const int boundary = output.indexOf("\r\n\r\n");
        if (boundary < 0)
            break;
        const auto lines = output.left(boundary).split('\n');
        const int status = lines.first().split(' ').value(1).toInt();
        output.remove(0, boundary + 4);
        if (status >= 100 && status < 200)
            continue;
        HostingHeaders headers;
        for (const auto &line : lines.mid(1)) {
            const int separator = line.indexOf(':');
            if (separator > 0)
                headers.append({line.left(separator), line.mid(separator + 1).trimmed()});
        }
        return {status, headers, output};
    }
    return {};
}

void sendCurl(QObject *owner, const HostingRequest &request, const QString &token,
              const HostingTransport::Completion &complete)
{
#ifdef Q_OS_WIN
    const QString curl = qEnvironmentVariable("SystemRoot", "C:/Windows") + "/System32/curl.exe";
#else
    const QString curl = QStringLiteral("/usr/bin/curl");
#endif
    auto *process = new QProcess(owner);
    process->setStandardErrorFile(QProcess::nullDevice());
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove("SSLKEYLOGFILE");
    process->setProcessEnvironment(environment);

    QByteArray config = "url = " + curlValue(request.url.toEncoded());
    if (!token.isEmpty())
        config += "header = " + curlValue("Authorization: Bearer " + token.toLatin1());
    if (!request.body.isEmpty())
        config += "header = \"Content-Type: application/json\"\ndata-binary = " + curlValue(request.body);

    QObject::connect(process, &QProcess::started, process, [process, config]() {
        process->write(config);
        process->closeWriteChannel();
    });
    QObject::connect(process, &QProcess::errorOccurred, process, [process, complete](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            complete({});
            process->deleteLater();
        }
    });
    QObject::connect(process, &QProcess::readyReadStandardOutput, process, [process]() {
        if (process->bytesAvailable() > ResponseLimit)
            process->kill();
    });
    QObject::connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), process,
                     [process, complete](int exit, QProcess::ExitStatus status) {
        auto output = process->readAllStandardOutput();
        complete(exit == 0 && status == QProcess::NormalExit && output.size() <= ResponseLimit
                 ? parseCurl(std::move(output)) : HostingReply{});
        process->deleteLater();
    });
    QTimer::singleShot(TimeoutMs, process, [process]() { process->kill(); });
    process->start(curl, {"-q", "--silent", "--include", "--suppress-connect-headers",
                          "--proto", "=https", "--tlsv1.2", "--max-time", "19",
                          "--max-filesize", QString::number(ResponseLimit),
                          "--header", "Accept: application/vnd.github+json",
                          "--header", "X-GitHub-Api-Version: 2022-11-28",
                          "--user-agent", "GitLane", "--config", "-"});
}
}

void HostingTransport::send(const HostingRequest &request, const QString &token, Completion complete)
{
    if (request.url.scheme() != "https" || request.url.host() != "api.github.com" ||
        request.url.port() != -1 || !request.url.userInfo().isEmpty() ||
        (!token.isEmpty() && !GitHubProvider::validToken(token))) {
        complete({});
        return;
    }
    static const bool useQtTls = compatibleQtTls();
    if (!useQtTls) {
        sendCurl(this, request, token, complete);
        return;
    }
    if (!manager_)
        manager_ = new QNetworkAccessManager(this);
    QNetworkRequest networkRequest(request.url);
    networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    networkRequest.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    networkRequest.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    networkRequest.setRawHeader("Accept", "application/vnd.github+json");
    networkRequest.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    networkRequest.setRawHeader("User-Agent", "GitLane");
    if (!token.isEmpty())
        networkRequest.setRawHeader("Authorization", "Bearer " + token.toLatin1());
    auto tls = QSslConfiguration::defaultConfiguration();
    tls.setProtocol(QSsl::TlsV1_2OrLater);
    networkRequest.setSslConfiguration(tls);

    QNetworkReply *reply;
    if (request.body.isEmpty()) {
        reply = manager_->get(networkRequest);
    } else {
        networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        reply = manager_->post(networkRequest, request.body);
    }
    connect(reply, &QNetworkReply::readyRead, reply, [reply]() {
        if (reply->bytesAvailable() > ResponseLimit)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, reply, [reply, complete]() {
        auto body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error = reply->error();
        complete(body.size() <= ResponseLimit && (error == QNetworkReply::NoError || error >= 200)
                 ? HostingReply{status, reply->rawHeaderPairs(), std::move(body)} : HostingReply{});
        reply->deleteLater();
    });
    QTimer::singleShot(TimeoutMs, reply, &QNetworkReply::abort);
}
