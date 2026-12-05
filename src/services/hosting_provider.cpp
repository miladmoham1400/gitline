#include "hosting_provider.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>

namespace {
QString field(const QJsonObject &object, const QString &key, int limit = 512)
{
    return object.value(key).toString().left(limit);
}

QVariantMap pull(const QJsonObject &object)
{
    return {{"number", object.value("number").toInt()}, {"title", field(object, "title")},
            {"state", object.value("merged").toBool() ? QStringLiteral("merged") : field(object, "state")},
            {"body", field(object, "body", 32768)}, {"author", field(object.value("user").toObject(), "login")},
            {"sha", field(object.value("head").toObject(), "sha")},
            {"head", field(object.value("head").toObject(), "label")},
            {"base", field(object.value("base").toObject(), "label")}};
}

QByteArray header(const HostingHeaders &headers, const QByteArray &name)
{
    QByteArray value;
    for (const auto &entry : headers) {
        if (entry.first.toLower() == name) {
            if (!value.isEmpty())
                value += ", ";
            value += entry.second;
        }
    }
    return value;
}

int nextPage(const QUrl &current, const HostingHeaders &headers)
{
    const auto links = header(headers, "link").split(',');
    const int page = QUrlQuery(current).queryItemValue("page").toInt();
    static const QRegularExpression link(QStringLiteral("^\\s*<([^>]+)>\\s*;\\s*rel=\"next\"\\s*$"));
    for (const auto &entry : links) {
        const auto match = link.match(QString::fromLatin1(entry));
        if (!match.hasMatch())
            continue;
        const QUrl target(match.captured(1));
        const int next = QUrlQuery(target).queryItemValue("page").toInt();
        if (target.scheme() == "https" && target.host() == "api.github.com" &&
            target.port() == -1 && target.userInfo().isEmpty() && next == page + 1 && next <= 1000)
            return next;
    }
    return 0;
}

bool paged(HostingAction action)
{
    return action == HostingAction::Pulls || action == HostingAction::Comments ||
           action == HostingAction::Checks || action == HostingAction::Statuses ||
           action == HostingAction::Attention;
}
}

QString GitHubProvider::repositoryName(const QString &input) const
{
    QString name = input.trimmed();
    if (name.startsWith("git@github.com:"))
        name.remove(0, 15);
    else if (name.contains("://")) {
        const QUrl url(name);
        if (url.scheme() != "https" || url.host() != "github.com" || url.port() != -1 ||
            !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment())
            return {};
        name = url.path().mid(1);
    }
    if (name.endsWith(".git"))
        name.chop(4);
    static const QRegularExpression valid(QStringLiteral(
        "\\A[A-Za-z0-9](?:[A-Za-z0-9-]{0,37}[A-Za-z0-9])?/[A-Za-z0-9_.-]{1,100}\\z"));
    if (!valid.match(name).hasMatch() || name.endsWith("/.") || name.endsWith("/.."))
        return {};
    return name;
}

bool HostingProvider::validToken(const QString &input)
{
    static const QRegularExpression token(QStringLiteral("\\A[A-Za-z0-9_.-]{16,512}\\z"));
    return token.match(input).hasMatch();
}

QUrl GitHubProvider::issueUrl(const QString &repository, int number) const
{
    return QUrl("https://github.com/" + repository + "/issues/" + QString::number(number));
}

HostingRequest GitHubProvider::request(HostingAction action, const QString &repository,
                                      const QString &item, int page, const QVariantMap &fields) const
{
    if (action != HostingAction::Account && action != HostingAction::Attention && (repository.isEmpty() || repositoryName(repository) != repository))
        return {};
    QString path = "/repos/" + repository;
    QUrlQuery query;
    QByteArray body;
    switch (action) {
    case HostingAction::Account: path = "/user"; break;
    case HostingAction::Attention: {
        static const QRegularExpression loginPattern(QStringLiteral("\\A[A-Za-z0-9-]{1,39}\\z"));
        const auto login = fields.value("login").toString();
        if (!loginPattern.match(login).hasMatch())
            return {};
        const auto qualifier = item == "review" ? "review-requested:" : item == "assigned" ? "assignee:" : "author:";
        path = "/search/issues";
        query.addQueryItem("q", QStringLiteral("is:pr is:open ") + qualifier + login);
        query.addQueryItem("sort", "updated");
        query.addQueryItem("order", "desc");
        break;
    }
    case HostingAction::Repository: break;
    case HostingAction::Pulls: path += "/pulls"; query.addQueryItem("state", item == "closed" ? "closed" : "open"); break;
    case HostingAction::Create:
        path += "/pulls";
        body = QJsonDocument(QJsonObject::fromVariantMap(fields)).toJson(QJsonDocument::Compact);
        break;
    case HostingAction::Pull:
    case HostingAction::Comments: {
        static const QRegularExpression number(QStringLiteral("\\A[1-9][0-9]{0,9}\\z"));
        if (!number.match(item).hasMatch())
            return {};
        path += "/pulls/" + item;
        if (action == HostingAction::Comments)
            path += "/comments";
        break;
    }
    case HostingAction::Checks:
    case HostingAction::Statuses: {
        static const QRegularExpression sha(QStringLiteral("\\A[0-9a-f]{40}\\z"));
        if (!sha.match(item).hasMatch())
            return {};
        path += "/commits/" + item + (action == HostingAction::Checks ? "/check-runs" : "/statuses");
        break;
    }
    }
    QUrl url(QStringLiteral("https://api.github.com"));
    url.setPath(path);
    if (paged(action)) {
        query.addQueryItem("per_page", "20");
        query.addQueryItem("page", QString::number(page));
    }
    if (!query.isEmpty())
        url.setQuery(query);
    return {url, body};
}

