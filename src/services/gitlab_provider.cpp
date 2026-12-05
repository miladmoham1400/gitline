#include "gitlab_provider.h"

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

bool sameOrigin(const QUrl &left, const QUrl &right)
{
    return left.scheme() == right.scheme() && left.host() == right.host() && left.port(443) == right.port(443);
}

QVariantMap mergeRequest(const QJsonObject &object)
{
    return {{"number", object.value("iid").toInt()}, {"title", field(object, "title")},
            {"state", field(object, "state")}, {"body", field(object, "description", 32768)},
            {"author", field(object.value("author").toObject(), "username")},
            {"sha", field(object, "sha")}, {"head", field(object, "source_branch")},
            {"base", field(object, "target_branch")}, {"updated", field(object, "updated_at")},
            {"mergeStatus", field(object, "detailed_merge_status")},
            {"pipeline", field(object.value("head_pipeline").toObject(), "status")}};
}
}

GitLabProvider::GitLabProvider(const QUrl &instance) : instance_(instanceUrl(instance.toString()))
{
}

QUrl GitLabProvider::instanceUrl(const QString &input)
{
    QUrl url(input.trimmed(), QUrl::StrictMode);
    static const QRegularExpression prefix(QStringLiteral("\\A(?:/[A-Za-z0-9_-]+)*/?\\z"));
    const auto encodedPath = url.path(QUrl::FullyEncoded);
    const auto path = encodedPath.endsWith('/') ? encodedPath.chopped(1) : encodedPath;
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() ||
        url.authority().contains('@') || url.hasQuery() || url.hasFragment() ||
        url.port() == 0 || !prefix.match(path).hasMatch() || path.endsWith("/api/v4"))
        return {};
    if (url.port() == 443)
        url.setPort(-1);
    url.setPath(path);
    return url;
}

QString GitLabProvider::projectPath(const QString &input)
{
    const auto parts = input.split('/');
    static const QRegularExpression component(QStringLiteral("\\A[A-Za-z0-9_][A-Za-z0-9_.-]{0,254}\\z"));
    if (parts.size() < 2 || input.size() > 1024)
        return {};
    for (const auto &part : parts) {
        if (!component.match(part).hasMatch())
            return {};
    }
    return input;
}

QString GitLabProvider::repositoryName(const QString &input) const
{
    auto path = input.trimmed();
    if (path.contains("://")) {
        const QUrl url(path, QUrl::StrictMode);
        const auto prefix = instance_.path() + '/';
        if (!sameOrigin(instance_, url) || url.authority().contains('@') ||
            url.hasQuery() || url.hasFragment() || !url.path().startsWith(prefix))
            return {};
        path = url.path().mid(prefix.size());
    }
    if (path.endsWith(".git"))
        path.chop(4);
    return projectPath(path);
}

QUrl GitLabProvider::issueUrl(const QString &repository, int number) const
{
    auto url = instance_;
    url.setPath(instance_.path() + '/' + repository + "/-/issues/" + QString::number(number));
    return url;
}

HostingRequest GitLabProvider::request(HostingAction action, const QString &repository,
                                       const QString &item, int page, const QVariantMap &fields) const
{
    if (!instance_.isValid() || page < 1 || page > 1000)
        return {};
    const auto api = instance_.toEncoded() + "/api/v4";
    QByteArray path;
    QByteArray body;
    QUrlQuery query;
    if (action == HostingAction::Account) {
        path = "/user";
    } else if (action == HostingAction::Attention) {
        path = "/merge_requests";
        query.addQueryItem("scope", "all");
        query.addQueryItem("state", "opened");
        query.addQueryItem("order_by", "updated_at");
        const auto login = fields.value("login").toString();
        static const QRegularExpression username(QStringLiteral("\\A[A-Za-z0-9_.-]{1,255}\\z"));
        if (!username.match(login).hasMatch())
            return {};
        query.addQueryItem(item == "review" ? "reviewer_username" :
                           item == "assigned" ? "assignee_username[]" : "author_username", login);
    } else {
        if (projectPath(repository).isEmpty())
            return {};
        path = "/projects/" + QUrl::toPercentEncoding(repository);
        if (action == HostingAction::Checks || action == HostingAction::Statuses) {
            static const QRegularExpression sha(QStringLiteral("\\A[0-9a-f]{40}\\z"));
            if (!sha.match(item).hasMatch())
                return {};
            path += "/repository/commits/" + item.toLatin1() + "/statuses";
        } else if (action != HostingAction::Repository) {
            path += "/merge_requests";
            if (action == HostingAction::Pull || action == HostingAction::Comments) {
                static const QRegularExpression number(QStringLiteral("\\A[1-9][0-9]{0,9}\\z"));
                if (!number.match(item).hasMatch())
                    return {};
                path += '/' + item.toLatin1();
                if (action == HostingAction::Comments)
                    path += "/discussions";
            }
            if (action == HostingAction::Pulls) {
                query.addQueryItem("scope", "all");
                query.addQueryItem("state", item == "closed" || item == "merged" ? item : "opened");
            }
            if (action == HostingAction::Create) {
                body = QJsonDocument(QJsonObject{
                    {"title", QJsonValue::fromVariant(fields.value("title"))},
                    {"source_branch", QJsonValue::fromVariant(fields.value("head"))},
                    {"target_branch", QJsonValue::fromVariant(fields.value("base"))},
                    {"description", QJsonValue::fromVariant(fields.value("body"))}
                }).toJson(QJsonDocument::Compact);
            }
        }
    }
    if (action == HostingAction::Pulls || action == HostingAction::Comments ||
        action == HostingAction::Checks || action == HostingAction::Statuses || action == HostingAction::Attention) {
        query.addQueryItem("per_page", "20");
        query.addQueryItem("page", QString::number(page));
    }
    auto url = QUrl::fromEncoded(api + path, QUrl::StrictMode);
    if (!query.isEmpty())
        url.setQuery(query);
    return {url, body};
}

