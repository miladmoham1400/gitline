#include "hosting_view_model.h"
#include "hosting_transport.h"

#include <QDesktopServices>
#include <QRegularExpression>
#include <qt5keychain/keychain.h>

namespace {
const auto Service = QStringLiteral("GitLane");
const auto Key = QStringLiteral("github.com/token");

template<class Job>
Job *keychainJob(QObject *parent)
{
    auto *job = new Job(Service, parent);
    job->setKey(Key);
    job->setInsecureFallback(false);
    return job;
}

QVariantList issueNumbers(const QString &body)
{
    static const QRegularExpression issue(QStringLiteral("(?<![A-Za-z0-9_/#])#([1-9][0-9]{0,8})\\b"));
    QVariantList numbers;
    auto matches = issue.globalMatch(body);
    while (matches.hasNext() && numbers.size() < 30) {
        const int number = matches.next().captured(1).toInt();
        if (!numbers.contains(number))
            numbers.append(number);
    }
    return numbers;
}
}

HostingViewModel::HostingViewModel(QObject *parent)
    : QObject(parent)
{
    resetRepository();
    state_["account"] = QString{};
    state_["saved"] = false;
    update();
}

HostingViewModel::~HostingViewModel()
{
    thread_.quit();
    thread_.wait();
}

void HostingViewModel::update(const QString &message, bool busy)
{
    state_["message"] = message;
    state_["busy"] = busy;
    emit changed();
}

void HostingViewModel::resetRepository()
{
    state_["repository"] = QVariantMap{};
    state_["pulls"] = QVariantList{};
    state_["pull"] = QVariantMap{};
    state_["related"] = QVariantList{};
    state_["relatedKind"] = QString{};
    state_["relatedPage"] = 1;
    state_["relatedNext"] = 0;
    state_["filter"] = QStringLiteral("open");
    state_["page"] = 1;
    state_["next"] = 0;
}

void HostingViewModel::request(HostingAction action, const QString &item, int page, Completion done,
                               const QString &candidate, const QVariantMap &fields, std::function<void()> failed)
{
    const auto repository = state_.value("repository").toMap().value("name").toString();
    const auto request = provider_.request(action, repository, item, page, fields);
    if (!request.url.isValid()) {
        update("Choose a valid GitHub repository or pull request first.");
        return;
    }
    const QString token = candidate.isEmpty() ? token_ : candidate;
    update({}, true);
    if (!transport_) {
        transport_ = new HostingTransport;
        transport_->moveToThread(&thread_);
        connect(&thread_, &QThread::finished, transport_, &QObject::deleteLater);
        thread_.start();
    }
    auto *transport = transport_;
    QMetaObject::invokeMethod(transport, [this, transport, action, request, token, done, failed]() {
        transport->send(request, token, [this, action, request, done, failed](HostingReply reply) {
            const auto result = provider_.decode(action, request, reply);
            QMetaObject::invokeMethod(this, [this, result, done, failed]() {
                if (!result.error.isEmpty()) {
                    if (failed)
                        failed();
                    update(result.error);
                    return;
                }
                done(result.data);
            }, Qt::QueuedConnection);
        });
    }, Qt::QueuedConnection);
}

void HostingViewModel::restore()
{
    if (restored_ || state_.value("busy").toBool())
        return;
    restored_ = true;
    update({}, true);
    auto *job = keychainJob<QKeychain::ReadPasswordJob>(this);
    connect(job, &QKeychain::Job::finished, this, [this, job]() {
        if (job->error() == QKeychain::EntryNotFound) {
            update();
        } else if (job->error() != QKeychain::NoError) {
            update("The system keychain is unavailable. Unlock it and reopen GitHub to retry.");
            restored_ = false;
        } else {
            state_["saved"] = true;
            if (GitHubProvider::validToken(job->textData()))
                verify(job->textData(), false);
            else
                update("The stored GitHub token is invalid. Remove or replace it.");
        }
    });
    job->start();
}

void HostingViewModel::verify(const QString &candidate, bool save)
{
    request(HostingAction::Account, {}, 1, [this, candidate, save](const QVariantMap &account) {
        if (!save) {
            token_ = candidate;
            state_["account"] = account.value("login");
            update();
            return;
        }
        auto *job = keychainJob<QKeychain::WritePasswordJob>(this);
        job->setTextData(candidate);
        connect(job, &QKeychain::Job::finished, this, [this, job, candidate, account]() {
            if (job->error() != QKeychain::NoError) {
                update("Could not save the token in the system keychain.");
                return;
            }
            token_ = candidate;
            state_["saved"] = true;
            state_["account"] = account.value("login");
            resetRepository();
            update();
        });
        job->start();
    }, candidate);
}

void HostingViewModel::connectToken(const QString &token)
{
    if (state_.value("busy").toBool())
        return;
    if (!GitHubProvider::validToken(token)) {
        update("Enter a GitHub personal access token.");
        return;
    }
    verify(token, true);
}

void HostingViewModel::disconnectAccount()
{
    if (state_.value("busy").toBool())
        return;
    update({}, true);
    auto *job = keychainJob<QKeychain::DeletePasswordJob>(this);
    connect(job, &QKeychain::Job::finished, this, [this, job]() {
        if (job->error() != QKeychain::NoError && job->error() != QKeychain::EntryNotFound) {
            update("Could not delete the token from the system keychain.");
            return;
        }
        token_.clear();
        state_["account"] = QString{};
        state_["saved"] = false;
        resetRepository();
        update();
    });
    job->start();
}