HostingResult GitHubProvider::decode(HostingAction action, const HostingRequest &request,
                                     const HostingReply &reply) const
{
    if (reply.tlsError)
        return {"Could not verify the GitHub TLS connection.", {}};
    const auto json = QJsonDocument::fromJson(reply.body);
    const auto object = json.object();
    const auto retryAfter = header(reply.headers, "retry-after");
    if (reply.status == 429 || (reply.status == 403 &&
        (header(reply.headers, "x-ratelimit-remaining") == "0" || !retryAfter.isEmpty() ||
         field(object, "message").contains("rate limit", Qt::CaseInsensitive)))) {
        qint64 seconds = retryAfter.toLongLong();
        if (seconds <= 0)
            seconds = header(reply.headers, "x-ratelimit-reset").toLongLong() - QDateTime::currentSecsSinceEpoch();
        return {seconds > 0 ? QStringLiteral("GitHub rate limit reached. Retry in %1 seconds.").arg(seconds)
                            : QStringLiteral("GitHub rate limit reached. Retry in a few minutes."), {}};
    }
    switch (reply.status) {
    case 0: return {"Could not reach GitHub securely. Check the connection and TLS support.", {}};
    case 401: return {"GitHub rejected the token. Check it or reconnect with a valid token.", {}};
    case 403: return {"GitHub denied access. Check token permissions and organization policies.", {}};
    case 404: return {"GitHub could not find this resource or the token cannot access it.", {}};
    case 422: return {"GitHub could not accept this pull request. Check the branches and whether a pull request already exists.", {}};
    default:
        if (reply.status < 200 || reply.status >= 300 || json.isNull())
            return {"GitHub returned an unexpected response.", {}};
    }

    QVariantMap data;
    if (action == HostingAction::Account) {
        data["login"] = field(object, "login");
        if (data.value("login").toString().isEmpty())
            return {"GitHub did not return an account.", {}};
    } else if (action == HostingAction::Repository) {
        const QString name = repositoryName(field(object, "full_name"));
        if (name.isEmpty() || request.url.path().mid(QStringLiteral("/repos/").size()).compare(name, Qt::CaseInsensitive) != 0)
            return {"GitHub did not return the selected repository.", {}};
        data = {{"name", name}, {"base", field(object, "default_branch")},
                {"cloneUrl", "https://github.com/" + name + ".git"}};
    } else if (action == HostingAction::Pull || action == HostingAction::Create) {
        data = pull(object);
        if (data.value("number").toInt() <= 0)
            return {"GitHub did not return pull request details.", {}};
    } else {
        const auto listKey = action == HostingAction::Checks ? QStringLiteral("check_runs")
            : action == HostingAction::Attention ? QStringLiteral("items") : QString{};
        const auto rows = listKey.isEmpty() ? json.array() : object.value(listKey).toArray();
        if ((!listKey.isEmpty() && !object.value(listKey).isArray()) ||
            (listKey.isEmpty() && !json.isArray()))
            return {"GitHub returned an unexpected list.", {}};
        QVariantList items;
        for (const auto &entry : rows) {
            if (items.size() >= 20)
                break;
            const auto row = entry.toObject();
            switch (action) {
            case HostingAction::Attention: {
                const QUrl parent(field(row, "repository_url"));
                const auto prefix = QStringLiteral("/repos/");
                if (parent.scheme() == "https" && parent.host() == "api.github.com" &&
                    parent.port() == -1 && parent.userInfo().isEmpty() && parent.path().startsWith(prefix)) {
                    const auto repository = repositoryName(parent.path().mid(prefix.size()));
                    if (!repository.isEmpty() && row.value("number").toInt() > 0) {
                        auto result = pull(row);
                        result["repository"] = repository;
                        result["updated"] = field(row, "updated_at");
                        items.append(result);
                    }
                }
                break;
            }
            case HostingAction::Pulls:
                if (row.value("number").toInt() > 0)
                    items.append(pull(row));
                break;
            case HostingAction::Comments:
                items.append(QVariantMap{{"author", field(row.value("user").toObject(), "login")},
                                         {"path", field(row, "path")}, {"line", row.value("line").toInt()},
                                         {"body", field(row, "body", 8192)}});
                break;
            case HostingAction::Checks: {
                const auto conclusion = field(row, "conclusion");
                items.append(QVariantMap{{"name", field(row, "name")},
                                         {"status", conclusion.isEmpty() ? field(row, "status") : conclusion}});
                break;
            }
            case HostingAction::Statuses:
                items.append(QVariantMap{{"name", field(row, "context")}, {"status", field(row, "state")}});
                break;
            default: break;
            }
        }
        data = {{"items", items}, {"next", nextPage(request.url, reply.headers)}};
    }
    return {{}, data};
}