HostingResult GitLabProvider::decode(HostingAction action, const HostingRequest &request,
                                      const HostingReply &reply) const
{
    if (reply.tlsError)
        return {"Could not verify the GitLab TLS connection. Check the hostname and system trust store.", {}};
    switch (reply.status) {
    case 0: return {"Could not connect to the configured GitLab instance.", {}};
    case 401: return {"GitLab rejected the token. Check its value, expiry, and instance.", {}};
    case 403: return {"GitLab denied access. Check the token scope and project permissions.", {}};
    case 404: return {"GitLab could not find this project or the account cannot access it.", {}};
    case 429: return {"GitLab rate limit reached. Wait before retrying.", {}};
    case 400:
    case 409:
    case 422: return {"GitLab rejected the request. Check the source and target branches and existing merge requests.", {}};
    default:
        if (reply.status < 200 || reply.status >= 300)
            return {"GitLab returned an unexpected response. Enter the canonical HTTPS instance URL.", {}};
    }
    const auto json = QJsonDocument::fromJson(reply.body);
    const auto object = json.object();
    switch (action) {
    case HostingAction::Account: {
        const auto login = field(object, "username");
        return login.isEmpty() ? HostingResult{"GitLab did not return an account.", {}}
                               : HostingResult{{}, {{"login", login}}};
    }
    case HostingAction::Repository: {
        const auto name = projectPath(field(object, "path_with_namespace", 1024));
        const auto api = instance_.path() + "/api/v4/projects/";
        if (name.isEmpty() || request.url.path(QUrl::FullyDecoded).mid(api.size()).compare(name, Qt::CaseInsensitive) != 0)
            return {"GitLab did not return the selected project.", {}};
        auto clone = instance_;
        clone.setPath(instance_.path() + '/' + name + ".git");
        return {{}, {{"name", name}, {"base", field(object, "default_branch")},
                     {"cloneUrl", clone.toString(QUrl::FullyEncoded)}}};
    }
    case HostingAction::Pull:
    case HostingAction::Create:
        if (object.value("iid").toInt() <= 0)
            return {"GitLab did not return merge request details.", {}};
        return {{}, mergeRequest(object)};
    default:
        break;
    }

    if (!json.isArray())
        return {"GitLab returned an unexpected list.", {}};
    QVariantList items;
    for (const auto &entry : json.array()) {
        if (items.size() >= (action == HostingAction::Comments ? 100 : 20))
            break;
        const auto row = entry.toObject();
        switch (action) {
        case HostingAction::Attention:
        case HostingAction::Pulls: {
            auto result = mergeRequest(row);
            if (result.value("number").toInt() <= 0)
                break;
            if (action == HostingAction::Attention) {
                const auto reference = field(row.value("references").toObject(), "full", 1050);
                const auto suffix = '!' + QString::number(result.value("number").toInt());
                auto name = reference.endsWith(suffix) ? projectPath(reference.chopped(suffix.size())) : QString{};
                if (name.isEmpty()) {
                    const auto web = field(row, "web_url", 1600);
                    const auto ending = "/-/merge_requests/" + QString::number(result.value("number").toInt());
                    if (web.endsWith(ending))
                        name = repositoryName(web.chopped(ending.size()));
                }
                if (name.isEmpty())
                    break;
                result["repository"] = name;
            }
            items.append(result);
            break;
        }
        case HostingAction::Comments:
            for (const auto &entry : row.value("notes").toArray()) {
                const auto note = entry.toObject();
                if (items.size() >= 100)
                    break;
                if (note.value("system").toBool() || note.value("internal").toBool())
                    continue;
                const auto position = note.value("position").toObject();
                const auto newPath = field(position, "new_path");
                items.append(QVariantMap{{"author", field(note.value("author").toObject(), "username")},
                                         {"body", field(note, "body", 8192)},
                                         {"path", newPath.isEmpty() ? field(position, "old_path") : newPath},
                                         {"line", position.value("new_line").toInt(position.value("old_line").toInt())}});
            }
            break;
        case HostingAction::Checks:
        case HostingAction::Statuses:
            items.append(QVariantMap{{"name", field(row, "name")}, {"status", field(row, "status")}});
            break;
        default: break;
        }
    }
    const int page = QUrlQuery(request.url).queryItemValue("page").toInt();
    int next = 0;
    for (const auto &header : reply.headers) {
        if (header.first.toLower() == "x-next-page")
            next = header.second.trimmed().toInt();
    }
    if (next != page + 1 || next > 1000)
        next = 0;
    return {{}, {{"items", items}, {"next", next}}};
}