void HostingViewModel::selectRepository(const QString &input)
{
    if (state_.value("busy").toBool())
        return;
    const auto name = GitHubProvider::repositoryName(input);
    if (name.isEmpty()) {
        update("Enter a GitHub repository as owner/name or a GitHub clone URL.");
        return;
    }
    resetRepository();
    state_["repository"] = QVariantMap{{"name", name}};
    request(HostingAction::Repository, {}, 1, [this](const QVariantMap &repository) {
        state_["repository"] = repository;
        update();
        listPulls("open");
    }, {}, {}, [this]() { resetRepository(); });
}

void HostingViewModel::listPulls(const QString &filter, int page)
{
    if (state_.value("busy").toBool() || page < 1 || page > 1000)
        return;
    request(HostingAction::Pulls, filter, page, [this, filter, page](const QVariantMap &data) {
        state_["pulls"] = data.value("items");
        state_["page"] = page;
        state_["next"] = data.value("next");
        state_["filter"] = filter == "closed" ? "closed" : "open";
        state_["pull"] = QVariantMap{};
        state_["relatedKind"] = QString{};
        state_["related"] = QVariantList{};
        update();
    });
}

void HostingViewModel::showPull(const QVariantMap &pull)
{
    auto details = pull;
    details["issues"] = issueNumbers(pull.value("body").toString());
    state_["pull"] = details;
    state_["related"] = QVariantList{};
    state_["relatedKind"] = QString{};
}

void HostingViewModel::openPull(int number)
{
    if (state_.value("busy").toBool())
        return;
    request(HostingAction::Pull, QString::number(number), 1, [this](const QVariantMap &data) {
        showPull(data);
        update();
        loadRelated("checks");
    });
}

void HostingViewModel::loadRelated(const QString &kind, int page)
{
    if (state_.value("busy").toBool() || page < 1 || page > 1000)
        return;
    const auto pull = state_.value("pull").toMap();
    if (kind != "checks" && kind != "statuses" && kind != "comments")
        return;
    const auto action = kind == "comments" ? HostingAction::Comments
        : kind == "checks" ? HostingAction::Checks : HostingAction::Statuses;
    const auto item = action == HostingAction::Comments
        ? pull.value("number").toString() : pull.value("sha").toString();
    request(action, item, page, [this, kind, page](const QVariantMap &data) {
        state_["related"] = data.value("items");
        state_["relatedKind"] = kind;
        state_["relatedPage"] = page;
        state_["relatedNext"] = data.value("next");
        update();
    });
}

void HostingViewModel::createPull(const QString &title, const QString &head, const QString &base,
                                  const QString &body, const QString &issues)
{
    if (state_.value("busy").toBool() || token_.isEmpty())
        return;
    const auto titleText = title.trimmed();
    const auto headBranch = head.trimmed();
    const auto baseBranch = base.trimmed();
    if (titleText.isEmpty() || titleText.size() > 256 || headBranch.isEmpty() || baseBranch.isEmpty() ||
        headBranch == baseBranch || headBranch.size() > 255 || baseBranch.size() > 255 || body.size() > 32768) {
        update("Enter a title and two different branches. Check the field lengths.");
        return;
    }
    QString description = body;
    if (!issues.trimmed().isEmpty()) {
        QStringList references;
        const auto entries = issues.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts);
        static const QRegularExpression validIssue(QStringLiteral("\\A#?([1-9][0-9]{0,8})\\z"));
        for (const auto &entry : entries) {
            const auto match = validIssue.match(entry);
            if (!match.hasMatch() || references.size() >= 30) {
                update("Enter up to 30 issue numbers separated by spaces or commas.");
                return;
            }
            const auto reference = "#" + match.captured(1);
            if (!references.contains(reference))
                references.append(reference);
        }
        description += "\n\nRefs " + references.join(", ");
    }
    request(HostingAction::Create, {}, 1, [this](const QVariantMap &data) {
        showPull(data);
        auto pulls = state_.value("pulls").toList();
        if (state_.value("filter") == "open" && state_.value("page").toInt() == 1) {
            pulls.prepend(data);
            if (pulls.size() > 20)
                pulls.removeLast();
            state_["pulls"] = pulls;
        }
        update(QStringLiteral("Pull request #%1 created on GitHub.").arg(data.value("number").toInt()));
    }, {}, {{"title", titleText}, {"head", headBranch}, {"base", baseBranch}, {"body", description}});
}

void HostingViewModel::clone(const QString &destination)
{
    const auto source = state_.value("repository").toMap().value("cloneUrl").toString();
    if (!state_.value("busy").toBool() && !source.isEmpty() && !destination.trimmed().isEmpty())
        emit cloneRequested(source, destination.trimmed());
}

void HostingViewModel::openIssue(int number)
{
    const auto repository = state_.value("repository").toMap().value("name").toString();
    const auto issues = state_.value("pull").toMap().value("issues").toList();
    if (!repository.isEmpty() && issues.contains(number))
        QDesktopServices::openUrl(QUrl("https://github.com/" + repository + "/issues/" + QString::number(number)));
}
