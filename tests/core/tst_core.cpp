#include "app_view_model.h"
#include "commit_graph.h"
#include "commit_details.h"
#include "file_diff.h"
#include "git_backend_version.h"
#include "git_capabilities.h"
#include "git_cli.h"
#include "git_remote.h"
#include "gitlab_provider.h"
#include <QUrlQuery>
#include "hosting_provider.h"
#include "hosting_transport.h"
#include "repo_settings.h"
#include "repository_health.h"
#include "model_workflows.h"
#include "working_status.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QEventLoop>
#include <QImage>
#include <QJsonDocument>
#include <QLockFile>
#include <cstdlib>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTimer>
#include <QUuid>
#include <QtTest>

#include <cstdio>

using gitlane::GitCli;
using gitlane::GitCommand;

namespace {

bool fixtureGit(const QString &path, const QStringList &arguments,
                QByteArray *output = nullptr, int timestamp = 0)
{
    QProcess git;
    git.setWorkingDirectory(path);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GIT_CONFIG_NOSYSTEM"), QStringLiteral("1"));
#ifdef Q_OS_WIN
    environment.insert(QStringLiteral("GIT_CONFIG_GLOBAL"), QStringLiteral("NUL"));
#else
    environment.insert(QStringLiteral("GIT_CONFIG_GLOBAL"), QStringLiteral("/dev/null"));
#endif
    if (timestamp > 0) {
        const auto date = QStringLiteral("%1 +0000").arg(timestamp);
        environment.insert(QStringLiteral("GIT_AUTHOR_DATE"), date);
        environment.insert(QStringLiteral("GIT_COMMITTER_DATE"), date);
    }
    git.setProcessEnvironment(environment);
    git.start(QStringLiteral("git"), QStringList{
        QStringLiteral("-c"), QStringLiteral("user.name=GitLane Test"),
        QStringLiteral("-c"), QStringLiteral("user.email=fixture@example.invalid"),
        QStringLiteral("-c"), QStringLiteral("commit.gpgsign=false"),
    } + arguments);
    git.closeWriteChannel();
    if (!git.waitForFinished(15000) || git.exitStatus() != QProcess::NormalExit || git.exitCode() != 0) {
        qWarning().noquote() << git.readAllStandardError();
        return false;
    }
    if (output)
        *output = git.readAllStandardOutput().trimmed();
    return true;
}

QByteArray laneList(const std::vector<std::size_t> &lanes)
{
    QByteArray text;
    for (const auto lane : lanes) {
        if (!text.isEmpty())
            text.append(',');
        text.append(QByteArray::number(static_cast<qulonglong>(lane)));
    }
    return text.isEmpty() ? QByteArray("-") : text;
}

bool sidebarContains(const gitlane::AppViewModel &view, const QString &text)
{
    for (const auto &row : view.sidebarRows()) {
        if (row.toMap().value(QStringLiteral("label")).toString().contains(text))
            return true;
    }
    return false;
}

} // namespace

class CoreTest final : public QObject
{
    Q_OBJECT

private slots:
    void githubAuthenticationAndRateLimits()
    {
        const GitHubProvider provider;
        const auto request = provider.request(HostingAction::Account);
        QCOMPARE(request.url, QUrl("https://api.github.com/user"));
        const auto good = provider.decode(HostingAction::Account, request, {200, {}, "{\"login\":\"fixture\"}"});
        QCOMPARE(good.data.value("login").toString(), QString("fixture"));
        const auto rejected = provider.decode(HostingAction::Account, request, {401, {}, "{\"message\":\"private response\"}"});
        QVERIFY(rejected.error.contains("rejected"));
        QVERIFY(!rejected.error.contains("private response"));
        QVERIFY(rejected.data.isEmpty());
        const auto primary = provider.decode(HostingAction::Account, request,
            {403, {{"X-RateLimit-Remaining", "0"}}, "{}"});
        QVERIFY(primary.error.contains("rate limit"));
        for (const int code : {403, 429}) {
            const auto limited = provider.decode(HostingAction::Account, request,
                {code, {{"Retry-After", "90"}}, "{}"});
            QVERIFY(limited.error.contains("90 seconds"));
        }
        QVERIFY(provider.decode(HostingAction::Account, request, {403, {}, "{}"}).error.contains("permissions"));
        QVERIFY(!provider.decode(HostingAction::Account, request, {302, {{"Location", "https://elsewhere.invalid"}}, "{}"}).error.isEmpty());
        QVERIFY(!GitHubProvider::validToken("bogus with newline\n"));
        QVERIFY(GitHubProvider::validToken("github_pat_example_test_0000"));
    }

    void githubPaginationAndRepository()
    {
        const GitHubProvider provider;
        QCOMPARE(provider.repositoryName("git@github.com:Owner/repo.git"), QString("Owner/repo"));
        QCOMPARE(provider.repositoryName("https://github.com/Owner/repo"), QString("Owner/repo"));
        QVERIFY(provider.repositoryName("https://github.com@elsewhere.invalid/owner/repo").isEmpty());
        QVERIFY(provider.repositoryName("owner/..").isEmpty());

        const auto list = provider.request(HostingAction::Pulls, "Owner/repo", "closed", 2);
        QCOMPARE(list.url.toString(), QString("https://api.github.com/repos/Owner/repo/pulls?state=closed&per_page=20&page=2"));
        const QByteArray fixture = "[{\"number\":42,\"title\":\"Fix \\\"quotes\\\"\",\"user\":{\"login\":\"dev\"}}]";
        const auto page = provider.decode(HostingAction::Pulls, list,
            {200, {{"Link", "<https://api.github.com/repositories/123/pulls?page=3>; rel=\"next\", <https://api.github.com/repositories/123/pulls?page=7>; rel=\"last\""}}, fixture});
        QVERIFY2(page.error.isEmpty(), qPrintable(page.error));
        QCOMPARE(page.data.value("next").toInt(), 3);
        QCOMPARE(page.data.value("items").toList().first().toMap().value("number").toInt(), 42);
        for (const auto link : {"<https://elsewhere.invalid/pulls?page=3>; rel=\"next\"",
                                "<https://api.github.com/pulls?page=2>; rel=\"next\"",
                                "<http://api.github.com/pulls?page=3>; rel=\"next\""}) {
            QCOMPARE(provider.decode(HostingAction::Pulls, list, {200, {{"Link", link}}, fixture})
                         .data.value("next").toInt(), 0);
        }

        const auto repository = provider.request(HostingAction::Repository, "Owner/repo");
        const auto metadata = provider.decode(HostingAction::Repository, repository,
            {200, {}, "{\"full_name\":\"owner/repo\",\"clone_url\":\"https://elsewhere.invalid\",\"default_branch\":\"main\"}"});
        QCOMPARE(metadata.data.value("cloneUrl").toString(), QString("https://github.com/owner/repo.git"));
    }

    void githubPullRequestsAndChecks()
    {
        const GitHubProvider provider;
        const auto create = provider.request(HostingAction::Create, "owner/repo", {}, 1,
                                             {{"title", "Fix"}, {"head", "topic"}, {"base", "main"}, {"body", "Refs #4"}});
        QCOMPARE(create.url.path(), QString("/repos/owner/repo/pulls"));
        QCOMPARE(QJsonDocument::fromJson(create.body).object().value("body").toString(), QString("Refs #4"));
        const QByteArray pull = "{\"number\":42,\"title\":\"Fix\",\"state\":\"closed\",\"merged\":true,\"body\":\"Refs #4\"}";
        QCOMPARE(provider.decode(HostingAction::Create, create, {201, {}, pull}).data.value("number").toInt(), 42);
        QVERIFY(!provider.decode(HostingAction::Create, create, {422, {}, "{}"}).error.isEmpty());
        const auto detail = provider.request(HostingAction::Pull, "owner/repo", "42");
        QCOMPARE(provider.decode(HostingAction::Pull, detail, {200, {}, pull}).data.value("state").toString(), QString("merged"));

        const auto comments = provider.request(HostingAction::Comments, "owner/repo", "42");
        QCOMPARE(comments.url.path(), QString("/repos/owner/repo/pulls/42/comments"));
        QVERIFY(comments.body.isEmpty());
        const auto review = provider.decode(HostingAction::Comments, comments,
            {200, {}, "[{\"user\":{\"login\":\"peer\"},\"path\":\"app.cpp\",\"line\":4,\"body\":\"Review text\"}]"});
        QCOMPARE(review.data.value("items").toList().first().toMap().value("line").toInt(), 4);
        const auto sha = QString(40, 'a');
        const auto checks = provider.request(HostingAction::Checks, "owner/repo", sha);
        QVERIFY(checks.url.path().endsWith("/check-runs"));
        const auto check = provider.decode(HostingAction::Checks, checks,
            {200, {}, "{\"check_runs\":[{\"name\":\"build\",\"status\":\"completed\",\"conclusion\":\"success\"}]}"});
        QCOMPARE(check.data.value("items").toList().first().toMap().value("status").toString(), QString("success"));
        const auto statuses = provider.request(HostingAction::Statuses, "owner/repo", sha);
        QVERIFY(statuses.url.path().endsWith("/statuses"));
        const auto status = provider.decode(HostingAction::Statuses, statuses,
            {200, {}, "[{\"context\":\"legacy/build\",\"state\":\"pending\"}]"});
        QCOMPARE(status.data.value("items").toList().first().toMap().value("name").toString(), QString("legacy/build"));
    }

    void githubPublicHttpsSmoke()
    {
        if (!qEnvironmentVariableIsSet("GITLANE_TEST_PUBLIC_GITHUB"))
            QSKIP("Public network smoke is opt-in");
        HostingTransport transport;
        const GitHubProvider provider;
        const auto request = provider.request(HostingAction::Repository, "octocat/Hello-World");
        HostingResult result;
        bool finished = false;
        transport.send(request, {}, [&](const HostingReply &reply) {
            result = provider.decode(HostingAction::Repository, request, reply);
            finished = true;
        });
        QTRY_VERIFY_WITH_TIMEOUT(finished, 22000);
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.data.value("cloneUrl").toString(), QString("https://github.com/octocat/Hello-World.git"));
    }

    void gitLabRequestsAndResponses()
    {
        const auto instance = GitLabProvider::instanceUrl("https://git.example.test:8443/code/");
        QCOMPARE(instance.toString(), QString("https://git.example.test:8443/code"));
        for (const auto url : {"http://git.example.test", "https://alice@git.example.test",
                               "https://git.example.test/?q=other", "https://git.example.test/../other",
                               "https://git.example.test/code/api/v4", "https://git.example.test/code%2fother"})
            QVERIFY2(!GitLabProvider::instanceUrl(url).isValid(), url);
        const GitLabProvider provider(instance);
        const auto project = QStringLiteral("group/sub/project");
        QCOMPARE(provider.repositoryName("https://git.example.test:8443/code/group/sub/project.git"), project);
        QVERIFY(provider.repositoryName("https://git.example.test:9443/code/group/sub/project.git").isEmpty());
        QVERIFY(provider.repositoryName("https://other.example.test/code/group/sub/project.git").isEmpty());
        QCOMPARE(provider.issueUrl(project, 2).toString(),
                 QString("https://git.example.test:8443/code/group/sub/project/-/issues/2"));
        const auto metadata = provider.request(HostingAction::Repository, project);
        QCOMPARE(metadata.url.toEncoded(), QByteArray("https://git.example.test:8443/code/api/v4/projects/group%2Fsub%2Fproject"));
        const auto mrList = provider.request(HostingAction::Pulls, project, "merged", 2);
        QCOMPARE(QUrlQuery(mrList.url).queryItemValue("state"), QString("merged"));
        const QByteArray mergeRequest = "{\"iid\":7,\"title\":\"Fix\",\"description\":\"Refs #2\",\"head_pipeline\":{\"status\":\"success\"}}";
        const auto list = provider.decode(HostingAction::Pulls, mrList,
            {200, {{"X-Next-Page", "3"}}, "[" + mergeRequest + "]"});
        QCOMPARE(list.data.value("next").toInt(), 3);
        QCOMPARE(list.data.value("items").toList().first().toMap().value("number").toInt(), 7);
        const auto create = provider.request(HostingAction::Create, project, {}, 1,
                                             {{"title", "Fix"}, {"head", "topic"}, {"base", "main"}, {"body", "Refs #2"}});
        const auto json = QJsonDocument::fromJson(create.body).object();
        QCOMPARE(json.value("source_branch").toString(), QString("topic"));
        QCOMPARE(json.value("description").toString(), QString("Refs #2"));
        QCOMPARE(provider.decode(HostingAction::Create, create, {201, {}, mergeRequest}).data.value("number").toInt(), 7);
        const auto detail = provider.request(HostingAction::Pull, project, "7");
        QCOMPARE(provider.decode(HostingAction::Pull, detail, {200, {}, mergeRequest}).data.value("pipeline").toString(),
                 QString("success"));
        const auto comments = provider.request(HostingAction::Comments, project, "7");
        QVERIFY(comments.url.path().endsWith("/merge_requests/7/discussions"));
        QVERIFY(comments.body.isEmpty());
        const auto review = provider.decode(HostingAction::Comments, comments, {200, {},
            "[{\"notes\":[{\"body\":\"Looks good\",\"position\":{\"old_path\":\"main.cpp\",\"old_line\":4}},"
            "{\"body\":\"assigned\",\"system\":true}]}]"});
        QCOMPARE(review.data.value("items").toList().size(), 1);
        QCOMPARE(review.data.value("items").toList().first().toMap().value("path").toString(), QString("main.cpp"));
        const auto checks = provider.request(HostingAction::Checks, project, QString(40, 'b'));
        QVERIFY(checks.url.path().endsWith("/statuses"));
        QCOMPARE(provider.decode(HostingAction::Checks, checks,
            {200, {}, "[{\"name\":\"build\",\"status\":\"success\"}]"}).data.value("items").toList().size(), 1);
        QVERIFY(provider.decode(HostingAction::Account, {}, {0, {}, {}, true}).error.contains("TLS"));
        QVERIFY(provider.decode(HostingAction::Account, {}, {401, {}, {}}).error.contains("rejected"));
    }

    void hostingAttentionProviderQueries()
    {
        const GitHubProvider github;
        const GitLabProvider gitlab(QUrl("https://git.example.test:8443/code"));
        const auto gh = github.request(HostingAction::Attention, {}, "review", 1, {{"login", "contributor"}});
        QCOMPARE(QUrlQuery(gh.url).queryItemValue("q"), QString("is:pr is:open review-requested:contributor"));
        const auto ghItems = github.decode(HostingAction::Attention, gh, {200, {},
             "{\"items\":[{\"number\":1,\"repository_url\":\"https://api.github.com/repos/group/project\"},"
             "{\"number\":2,\"repository_url\":\"https://unrelated.test/repos/group/project\"}]}"});
        QCOMPARE(ghItems.data.value("items").toList().size(), 1);
        QCOMPARE(ghItems.data.value("items").toList().first().toMap().value("repository").toString(), QString("group/project"));
        const auto gl = gitlab.request(HostingAction::Attention, {}, "review", 1, {{"login", "contributor"}});
        QCOMPARE(gl.url.path(), QString("/code/api/v4/merge_requests"));
        QCOMPARE(QUrlQuery(gl.url).queryItemValue("reviewer_username"), QString("contributor"));
        const auto glItems = gitlab.decode(HostingAction::Attention, gl, {200, {},
            "[{\"iid\":7,\"references\":{\"full\":\"group/sub/project!7\"}},{\"iid\":8, "
            "\"web_url\":\"https://wrong.example.test/code/group/project/-/merge_requests/8\"}]"});
        QCOMPARE(glItems.data.value("items").toList().size(), 1);
        QCOMPARE(glItems.data.value("items").toList().first().toMap().value("repository").toString(),
                 QString("group/sub/project"));
    }

    void gitLabLocalHttps()
    {
        const auto endpoint = qEnvironmentVariable("GITLANE_TEST_GITLAB");
        if (endpoint.isEmpty())
            QSKIP("Run the local HTTPS fixture to exercise a self-hosted GitLab endpoint");
        const auto instance = GitLabProvider::instanceUrl(endpoint);
        const GitLabProvider provider(instance);
        HostingTransport transport(instance, true);
        const QString token = "glpat-synthetic_fixture_only";
        auto serve = [&](HostingTransport &network, const HostingRequest &request) {
            HostingReply reply;
            bool finished = false;
            QEventLoop loop;
            QTimer::singleShot(22000, &loop, &QEventLoop::quit);
            network.send(request, token, [&](const HostingReply &response) {
                reply = response;
                finished = true;
                loop.quit();
            });
            if (!finished)
                loop.exec();
            return reply;
        };
        const auto user = provider.request(HostingAction::Account);
        const auto account = serve(transport, user);
        if (qEnvironmentVariableIsSet("GITLANE_TEST_GITLAB_UNTRUSTED")) {
            QVERIFY(account.tlsError);
            QCOMPARE(account.status, 0);
            QVERIFY(provider.decode(HostingAction::Account, user, account).error.contains("TLS"));
            return;
        }
        QCOMPARE(provider.decode(HostingAction::Account, user, account).data.value("login").toString(), QString("fixture"));
        const auto repository = QStringLiteral("group/sub/project");
        const auto metadata = provider.request(HostingAction::Repository, repository);
        const auto project = provider.decode(HostingAction::Repository, metadata, serve(transport, metadata));
        QVERIFY2(project.error.isEmpty(), qPrintable(project.error));
        QCOMPARE(project.data.value("cloneUrl").toString(), endpoint + '/' + repository + ".git");
        const auto list = provider.request(HostingAction::Pulls, repository);
        QCOMPARE(provider.decode(HostingAction::Pulls, list, serve(transport, list)).data.value("items").toList().size(), 1);
        const auto view = provider.request(HostingAction::Pull, repository, "7");
        QCOMPARE(provider.decode(HostingAction::Pull, view, serve(transport, view)).data.value("number").toInt(), 7);
        const auto create = provider.request(HostingAction::Create, repository, {}, 1,
            {{"title", "Fixture"}, {"head", "topic"}, {"base", "main"}, {"body", "Refs #2"}});
        QCOMPARE(serve(transport, create).status, 201);
        auto redirect = user;
        redirect.url.setPath(instance.path() + "/api/v4/redirect");
        QCOMPARE(serve(transport, redirect).status, 302);
        auto outside = user;
        outside.url.setPort(instance.port() == 65535 ? 65534 : instance.port() + 1);
        QCOMPARE(serve(transport, outside).status, 0);
        auto otherTenant = user;
        otherTenant.url.setPath("/other/api/v4/user");
        QCOMPARE(serve(transport, otherTenant).status, 0);
        auto traversal = user;
        traversal.url.setPath(instance.path() + "/api/v4/../../../other/api/v4/user");
        QCOMPARE(serve(transport, traversal).status, 0);
    }

    void opensRepositoryPathsFromTheFolderPicker()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto repo = directory.filePath(QString::fromUtf8("مخزن نمونه"));
        QVERIFY(QDir().mkpath(repo));
        QVERIFY(fixtureGit(repo, {"init", "-b", "main"}));

        AppViewModel view;
        view.browseRepositoryFolders(directory.path());
        QTRY_VERIFY(!view.repositoryFolders().value("loading").toBool());
        const auto entries = view.repositoryFolders().value("entries").toList();
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().toMap().value("path").toString(), repo);

        view.openRepository(QUrl::fromLocalFile(repo).toString(QUrl::FullyEncoded));
        QTRY_COMPARE(view.repositoryState(), QString("unborn"));
        QCOMPARE(QDir::cleanPath(view.repositoryPath()), QDir::cleanPath(repo));
        view.openRepository("  " + repo + "  ");
        QCOMPARE(view.repositoryTabs().size(), 1);

        view.browseRepositoryFolders(directory.filePath("missing"));
        QTRY_VERIFY(!view.repositoryFolders().value("loading").toBool());
        QVERIFY(!view.repositoryFolders().value("error").toString().isEmpty());
    }

    void preparesBoundedModelWorkflowsFromLocalGit()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.path();
        const auto git = QStandardPaths::findExecutable("git");
        QVERIFY(fixtureGit(path, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(path, {"commit", "--allow-empty", "-m", "Start"}));
        QVERIFY(fixtureGit(path, {"branch", "base"}));
        const auto write = [&](const QString &name, const QByteArray &text) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
        };
        QVERIFY(write("docs.txt", "setup instructions\n"));
        QVERIFY(write("feature.txt", "runtime behavior\n"));
        QVERIFY(fixtureGit(path, {"add", "docs.txt", "feature.txt"}));
        QVERIFY(write("feature.txt", "unstaged sentinel\n"));
        const auto target = WriteTarget::fromPaths(path, directory.filePath(".git"), directory.filePath(".git"));
        const auto staged = readModelPrompt(target, git, "message", {}, {});
        QVERIFY2(staged.error.isEmpty(), qPrintable(staged.error));
        QVERIFY(staged.context.contains("setup instructions"));
        QVERIFY(staged.context.contains("runtime behavior"));
        QVERIFY(!staged.context.contains("unstaged sentinel"));
        QVERIFY(fixtureGit(path, {"commit", "-m", "Add docs and behavior"}));
        QByteArray oid;
        QVERIFY(fixtureGit(path, {"rev-parse", "HEAD"}, &oid));
        const QVariantMap source{{"commit", QString::fromLatin1(oid)},
                                 {"paths", QStringList{"docs.txt", "feature.txt"}}};
        const auto explain = readModelPrompt(target, git, "explain", source, {});
        QVERIFY2(explain.error.isEmpty(), qPrintable(explain.error));
        QVERIFY(explain.context.contains("Add docs and behavior"));
        const auto split = readModelPrompt(target, git, "split", source, {});
        QVERIFY2(split.error.isEmpty(), qPrintable(split.error));
        QVERIFY(split.context.contains("Eligible file paths: [\"docs.txt\",\"feature.txt\"]"));
        const auto pull = readModelPrompt(target, git, "pull", {{"base", "base"}, {"head", "main"}}, {});
        QVERIFY2(pull.error.isEmpty(), qPrintable(pull.error));
        QVERIFY(pull.context.contains("Base: base\nHead: main"));
        QVERIFY(pull.context.contains("runtime behavior"));
        QVERIFY(!readModelPrompt(target, git, "pull", {{"base", "main~1"}, {"head", "main"}}, {}).error.isEmpty());

        auto conflict = std::make_shared<ConflictPreview>();
        conflict->path = "feature.txt";
        conflict->text = true;
        conflict->sides[0].bytes = "old";
        conflict->sides[1].bytes = "new left";
        conflict->sides[2].bytes = "new right";
        const auto guidance = readModelPrompt(target, git, "conflict", {}, conflict);
        QVERIFY2(guidance.error.isEmpty(), qPrintable(guidance.error));
        QVERIFY(guidance.context.contains("Ours:\nnew left"));
        QVERIFY(guidance.context.contains("Theirs:\nnew right"));
        conflict->sides[2].bytes = QByteArray(33 * 1024, 'x');
        const auto oversizedConflict = readModelPrompt(target, git, "conflict", {}, conflict);
        QVERIFY(!oversizedConflict.error.isEmpty());
        QVERIFY(oversizedConflict.context.isEmpty());

        QVERIFY(write("large.txt", QByteArray(34 * 1024, 'a')));
        QVERIFY(fixtureGit(path, {"add", "large.txt"}));
        const auto oversizedDiff = readModelPrompt(target, git, "message", {}, {});
        QVERIFY(!oversizedDiff.error.isEmpty());
        QVERIFY(oversizedDiff.context.isEmpty());

        const QStringList paths{"docs.txt", "feature.txt"};
        const auto proposal = parseModelSplit(R"({"firstPaths":["docs.txt"],"firstMessage":"Add docs","secondMessage":"Add behavior"})", paths);
        QCOMPARE(proposal.value("firstPaths").toStringList(), QStringList{"docs.txt"});
        QVERIFY(parseModelSplit(R"({"firstPaths":["outside.txt"],"firstMessage":"Bad","secondMessage":"Plan"})", paths).isEmpty());
        QVERIFY(parseModelSplit(R"({"firstPaths":["docs.txt","docs.txt"],"firstMessage":"Bad","secondMessage":"Plan"})", paths).isEmpty());
        QVERIFY(parseModelSplit("plain text", paths).isEmpty());

        const auto localEndpoint = qEnvironmentVariable("GITLANE_OFFLINE_MODEL_URL");
        if (!localEndpoint.isEmpty()) {
            struct ConfigLocation {
                QByteArray original = qgetenv("XDG_CONFIG_HOME");
                ~ConfigLocation()
                {
                    if (original.isNull()) qunsetenv("XDG_CONFIG_HOME");
                    else qputenv("XDG_CONFIG_HOME", original);
                }
            } configLocation;
            QVERIFY(qputenv("XDG_CONFIG_HOME", directory.filePath("model-config").toLocal8Bit()));
            ModelConnectivity model;
            model.setRepository(1, target.commonDirectory);
            QVERIFY(model.save(true, localEndpoint, "offline-smollm2", false));
            model.setNeverSend(false);
            for (const auto &prompt : {staged, explain, pull, split, guidance}) {
                const auto review = model.reviewWorkflow(prompt.instruction, prompt.context, prompt.responseFormat);
                QVERIFY(!review.isEmpty());
                QVERIFY(model.responseFor(review).isEmpty());
                model.confirm(review);
                QTRY_VERIFY_WITH_TIMEOUT(!model.state().value("busy").toBool(), 20000);
                QVERIFY2(!model.responseFor(review).trimmed().isEmpty(),
                         qPrintable(model.state().value("status").toString()));
                if (!prompt.responseFormat.isEmpty())
                    QVERIFY(!parseModelSplit(model.responseFor(review), paths).isEmpty());
            }
        }
    }

    void modelRequestsRequireExactReviewAndRepositoryConsent()
    {
        using namespace gitlane;
#ifndef Q_OS_LINUX
        QSKIP("The loopback fixture runs on the Linux delivery platform.");
#endif
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        struct ConfigLocation {
            QByteArray original = qgetenv("XDG_CONFIG_HOME");
            ~ConfigLocation()
            {
                if (original.isNull())
                    qunsetenv("XDG_CONFIG_HOME");
                else
                    qputenv("XDG_CONFIG_HOME", original);
            }
        } configLocation;
        QVERIFY(qputenv("XDG_CONFIG_HOME", directory.filePath("config").toLocal8Bit()));

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QList<QPair<QByteArray, QByteArray>> captured;
        bool redirect = false;
        bool holdResponse = false;
        QPointer<QTcpSocket> heldConnection;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket,
                    [&, socket, incoming = QByteArray{}]() mutable {
                incoming += socket->readAll();
                const auto split = incoming.indexOf("\r\n\r\n");
                if (split < 0)
                    return;
                const auto headers = incoming.left(split);
                const QRegularExpression length("(?im)^content-length: ([0-9]+)\\r?$");
                const auto match = length.match(QString::fromLatin1(headers));
                if (!match.hasMatch() || incoming.size() < split + 4 + match.captured(1).toInt())
                    return;
                captured.append(qMakePair(headers, incoming.mid(split + 4)));
                if (holdResponse) {
                    heldConnection = socket;
                    return;
                }
                if (redirect) {
                    socket->write("HTTP/1.1 307 Temporary Redirect\r\nLocation: /alternate\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                } else {
                    const QByteArray reply = R"({"choices":[{"message":{"content":"OK"}}]})";
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: "
                                  + QByteArray::number(reply.size()) + "\r\n\r\n" + reply);
                }
                socket->disconnectFromHost();
            });
        });

        const auto base = QStringLiteral("http://127.0.0.1:%1/v1").arg(server.serverPort());
        ModelConnectivity client;
        client.setRepository(1, directory.filePath("first"));
        QVERIFY(!client.state().value("enabled").toBool());
        QVERIFY(client.state().value("neverSend").toBool());
        QVERIFY(!client.save(true, "http://192.0.2.1/v1", "fixture", false));
        QVERIFY(!client.save(true, "https://example.test/v1?key=fixture", "fixture", false));
        QVERIFY(client.save(true, base, "local fixture:model", false));
        client.previewConnection();
        QVERIFY(client.state().value("previewId").toString().isEmpty());
        QTest::qWait(50);
        QCOMPARE(captured.size(), 0);

        client.setNeverSend(false);
        client.previewConnection();
        const auto preview = client.state();
        const auto id = preview.value("previewId").toString();
        QVERIFY(!id.isEmpty());
        QCOMPARE(preview.value("destination").toString(), base + "/chat/completions");
        client.confirm("stale");
        QTest::qWait(50);
        QCOMPARE(captured.size(), 0);
        client.confirm(id);
        client.confirm(id);
        QTRY_COMPARE(captured.size(), 1);
        QCOMPARE(captured.first().second, preview.value("payload").toString().toUtf8());
        QVERIFY(captured.first().first.startsWith("POST /v1/chat/completions "));
        QVERIFY(!captured.first().first.contains("Authorization:"));
        QTRY_COMPARE(client.state().value("response").toString(), QString("OK"));

        client.previewConnection();
        const auto revoked = client.state().value("previewId").toString();
        ModelConnectivity other;
        other.setRepository(2, directory.filePath("first"));
        QVERIFY(!other.state().value("neverSend").toBool());
        other.setNeverSend(true);
        client.confirm(revoked);
        QTest::qWait(50);
        QCOMPARE(captured.size(), 1);

        client.setNeverSend(false);
        client.previewConnection();
        const auto previousTab = client.state().value("previewId").toString();
        client.setRepository(3, directory.filePath("second"));
        QVERIFY(client.state().value("neverSend").toBool());
        client.confirm(previousTab);
        QCOMPARE(captured.size(), 1);

        client.setNeverSend(false);
        redirect = true;
        client.previewConnection();
        client.confirm(client.state().value("previewId").toString());
        QTRY_VERIFY(!client.state().value("busy").toBool());
        QCOMPARE(captured.size(), 2);
        QVERIFY(client.state().value("response").toString().isEmpty());
        QVERIFY(client.state().value("status").toString().contains("307"));
        if (qEnvironmentVariableIsSet("GITLANE_TEST_MODEL_KEYCHAIN")) {
            redirect = false;
            const QString key = "synthetic-model-fixture-token";
            QVERIFY(client.save(true, base, "local fixture:model", true));
            client.saveKey(key);
            QTRY_VERIFY(!client.state().value("editingKey").toBool());
            QVERIFY(client.state().value("status").toString().contains("saved"));
            QVERIFY(!QJsonDocument(readJsonSettings({})).toJson().contains(key.toUtf8()));

            client.previewConnection();
            QVERIFY(!client.state().value("payload").toString().contains(key));
            client.confirm(client.state().value("previewId").toString());
            QTRY_COMPARE(captured.size(), 3);
            QVERIFY(captured.last().first.contains("Authorization: Bearer " + key.toLatin1()));
            QTRY_VERIFY(!client.state().value("busy").toBool());

            QVERIFY(client.save(true, base + "/other", "local fixture:model", true));
            client.previewConnection();
            client.confirm(client.state().value("previewId").toString());
            QTRY_VERIFY(!client.state().value("busy").toBool());
            QCOMPARE(captured.size(), 3);

            QVERIFY(client.save(true, base, "local fixture:model", true));
            client.deleteKey();
            QTRY_VERIFY(!client.state().value("editingKey").toBool());
            QVERIFY(client.state().value("status").toString().contains("removed"));
            client.previewConnection();
            client.confirm(client.state().value("previewId").toString());
            QTRY_VERIFY(!client.state().value("busy").toBool());
            QCOMPARE(captured.size(), 3);
        }
        QVERIFY(client.save(false, base, "local fixture:model", false));
        client.previewConnection();
        QVERIFY(client.state().value("previewId").toString().isEmpty());

        const auto path = directory.filePath("repo");
        QVERIFY(QDir().mkpath(path));
        QVERIFY(fixtureGit(path, {"init", "-b", "main"}));
        QFile stagedFile(path + "/example.txt");
        QVERIFY(stagedFile.open(QIODevice::WriteOnly));
        QVERIFY(stagedFile.write("only staged changes go to the preview") > 0);
        stagedFile.close();
        QVERIFY(fixtureGit(path, {"add", "example.txt"}));
        QVERIFY(client.save(true, base, "local fixture:model", false));
        redirect = false;
        AppViewModel view;
        view.initialize({path}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.startupDone());
        auto *model = qobject_cast<ModelConnectivity *>(view.modelConnectivity());
        QVERIFY(model);
        model->setNeverSend(false);
        view.setCommitDraft("existing draft");
        const auto count = captured.size();
        view.beginModelWorkflow("message", {});
        QTRY_VERIFY(!view.modelWorkflow().value("review").toString().isEmpty());
        QVERIFY(model->state().value("payload").toString().contains("only staged changes go to the preview"));
        QCOMPARE(captured.size(), count);
        QVERIFY(view.acceptModelWorkflow().isEmpty());
        const auto request = view.modelWorkflow().value("review").toString();
        model->confirm(request);
        QTRY_COMPARE(model->responseFor(request), QString("OK"));
        QCOMPARE(view.commitDraft(), QString("existing draft"));
        QCOMPARE(view.acceptModelWorkflow().value("text").toString(), QString("OK"));
        QCOMPARE(view.commitDraft(), QString("OK"));
        QVERIFY(view.acceptModelWorkflow().isEmpty());
        QByteArray stagedPath;
        QVERIFY(fixtureGit(path, {"diff", "--cached", "--name-only"}, &stagedPath));
        QCOMPARE(stagedPath, QByteArray("example.txt"));

        view.beginModelWorkflow("message", {});
        view.cancelModelWorkflow();
        QTest::qWait(50);
        QCOMPARE(captured.size(), count + 1);
        QVERIFY(view.modelWorkflow().value("review").toString().isEmpty());

        holdResponse = true;
        view.beginModelWorkflow("message", {});
        QTRY_VERIFY(!view.modelWorkflow().value("review").toString().isEmpty());
        model->confirm(view.modelWorkflow().value("review").toString());
        QTRY_COMPARE(captured.size(), count + 2);
        QVERIFY(model->state().value("busy").toBool());
        view.cancelModelWorkflow();
        QVERIFY(!model->state().value("busy").toBool());
        QTRY_VERIFY(!heldConnection || heldConnection->state() == QAbstractSocket::UnconnectedState);
        QVERIFY(view.acceptModelWorkflow().isEmpty());
        QCOMPARE(view.commitDraft(), QString("OK"));
    }

    void protectsReviewedRepositoryMaintenance()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.path();
        QDir repo(path);
        QVERIFY(fixtureGit(path, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(path, {"config", "gc.reflogExpire", "now"}));
        QVERIFY(fixtureGit(path, {"config", "gc.reflogExpireUnreachable", "now"}));
        QVERIFY(fixtureGit(path, {"commit", "--allow-empty", "-m", "root"}));
        QByteArray head;
        QVERIFY(fixtureGit(path, {"rev-parse", "HEAD"}, &head));
        QVERIFY(fixtureGit(path, {"commit", "--allow-empty", "-m", "reflog only"}));
        QByteArray reflogOnly;
        QVERIFY(fixtureGit(path, {"rev-parse", "HEAD"}, &reflogOnly));
        QVERIFY(fixtureGit(path, {"reset", "--hard", QString::fromLatin1(head)}));
        const auto gitDirectory = repo.filePath(".git");
        const auto target = WriteTarget::fromPaths(path, gitDirectory, gitDirectory);
        const auto git = QStandardPaths::findExecutable("git");
        const auto object = [&](const QByteArray &id) {
            return QDir(gitDirectory).filePath("objects/" + QString::fromLatin1(id.left(2) + '/' + id.mid(2)));
        };
        auto loose = [&](const QString &name, const QByteArray &data, QByteArray &id) {
            QFile file(repo.filePath(name));
            if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
                return false;
            file.close();
            return fixtureGit(path, {"hash-object", "-w", name}, &id);
        };
        auto age = [](const QString &filePath) {
            QFile file(filePath);
            return file.open(QIODevice::ReadOnly) &&
                file.setFileTime(QDateTime::currentDateTimeUtc().addDays(-60), QFileDevice::FileModificationTime);
        };
        QByteArray obsolete, recent, staged;
        QVERIFY(loose("obsolete", "old candidate", obsolete));
        QVERIFY(loose("recent", "new object", recent));
        QVERIFY(loose("staged", "protected by the index", staged));
        QVERIFY(fixtureGit(path, {"add", "staged"}));
        QVERIFY(age(object(obsolete)));
        QVERIFY(age(object(reflogOnly)));
        QVERIFY(age(object(staged)));

        const auto review = reviewMaintenance(target, git, "prune");
        QCOMPARE(review.error, QString{});
        QCOMPARE(review.objects, QStringList{QString::fromLatin1(obsolete)});
        QVERIFY(QFileInfo::exists(object(obsolete)));
        WritePlan plan;
        plan.requiresRecovery = false;
        plan.maintenance = review;
        GitWriteQueue writes;
        QSignalSpy finished(&writes, &GitWriteQueue::finished);
        auto result = [&] { return qvariant_cast<WriteResult>(finished.takeFirst().at(0)); };

        QFile lock(QDir(gitDirectory).filePath("index.lock"));
        QVERIFY(lock.open(QIODevice::WriteOnly));
        lock.close();
        writes.submit(target, git, plan);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(result().state, WriteState::HistoryPreflight);
        QVERIFY(lock.remove());
        QVERIFY(QFileInfo::exists(object(obsolete)));

        QTemporaryDir linked;
        QVERIFY(fixtureGit(path, {"worktree", "add", "--detach", linked.path()}));
        QCOMPARE(reviewMaintenance(target, git, "prune").error, QString("worktrees"));
        QVERIFY(fixtureGit(path, {"worktree", "remove", linked.path()}));

        // A newly reachable candidate invalidates the consent captured by the dry run.
        QVERIFY(fixtureGit(path, {"update-ref", "refs/tags/guard", QString::fromLatin1(obsolete)}));
        writes.submit(target, git, plan);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(result().state, WriteState::HistoryPreflight);
        QVERIFY(fixtureGit(path, {"update-ref", "-d", "refs/tags/guard"}));
        QVERIFY(QFileInfo::exists(object(obsolete)));

        QFile blockedBackup(QDir(gitDirectory).filePath("localgit-maintenance"));
        QVERIFY(blockedBackup.open(QIODevice::WriteOnly));
        blockedBackup.close();
        writes.submit(target, git, plan);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(result().state, WriteState::Failed);
        QVERIFY(blockedBackup.remove());
        QVERIFY(QFileInfo::exists(object(obsolete)));

#ifdef Q_OS_LINUX
        WritePlan hold;
        hold.requiresRecovery = false;
        hold.steps = {{{"-c", "alias.pause=!sleep 1", "pause"}, Refs, {}}};
        const auto holdId = writes.submit(target, git, hold);
        const auto cancelledId = writes.submit(target, git, plan);
        writes.cancel(cancelledId);
        QTRY_COMPARE(finished.size(), 2);
        const auto cancelled = result();
        QCOMPARE(cancelled.id, cancelledId);
        QCOMPARE(cancelled.state, WriteState::Cancelled);
        QCOMPARE(result().id, holdId);
        QVERIFY(QFileInfo::exists(object(obsolete)));

        // Fail the post-prune check once. The original object must be restored.
        QFile wrapper(repo.filePath("fixture-git"));
        QVERIFY(wrapper.open(QIODevice::WriteOnly));
        const auto script = QByteArray("#!/bin/sh\ncase \" $* \" in *' fsck '*)\n")
            + "test -e '" + object(obsolete).toUtf8() + "' || exit 1 ;; esac\n"
            + "exec '" + git.toUtf8() + "' \"$@\"\n";
        QCOMPARE(wrapper.write(script), qint64(script.size()));
        wrapper.close();
        QVERIFY(wrapper.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        writes.submit(target, wrapper.fileName(), plan);
        QTRY_COMPARE(finished.size(), 1);
        const auto recovered = result();
        QCOMPARE(recovered.state, WriteState::PartialFailure);
        QVERIFY(!recovered.maintenanceBackup.isEmpty());
        QVERIFY(QFileInfo::exists(object(obsolete)));
#endif

        writes.submit(target, git, plan);
        QTRY_COMPARE(finished.size(), 1);
        const auto pruned = result();
        QCOMPARE(pruned.state, WriteState::Succeeded);
        QVERIFY(!pruned.maintenanceBackup.isEmpty());
        const QDir backup(QDir(gitDirectory).filePath("localgit-maintenance/" + pruned.maintenanceBackup));
        QVERIFY(backup.exists("SHA256SUMS"));
        QVERIFY(backup.exists("objects/" + QString::fromLatin1(obsolete.left(2) + '/' + obsolete.mid(2))));
        QVERIFY(!QFileInfo::exists(object(obsolete)));
        QFile reflog(QDir(gitDirectory).filePath("logs/HEAD"));
        QVERIFY(reflog.open(QIODevice::ReadOnly));
        const auto before = reflog.readAll();
        reflog.close();

        for (const auto &action : {QString("repack"), QString("gc")}) {
            plan.maintenance = reviewMaintenance(target, git, action);
            QVERIFY(plan.maintenance->error.isEmpty());
            writes.submit(target, git, plan);
            QTRY_COMPARE(finished.size(), 1);
            QCOMPARE(result().state, WriteState::Succeeded);
            for (const auto &id : {head, reflogOnly, recent, staged})
                QVERIFY(fixtureGit(path, {"cat-file", "-e", QString::fromLatin1(id)}));
            QVERIFY(fixtureGit(path, {"fsck", "--full", "--no-dangling"}));
        }
        QVERIFY(reflog.open(QIODevice::ReadOnly));
        QCOMPARE(reflog.readAll(), before);

        AppViewModel view;
        view.initialize({path}, git);
        QTRY_VERIFY(view.startupDone());
        QTRY_COMPARE(view.repositoryState(), QString("repository"));
        const auto maintenanceState = [&] {
            return view.repositoryHealth().value("maintenance").toMap().value("state").toString();
        };
        view.reviewRepositoryMaintenance("gc");
        QTRY_COMPARE(maintenanceState(), QString("ready"));
        view.cancelRepositoryMaintenance();
        QCOMPARE(maintenanceState(), QString{});
        view.confirmRepositoryMaintenance();
        QCOMPARE(maintenanceState(), QString{});
        view.reviewRepositoryMaintenance("repack");
        QTRY_COMPARE(maintenanceState(), QString("ready"));
        view.confirmRepositoryMaintenance();
        QTRY_COMPARE(maintenanceState(), QString("succeeded"));
    }

    void inspectsRepositoryHealthWithoutPersistingSecrets()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto write = [&](const QString &path, const QByteArray &contents) {
            QFile file(directory.filePath(path));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
        };
        const QByteArray regexSample = "glpat-FixtureOnly0123456789_abcdef";
        const QByteArray entropySample = "9Jk4Mz7Rv2Ns5Qp3Tx6Wb8";
        const QByteArray dirtySample = "v9T2zM5q5R7jH4k0DcF8C";
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(write("public.txt", "password = aaaaaaaaaaaaaaaaaaaa\nchecksum = 49e408b3208bc3093757a1c2db938d3590f3f412\n"));
        QVERIFY(fixtureGit(root, {"add", "public.txt"}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}, nullptr, 1600000000));
        QVERIFY(fixtureGit(root, {"branch", "old-topic"}));
        QVERIFY(write("committed.txt", "provider token: " + regexSample + "\n"));
        QVERIFY(write("dirty.txt", "ordinary value\n"));
        QFile large(directory.filePath("archive.bin"));
        QVERIFY(large.open(QIODevice::WriteOnly));
        QVERIFY(large.resize(10 * 1024 * 1024));
        large.close();
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "New files"}));
        QVERIFY(fixtureGit(root, {"branch", "recent-topic"}));
        QVERIFY(write("staged.txt", "api_key = " + entropySample + "\n"));
        QVERIFY(fixtureGit(root, {"add", "staged.txt"}));
        QVERIFY(write("dirty.txt", "password = " + dirtySample + "\n"));
        QVERIFY(write("untracked.txt", "secret = " + entropySample + "\n"));
        QByteArray before, after;
        QVERIFY(fixtureGit(root, {"--no-optional-locks", "status", "--porcelain"}, &before));

        const auto target = WriteTarget::fromPaths(root, directory.filePath(".git"), directory.filePath(".git"));
        const auto report = readRepositoryHealth(target);
        QCOMPARE(report.value("state").toString(), QString("ready"));
        const auto findings = report.value("secrets").toList();
        QCOMPARE(findings.size(), 3);
        QMap<QString, QString> rules;
        for (const auto &finding : findings) {
            const auto row = finding.toMap();
            QCOMPARE(row.value("line").toInt(), 1);
            rules[row.value("source").toString()] = row.value("rule").toString();
        }
        QCOMPARE(rules.value("HEAD"), QString("provider-token"));
        QCOMPARE(rules.value("Index"), QString("high-entropy-assignment"));
        QCOMPARE(rules.value("Worktree"), QString("high-entropy-assignment"));
        const auto sizes = report.value("large").toList();
        QCOMPARE(sizes.size(), 1);
        QCOMPARE(sizes.first().toMap().value("path").toString(), QString("archive.bin"));
        const auto branches = report.value("branches").toList();
        QCOMPARE(branches.size(), 1);
        QCOMPARE(branches.first().toMap().value("name").toString(), QString("old-topic"));
        QVERIFY(report.value("storage").toMap().value("loose").toInt() > 0);
        const auto serialized = QJsonDocument(QJsonObject::fromVariantMap(report)).toJson();
        for (const auto &sample : {regexSample, entropySample, dirtySample})
            QVERIFY(!serialized.contains(sample));

        const auto inventory = [](const QString &parent) {
            QMap<QString, QByteArray> files;
            QDirIterator iterator(parent, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
            while (iterator.hasNext()) {
                QFile file(iterator.next());
                if (file.open(QIODevice::ReadOnly)) {
                    QCryptographicHash hash(QCryptographicHash::Sha256);
                    hash.addData(&file);
                    files.insert(QDir(parent).relativeFilePath(file.fileName()), hash.result());
                }
            }
            return files;
        };
        AppViewModel view;
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_COMPARE(view.repositoryState(), QString("repository"));
        const auto configPath = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        const auto gitInventory = inventory(directory.filePath(".git"));
        const auto configInventory = inventory(configPath);
        view.scanRepositoryHealth();
        QCOMPARE(view.repositoryHealth().value("state").toString(), QString("loading"));
        QTRY_COMPARE(view.repositoryHealth().value("state").toString(), QString("ready"));
        QCOMPARE(view.repositoryHealth(), report);
        QCOMPARE(inventory(directory.filePath(".git")), gitInventory);
        QCOMPARE(inventory(configPath), configInventory);
        QVERIFY(fixtureGit(root, {"--no-optional-locks", "status", "--porcelain"}, &after));
        QCOMPARE(after, before);
        QVERIFY(!QFileInfo::exists(directory.filePath("health.json")));
        QVERIFY(!QFileInfo::exists(directory.filePath(".git/health.json")));
    }

    void linksPinnedLibgit2()
    {
        const auto version = gitlane::core::gitBackendVersion();
        QCOMPARE(version.major, 1);
        QCOMPARE(version.minor, 9);
        QCOMPARE(version.patch, 7);
    }

    void streamsLiteralArgumentsAndProgress()
    {
        GitCli cli;
        QSignalSpy finished(&cli, &GitCli::finished);
        QSignalSpy progress(&cli, &GitCli::progress);
        QByteArray stdoutBytes;
        QByteArray stderrBytes;
        connect(&cli, &GitCli::standardOutput, &cli, [&](const QByteArray &bytes) { stdoutBytes += bytes; });
        connect(&cli, &GitCli::standardError, &cli, [&](const QByteArray &bytes) { stderrBytes += bytes; });
        const QString argument = QStringLiteral("a path with spaces; literal");
        GitCommand command;
        command.executable = QCoreApplication::applicationFilePath();
        command.arguments = QStringList{QStringLiteral("--fixture-stream"), argument};
        command.environment.insert(QStringLiteral("GITLANE_TEST_MARKER"), QStringLiteral("present"));
        command.environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("1"));
        QVERIFY(cli.start(command));
        QVERIFY(!cli.start(command));
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished[0][0].value<GitCli::Outcome>(), GitCli::Outcome::Success);
        QCOMPARE(finished[0][1].toInt(), 0);
        QCOMPARE(stdoutBytes, QByteArray("0:present:") + argument.toUtf8());
        QVERIFY(stderrBytes.contains("Receiving objects: 42%"));
        QCOMPARE(progress.count(), 2);
        QCOMPARE(progress[0][0].toInt(), 42);
        QCOMPARE(progress[1][0].toInt(), 99);
    }

    void reportsFailuresAndStopsProcess()
    {
        GitCli cli;
        QSignalSpy finished(&cli, &GitCli::finished);
        GitCommand command;
        command.executable = QCoreApplication::applicationFilePath() + QStringLiteral(".missing");
        QVERIFY(cli.start(command));
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.takeFirst()[0].value<GitCli::Outcome>(), GitCli::Outcome::FailedToStart);

        command.executable = QCoreApplication::applicationFilePath();
        command.arguments = QStringList{QStringLiteral("--fixture-exit")};
        QVERIFY(cli.start(command));
        QTRY_COMPARE(finished.count(), 1);
        const auto failed = finished.takeFirst();
        QCOMPARE(failed[0].value<GitCli::Outcome>(), GitCli::Outcome::Failed);
        QCOMPARE(failed[1].toInt(), 7);

        command.arguments = QStringList{QStringLiteral("--fixture-wait")};
        QVERIFY(cli.start(command));
        cli.cancel();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.takeFirst()[0].value<GitCli::Outcome>(), GitCli::Outcome::Cancelled);

        command.timeoutMs = 30;
        QVERIFY(cli.start(command));
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.takeFirst()[0].value<GitCli::Outcome>(), GitCli::Outcome::TimedOut);
    }

    void persistsProfilesAndWorktreeShortcutsAndRunsPaletteCommands()
    {
        using namespace gitlane;
        struct ConfigScope {
            QString previous = QCoreApplication::applicationName();
            bool wasEnabled = QStandardPaths::isTestModeEnabled();
            QString name = "gitlane-productivity-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
            ConfigScope()
            {
                QCoreApplication::setApplicationName(name);
                QStandardPaths::setTestModeEnabled(true);
            }
            ~ConfigScope()
            {
                const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
                if (QDir(directory).dirName() == name)
                    QDir(directory).removeRecursively();
                QCoreApplication::setApplicationName(previous);
                QStandardPaths::setTestModeEnabled(wasEnabled);
            }
        } settings;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.filePath("main");
        const auto linked = directory.filePath("linked");
        QVERIFY(QDir().mkpath(root));
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"commit", "--allow-empty", "-m", "Base"}));
        QVERIFY(fixtureGit(root, {"worktree", "add", "-b", "linked", linked}));
        QVERIFY(updateJsonSetting({}, "unrelated", "keep this value"));
        saveRepositorySidebarVisible(QFileInfo(root).canonicalFilePath(), false);
        const auto git = QStandardPaths::findExecutable("git");

        {
            AppViewModel view;
            QSignalSpy opened(&view, &AppViewModel::openProductivityView);
            view.initialize({root, linked}, git);
            QTRY_VERIFY(view.startupDone());
            QTRY_VERIFY(view.changesWritable());
            const auto first = view.repositoryTabs().first().toMap().value("id").toInt();
            const auto linkedId = view.activeRepository();
            QCOMPARE(view.productivityPreferences().value("profile").toString(), QString("Default"));

            QVERIFY(view.editProductivity("global", "createProfile", "Keyboard review"));
            QTRY_COMPARE(view.productivityPreferences().value("profile").toString(), QString("Keyboard review"));
            QVERIFY(view.editProductivity("global", "theme", "light"));
            QTRY_COMPARE(view.productivityPreferences().value("theme").toString(), QString("light"));
            QVERIFY(!view.editProductivity("global", "shortcut", "ctrl+o", "history"));
            QVERIFY(view.productivityPreferences().value("feedback").toString().contains("already assigned"));
            QCOMPARE(view.productivityPreferences().value("shortcuts").toMap().value("history").toString(), QString("Ctrl+1"));

            view.activateRepository(first);
            QVERIFY(!view.sidebarVisible());
            QVERIFY(view.editProductivity("repository", "theme", "high-contrast"));
            QTRY_COMPARE(view.productivityPreferences().value("theme").toString(), QString("high-contrast"));
            QVERIFY(view.editProductivity("repository", "shortcut", "Ctrl+Alt+9", "history"));
            QTRY_COMPARE(view.productivityPreferences().value("shortcuts").toMap().value("history").toString(), QString("Ctrl+Alt+9"));
            view.executeProductivityCommand("refs");
            QVERIFY(view.sidebarVisible());
            view.executeProductivityCommand("refs");
            QVERIFY(!view.sidebarVisible());

            QVERIFY(!view.findCommands("gtflw").isEmpty());
            QCOMPARE(view.findCommands("gtflw").first().toMap().value("id").toString(), QString("flow"));
            view.executeProductivityCommand("flow");
            QCOMPARE(opened.count(), 1);
            QCOMPARE(opened.last().first().toString(), QString("flow"));
            view.executeProductivityCommand("next");
            QCOMPARE(view.activeRepository(), linkedId);
            QCOMPARE(view.productivityPreferences().value("theme").toString(), QString("light"));
            QVERIFY(view.editProductivity("repository", "profile", "Default"));
            QTRY_COMPARE(view.productivityPreferences().value("theme").toString(), QString("dark"));
        }
        QCOMPARE(readJsonSettings({}).value("unrelated").toString(), QString("keep this value"));
        AppViewModel reopened;
        reopened.initialize({linked, root}, git);
        QTRY_VERIFY(reopened.changesWritable());
        QTRY_COMPARE(reopened.productivityPreferences().value("theme").toString(), QString("high-contrast"));
        QCOMPARE(reopened.productivityPreferences().value("shortcuts").toMap().value("history").toString(), QString("Ctrl+Alt+9"));
        QVERIFY(!reopened.sidebarVisible());
        reopened.executeProductivityCommand("next");
        QCOMPARE(reopened.productivityPreferences().value("profile").toString(), QString("Default"));
        QCOMPARE(reopened.productivityPreferences().value("shortcuts").toMap().value("history").toString(), QString("Ctrl+1"));
    }

    void followsRenamedFileHistoryAndBlamesAtEachRevision()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto oldName = QString("old [name].txt");
        const auto newName = QString("new name.txt");
        const auto put = [&](const QString &name, const QByteArray &contents) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"config", "core.autocrlf", "false"}));
        const auto original = QByteArray("first line\nsecond line\nkeep this line\n");
        QVERIFY(put(oldName, original));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Initial file"}));
        QByteArray initial;
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &initial));
        QVERIFY(fixtureGit(root, {"mv", "--", oldName, newName}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Rename file"}));
        QVERIFY(put(newName, "first line\nsecond rewritten\nkeep this line\n"));
        QVERIFY(put("binary.dat", QByteArray("binary\0file", 11)));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "--author", "Second author <second@example.invalid>", "-m", "Edit file"}));
        QByteArray tip;
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &tip));

        AppViewModel view;
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        view.inspectFile("history", newName);
        QTRY_COMPARE(view.fileInvestigation().value("state").toString(), QString("ready"));
        const auto history = view.fileInvestigation().value("rows").toList();
        QCOMPARE(history.size(), 3);
        QCOMPARE(history.at(0).toMap().value("subject").toString(), QString("Edit file"));
        QCOMPARE(history.at(1).toMap().value("previousPath").toString(), oldName);
        QCOMPARE(history.at(2).toMap().value("path").toString(), oldName);
        QCOMPARE(history.at(2).toMap().value("id").toByteArray(), initial);

        view.inspectFile("blame", newName);
        QTRY_COMPARE(view.fileInvestigation().value("state").toString(), QString("ready"));
        const auto blame = view.fileInvestigation().value("rows").toList();
        QCOMPARE(blame.size(), 3);
        QCOMPARE(blame.at(0).toMap().value("id").toByteArray(), initial);
        QCOMPARE(blame.at(1).toMap().value("id").toByteArray(), tip);
        QCOMPARE(blame.at(1).toMap().value("author").toString(), QString("Second author"));
        QCOMPARE(blame.at(1).toMap().value("content").toString(), QString("second rewritten"));

        view.inspectFile("history", newName);
        view.inspectFile("blame", oldName, QString::fromLatin1(initial));
        QTRY_COMPARE(view.fileInvestigation().value("state").toString(), QString("ready"));
        QCOMPARE(view.fileInvestigation().value("path").toString(), oldName);
        QCOMPARE(view.fileInvestigation().value("rows").toList().at(1).toMap().value("content").toString(), QString("second line"));
        view.inspectFile("blame", "binary.dat");
        QTRY_COMPARE(view.fileInvestigation().value("state").toString(), QString("binary"));
        view.inspectFile("blame", "../outside");
        QTRY_COMPARE(view.fileInvestigation().value("state").toString(), QString("unavailable"));
    }

    void createsAndFinishesGitFlowBranchesFromReviewedRefs()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"commit", "--allow-empty", "-m", "Primary"}));
        QByteArray main, development, feature, actual;
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &main));
        QVERIFY(fixtureGit(root, {"switch", "-c", "develop"}));
        QVERIFY(fixtureGit(root, {"commit", "--allow-empty", "-m", "Development"}));
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &development));
        QVERIFY(fixtureGit(root, {"switch", "main"}));

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(view.previewFlow("start", "release", "beta").value("commit").toByteArray(), development);
        QCOMPARE(view.previewFlow("start", "hotfix", "urgent").value("commit").toByteArray(), main);
        const auto preview = view.previewFlow("start", "feature", "test");
        QCOMPARE(preview.value("branch").toString(), QString("feature/test"));
        QCOMPARE(preview.value("source").toString(), QString("develop"));
        QCOMPARE(preview.value("commit").toByteArray(), development);
        view.executeFlow(preview);
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(fixtureGit(root, {"rev-parse", "feature/test"}, &actual));
        QCOMPARE(actual, development);
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, main);
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(view.previewFlow("start", "feature", "test").contains("error"));
        QVERIFY(view.previewFlow("finish", "feature", "test").contains("error"));

        QVERIFY(fixtureGit(root, {"switch", "feature/test"}));
        QVERIFY(fixtureGit(root, {"commit", "--allow-empty", "-m", "Feature"}));
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &feature));
        QVERIFY(fixtureGit(root, {"switch", "develop"}));
        view.gitWriteCompleted(view.activeRepository(), All);
        QTRY_COMPARE(view.headName(), QString("develop"));
        QTRY_VERIFY(view.changesWritable());
        const auto finish = view.previewFlow("finish", "feature", "test");
        QCOMPARE(finish.value("commit").toByteArray(), feature);
        view.executeFlow(finish);
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, feature);
        QVERIFY(fixtureGit(root, {"rev-parse", "main"}, &actual));
        QCOMPARE(actual, main);
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, development);
    }

    void managesStashStackAndRestoresConflicts()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
        };
        const auto read = [&](const QString &name) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"config", "user.name", "GitLane Fixture"}));
        QVERIFY(fixtureGit(root, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(put("tracked.txt", "base\n"));
        QVERIFY(put("other.txt", "before\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        QVERIFY(put("tracked.txt", "staged\n"));
        QVERIFY(fixtureGit(root, {"add", "tracked.txt"}));
        QVERIFY(put("other.txt", "working\n"));
        QVERIFY(put("untracked.txt", "retain me\n"));
        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        view.runRepositoryAction("stash-push", "first fixture", {}, true);
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.repositoryTools().value("stashes").toList().size(), 1);
        QTRY_VERIFY(view.changesWritable());
        auto stash = view.repositoryTools().value("stashes").toList().first().toMap();
        const auto selector = stash.value("selector").toString();
        const auto id = stash.value("id").toString();
        QCOMPARE(read("tracked.txt"), QByteArray("base\n"));
        QVERIFY(!QFileInfo::exists(directory.filePath("untracked.txt")));
        const auto log = read(".git/logs/refs/stash");
        QVERIFY(!log.isEmpty());

        view.runRepositoryAction("stash-apply", selector, id, true);
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QByteArray index;
        QVERIFY(fixtureGit(root, {"show", ":tracked.txt"}, &index));
        QCOMPARE(index, QByteArray("staged"));
        QCOMPARE(read("other.txt"), QByteArray("working\n"));
        QCOMPARE(read("untracked.txt"), QByteArray("retain me\n"));
        QCOMPARE(read(".git/logs/refs/stash"), log);
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(read("other.txt"), QByteArray("before\n"));

        view.runRepositoryAction("stash-pop", selector, id, true);
        QTRY_COMPARE(writes.size(), 4);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.repositoryTools().value("stashes").toList().isEmpty());
        QVERIFY(!QFileInfo::exists(directory.filePath(".git/logs/refs/stash")));
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 5);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(read(".git/logs/refs/stash"), log);
        QVERIFY(!QFileInfo::exists(directory.filePath("untracked.txt")));

        QVERIFY(put("other.txt", "second\n"));
        view.runRepositoryAction("stash-push", "second fixture");
        QTRY_COMPARE(writes.size(), 6);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.repositoryTools().value("stashes").toList().size(), 2);
        const auto stackedLog = read(".git/logs/refs/stash");
        QTRY_VERIFY(view.changesWritable());
        view.runRepositoryAction("stash-drop", "stash@{1}", id);
        QTRY_COMPARE(writes.size(), 7);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 8);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(read(".git/logs/refs/stash"), stackedLog);
        QTRY_VERIFY(view.changesWritable());

        QVERIFY(put("other.txt", "conflicting committed change\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Diverge"}));
        QByteArray diverged;
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &diverged));
        view.gitWriteCompleted(view.activeRepository(), All);
        QTRY_COMPARE(view.historyHead().value("id").toByteArray(), diverged);
        view.runRepositoryAction("stash-apply", "stash@{1}", id);
        QTRY_COMPARE(writes.size(), 9);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::PartialFailure);
        QTRY_VERIFY(view.conflictPaths().contains("other.txt"));
        QCOMPARE(read(".git/logs/refs/stash"), stackedLog);
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 10);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(read("other.txt"), QByteArray("conflicting committed change\n"));
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(put("another.txt", "stash push undo\n"));
        view.runRepositoryAction("stash-push", "third fixture", {}, true);
        QTRY_COMPARE(writes.size(), 11);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(!QFileInfo::exists(directory.filePath("another.txt")));
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 12);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(read("another.txt"), QByteArray("stash push undo\n"));
        QCOMPARE(read(".git/logs/refs/stash"), stackedLog);

    }

    void managesLinkedWorktreesAndProtectedSparseCheckout()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.filePath("main");
        const auto linked = directory.filePath("linked with spaces");
        QVERIFY(QDir().mkpath(QDir(root).filePath("include")));
        QVERIFY(QDir().mkpath(QDir(root).filePath("exclude")));
        const auto put = [&](const QString &path, const QByteArray &contents) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(put(QDir(root).filePath("include/one.txt"), "include\n"));
        QVERIFY(put(QDir(root).filePath("exclude/two.txt"), "exclude\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        QVERIFY(fixtureGit(root, {"branch", "side"}));
        const auto mainConfig = QDir(root).filePath(".git/config.worktree");
        const auto mainConfigBefore = QFileInfo::exists(mainConfig);

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(view.repositoryTools().value("worktreeCapability").toBool());
        view.runRepositoryAction("worktree-add", linked, "side");
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.repositoryTools().value("worktrees").toList().size(), 2);
        QTRY_VERIFY(sidebarContains(view, "linked with spaces"));
        QTRY_VERIFY(view.changesWritable());
        const auto mainTab = view.activeRepository();
        view.runRepositoryAction("worktree-lock", linked);
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.repositoryTools().value("worktrees").toList().last().toMap().value("locked").toBool());
        QTRY_VERIFY(view.changesWritable());
        view.runRepositoryAction("worktree-unlock", linked);
        QTRY_COMPARE(writes.size(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        view.openRepository(linked);
        QTRY_VERIFY(view.changesWritable());
        QTRY_VERIFY(view.repositoryTools().value("sparseCapability").toBool());
        QVERIFY(view.activeRepository() != mainTab);

        const auto file = QDir(linked).filePath("exclude/two.txt");
        QVERIFY(put(file, "dirty checkout\n"));
        view.runRepositoryAction("sparse-set", "include");
        QTRY_COMPARE(writes.size(), 4);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::HistoryPreflight);
        QVERIFY(fixtureGit(linked, {"restore", "--", "exclude/two.txt"}));
        QTRY_VERIFY(view.changesWritable());
        view.runRepositoryAction("sparse-set", "include");
        QTRY_COMPARE(writes.size(), 5);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(!QFileInfo::exists(file));
        QVERIFY(QFileInfo::exists(QDir(root).filePath("exclude/two.txt")));
        QTRY_VERIFY(view.repositoryTools().value("sparseActive").toBool());
        QTRY_VERIFY(view.changesWritable());
        view.runRepositoryAction("sparse-disable");
        QTRY_COMPARE(writes.size(), 6);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(QFileInfo::exists(file));
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 7);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(!QFileInfo::exists(file));
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 8);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(QFileInfo::exists(file));
        QTRY_VERIFY(!view.repositoryTools().value("sparseActive").toBool());
        QCOMPARE(QFileInfo::exists(mainConfig), mainConfigBefore);
    }

    void initializesAndProtectsDirtySubmodules()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto child = directory.filePath("sub source");
        const auto seed = directory.filePath("parent");
        const auto checkout = directory.filePath("clone");
        QVERIFY(QDir().mkpath(child));
        QVERIFY(QDir().mkpath(seed));
        QVERIFY(fixtureGit(child, {"init", "-b", "main"}));
        const auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile file(name);
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
        };
        QVERIFY(put(QDir(child).filePath("tracked.txt"), "base\n"));
        QVERIFY(fixtureGit(child, {"add", "."}));
        QVERIFY(fixtureGit(child, {"commit", "-m", "Submodule base"}));
        QVERIFY(fixtureGit(seed, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(seed, {"-c", "protocol.file.allow=always", "submodule", "add", "--", child, "deps/sub project"}));
        QVERIFY(fixtureGit(seed, {"commit", "-m", "Record module"}));
        QVERIFY(fixtureGit(directory.path(), {"clone", "--no-local", seed, checkout}));

        struct RestoreProtocol {
            QByteArray old = qgetenv("GIT_ALLOW_PROTOCOL");
            ~RestoreProtocol() { if (old.isNull()) qunsetenv("GIT_ALLOW_PROTOCOL"); else qputenv("GIT_ALLOW_PROTOCOL", old); }
        } restoreProtocol;
        qputenv("GIT_ALLOW_PROTOCOL", "file");
        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({checkout}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        QTRY_COMPARE(view.repositoryTools().value("submodules").toList().size(), 1);
        const auto row = view.repositoryTools().value("submodules").toList().first().toMap();
        QVERIFY(!row.value("initialized").toBool());
        QTRY_VERIFY(sidebarContains(view, "deps/sub project"));
        view.runRepositoryAction("submodule-update", row.value("path").toString(), row.value("recorded").toString());
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.repositoryTools().value("submodules").toList().first().toMap().value("initialized").toBool());
        QTRY_VERIFY(view.changesWritable());
        const auto work = QDir(checkout).filePath("deps/sub project");
        QVERIFY(put(QDir(work).filePath("tracked.txt"), "local change\n"));
        view.refreshRepositoryTools();
        QTRY_VERIFY(view.repositoryTools().value("submodules").toList().first().toMap().value("dirty").toBool());
        view.runRepositoryAction("submodule-update", row.value("path").toString(), row.value("recorded").toString());
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::HistoryPreflight);
        QFile file(QDir(work).filePath("tracked.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("local change\n"));
        view.openRepository(work);
        QTRY_COMPARE(view.repositoryPath(), work);
    }

    void managesLfsPatternsAndFetchesWithoutCheckout()
    {
        using namespace gitlane;
        QProcess probe;
        probe.start("git", {"lfs", "version"});
        if (!probe.waitForFinished(6000) || probe.exitCode() != 0)
            QSKIP("Git LFS is optional and is unavailable on this runner.");
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.filePath("source");
        const auto bare = directory.filePath("storage");
        const auto clone = directory.filePath("pointer checkout");
        QVERIFY(QDir().mkpath(root));
        QVERIFY(QDir().mkpath(bare));
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"commit", "--allow-empty", "-m", "Base"}));
        QVERIFY(fixtureGit(root, {"lfs", "install", "--local"}));
        QVERIFY(fixtureGit(bare, {"init", "--bare", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"remote", "add", "origin", bare}));
        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(view.repositoryTools().value("lfsCapability").toBool());
        view.runRepositoryAction("lfs-track", "*.bin");
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        const auto attributes = QDir(root).filePath(".gitattributes");
        QFile rules(attributes);
        QVERIFY(rules.open(QIODevice::ReadOnly));
        QVERIFY(rules.readAll().contains("*.bin filter=lfs"));
        rules.close();
        QTRY_VERIFY(view.changesWritable());
        view.runRepositoryAction("lfs-untrack", "*.bin");
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(rules.open(QIODevice::ReadOnly));
        QVERIFY(rules.readAll().contains("*.bin filter=lfs"));
        rules.close();

        QFile payload(QDir(root).filePath("asset.bin"));
        QVERIFY(payload.open(QIODevice::WriteOnly));
        const auto bytes = QByteArray("payload\0binary", 14);
        QCOMPARE(payload.write(bytes), qint64(bytes.size()));
        payload.close();
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "LFS object"}));
        QVERIFY(fixtureGit(root, {"push", "origin", "main"}));
        QVERIFY(fixtureGit(directory.path(), {"-c", "filter.lfs.smudge=git-lfs smudge --skip -- %f",
                                              "clone", "--no-local", bare, clone}));
        QFile pointer(QDir(clone).filePath("asset.bin"));
        QVERIFY(pointer.open(QIODevice::ReadOnly));
        const auto pointerBytes = pointer.readAll();
        pointer.close();
        QVERIFY(pointerBytes.startsWith("version https://git-lfs.github.com/spec/v1"));
        view.openRepository(clone);
        QTRY_COMPARE(view.repositoryPath(), clone);
        QTRY_VERIFY(view.changesWritable());
        view.runRepositoryAction("lfs-fetch", "origin");
        QTRY_COMPARE(writes.size(), 4);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(pointer.open(QIODevice::ReadOnly));
        QCOMPARE(pointer.readAll(), pointerBytes);
        const auto hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
        const auto relative = QString(".git/lfs/objects/%1/%2/%3")
            .arg(QString::fromLatin1(hash.left(2)), QString::fromLatin1(hash.mid(2, 2)), QString::fromLatin1(hash));
        QVERIFY(QFileInfo::exists(QDir(clone).filePath(relative)));
    }

    void rebasesAndRestoresRealHistory()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto put = [&](const QString &name, const QByteArray &contents) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
        };
        const auto read = [&](const QStringList &arguments) {
            QByteArray bytes;
            fixtureGit(root, arguments, &bytes);
            return bytes;
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"config", "user.name", "GitLane Test"}));
        QVERIFY(fixtureGit(root, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(fixtureGit(root, {"config", "commit.gpgsign", "false"}));
        QVERIFY(fixtureGit(root, {"config", "core.autocrlf", "false"}));
        QVERIFY(put("shared.txt", "base\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        const auto base = read({"rev-parse", "HEAD"});
        QVERIFY(fixtureGit(root, {"switch", "-c", "topic"}));
        QStringList originals;
        for (const auto &name : {"First", "Second", "Third", "Fix"}) {
            const auto path = QString::fromLatin1(name) + ".txt";
            QVERIFY(put(path, QByteArray(name) + '\n'));
            QVERIFY(fixtureGit(root, {"add", path}));
            QVERIFY(fixtureGit(root, {"commit", "-m", name}));
            originals << QString::fromLatin1(read({"rev-parse", "HEAD"}));
        }
        const auto original = read({"rev-parse", "HEAD"});
        QVERIFY(fixtureGit(root, {"switch", "main"}));
        QVERIFY(put("upstream.txt", "upstream\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Upstream"}));
        const auto onto = read({"rev-parse", "HEAD"});
        QVERIFY(fixtureGit(root, {"switch", "topic"}));

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.historyWritable());
        view.previewRebase("refs/heads/main");
        QTRY_COMPARE(view.rebasePreview().value("branch").toString(), QString("topic"));
        QCOMPARE(view.rebasePreview().value("head").toByteArray(), original);
        QCOMPARE(view.rebasePreview().value("base").toByteArray(), base);
        QCOMPARE(view.rebasePreview().value("onto").toByteArray(), onto);
        QCOMPARE(view.rebasePreview().value("prediction").toMap().value("state").toString(), QString("clean"));
        QCOMPARE(view.rebasePreview().value("commits").toList().size(), 4);
        QCOMPARE(read({"rev-parse", "HEAD"}), original);

        QVERIFY(fixtureGit(root, {"update-ref", "refs/heads/main", QString::fromLatin1(base)}));
        view.runRebase(false, {});
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::HistoryPreflight);
        QCOMPARE(read({"rev-parse", "HEAD"}), original);
        QVERIFY(fixtureGit(root, {"update-ref", "refs/heads/main", QString::fromLatin1(onto)}));
        QTRY_VERIFY(view.historyWritable());
        view.previewRebase("refs/heads/main");
        QTRY_COMPARE(view.rebasePreview().value("onto").toByteArray(), onto);
        view.runRebase(false, {});
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(read({"rev-parse", "HEAD~4"}), onto);
        QCOMPARE(read({"log", "--reverse", "--format=%s", "main..HEAD"}), QByteArray("First\nSecond\nThird\nFix"));
        QCOMPARE(read({"rev-parse", "main"}), onto);
        QTRY_VERIFY(view.historyWritable());
        const auto journal = writes.last().first().value<WriteResult>().recoveryId;
        view.refreshRecovery();
        QTRY_VERIFY(!view.recoveryBusy());
        QString reflog;
        bool foundJournal = false;
        for (const auto &row : view.recoveryRows()) {
            const auto entry = row.toMap();
            if (entry.value("phase").toString() == "reflog")
                reflog = entry.value("id").toString();
            if (entry.value("id").toString() == journal)
                foundJournal = true;
        }
        QVERIFY(!reflog.isEmpty());
        QVERIFY(foundJournal);
        view.reviewRecovery(reflog);
        QCOMPARE(view.recoveryReview().value("state").toString(), QString("read-only"));
        QVERIFY(!view.recoveryReview().value("after").toString().isEmpty());
        view.restoreReviewedRecovery(reflog);
        QCOMPARE(writes.size(), 2);
        view.reviewRecovery(journal);
        QTRY_COMPARE(view.recoveryReview().value("state").toString(), QString("ready"));
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(read({"rev-parse", "HEAD"}), original);
        QVERIFY(!QFileInfo::exists(directory.filePath("upstream.txt")));
        QTRY_VERIFY(view.historyWritable());

        view.previewRebase("refs/heads/main");
        QTRY_COMPARE(view.rebasePreview().value("head").toByteArray(), original);
        const auto reword = QString::fromUtf8("Second rewritten: ü ' ` $(touch injected.txt)\n\nBody line");
        const auto item = [](const QString &id, const QString &action, const QString &message = {}) {
            return QVariantMap{{"id", id}, {"action", action}, {"message", message}};
        };
        view.runRebase(true, {item(originals[1], "reword", reword), item(originals[0], "squash"),
                             item(originals[2], "pick"), item(originals[3], "fixup")});
        QTRY_COMPARE(writes.size(), 4);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(read({"rev-parse", "HEAD~2"}), onto);
        QCOMPARE(read({"log", "-1", "--format=%B", "HEAD"}), QByteArray("Third"));
        const auto message = read({"log", "-1", "--format=%B", "HEAD^"});
        QVERIFY(message.contains(reword.toUtf8()));
        QVERIFY(message.contains("First"));
        QVERIFY(!QFileInfo::exists(directory.filePath("injected.txt")));
        QCOMPARE(read({"rev-parse", "main"}), onto);
        QCOMPARE(read({"show", "HEAD:Fix.txt"}), QByteArray("Fix"));
        QTRY_VERIFY(view.historyWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 5);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(read({"rev-parse", "HEAD"}), original);
        QVERIFY(read({"status", "--porcelain"}).isEmpty());
    }

    void splitsOlderCommitAndPreservesTreeAndLocalChanges()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto put = [&](const QString &name, const QByteArray &contents) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
        };
        const auto git = [&](const QStringList &arguments) {
            QByteArray bytes;
            fixtureGit(root, arguments, &bytes);
            return bytes;
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(put("first.txt", "base first\n"));
        QVERIFY(put("second.txt", "base second\n"));
        QVERIFY(put("local.txt", "base local\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        const auto base = git({"rev-parse", "HEAD"});
        QVERIFY(put("first.txt", "changed first\n"));
        QVERIFY(put("second.txt", "changed second\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Combined"}));
        const auto combined = git({"rev-parse", "HEAD"});
        const auto combinedTree = git({"rev-parse", "HEAD^{tree}"});
        QVERIFY(put("later.txt", "later\n"));
        QVERIFY(fixtureGit(root, {"add", "later.txt"}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Later"}));
        const auto original = git({"rev-parse", "HEAD"});
        const auto finalTree = git({"rev-parse", "HEAD^{tree}"});
        QVERIFY(put("local.txt", "staged value\n"));
        QVERIFY(fixtureGit(root, {"add", "local.txt"}));
        QVERIFY(put("local.txt", "unstaged value\n"));
        QVERIFY(put("untracked.txt", "untracked value\n"));
        const auto status = git({"--no-optional-locks", "status", "--porcelain=v1"});
        const auto indexFile = directory.filePath(".git/index");
        const auto readFile = [](const QString &path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        const auto index = readFile(indexFile);

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.historyWritable());
        view.previewSplit(QString::fromLatin1(combined));
        QTRY_COMPARE(view.splitPreview().value("paths").toStringList(), (QStringList{"first.txt", "second.txt"}));
        QCOMPARE(view.splitPreview().value("descendants").toList().size(), 1);
        view.cancelSplit();
        QVERIFY(view.splitPreview().isEmpty());
        QCOMPARE(writes.count(), 0);
        QCOMPARE(git({"rev-parse", "HEAD"}), original);
        QCOMPARE(readFile(indexFile), index);
        QCOMPARE(git({"--no-optional-locks", "status", "--porcelain=v1"}), status);

        view.previewSplit(QString::fromLatin1(combined));
        QTRY_COMPARE(view.splitPreview().value("head").toByteArray(), original);
        view.runSplit({"untracked.txt"}, "Invalid first", "Invalid second");
        QTRY_COMPARE(writes.count(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::HistoryPreflight);
        QCOMPARE(git({"rev-parse", "HEAD"}), original);

        view.previewSplit(QString::fromLatin1(combined));
        QTRY_COMPARE(view.splitPreview().value("head").toByteArray(), original);
        view.runSplit({"second.txt"}, "Second change", "First change");
        QTRY_COMPARE(writes.count(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(git({"rev-parse", "HEAD^{tree}"}), finalTree);
        QCOMPARE(git({"rev-parse", "HEAD~1^{tree}"}), combinedTree);
        QCOMPARE(git({"rev-parse", "HEAD~3"}), base);
        QCOMPARE(git({"log", "-3", "--format=%s"}), QByteArray("Later\nFirst change\nSecond change"));
        QCOMPARE(git({"show", "HEAD~2:first.txt"}), QByteArray("base first"));
        QCOMPARE(git({"show", "HEAD~2:second.txt"}), QByteArray("changed second"));
        QCOMPARE(readFile(indexFile), index);
        QCOMPARE(readFile(directory.filePath("local.txt")), QByteArray("unstaged value\n"));
        QCOMPARE(readFile(directory.filePath("untracked.txt")), QByteArray("untracked value\n"));
        QCOMPARE(git({"--no-optional-locks", "status", "--porcelain=v1"}), status);
        QTRY_VERIFY(view.historyWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.count(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(git({"rev-parse", "HEAD"}), original);
        QCOMPARE(readFile(indexFile), index);
        QCOMPARE(git({"--no-optional-locks", "status", "--porcelain=v1"}), status);

        QTRY_VERIFY(view.historyWritable());
        view.previewSplit(QString::fromLatin1(base));
        QTRY_COMPARE(view.splitPreview().value("head").toByteArray(), original);
        QVERIFY(fixtureGit(root, {"update-ref", "refs/heads/main", QString::fromLatin1(combined)}));
        view.runSplit({"first.txt"}, "Root part one", "Root part two");
        QTRY_COMPARE(writes.size(), 4);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::StaleHead);
        QCOMPARE(git({"rev-parse", "HEAD"}), combined);
        QVERIFY(fixtureGit(root, {"update-ref", "refs/heads/main", QString::fromLatin1(original)}));

        QTRY_VERIFY(view.historyWritable());
        view.previewSplit(QString::fromLatin1(base));
        QTRY_COMPARE(view.splitPreview().value("head").toByteArray(), original);
        view.runSplit({"first.txt"}, "Root part one", "Root part two");
        QTRY_COMPARE(writes.size(), 5);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(git({"rev-parse", "HEAD^{tree}"}), finalTree);
        QCOMPARE(git({"log", "--reverse", "--format=%s"}), QByteArray("Root part one\nRoot part two\nCombined\nLater"));
        QCOMPARE(readFile(indexFile), index);
    }

    void suggestsAndRunsAutosquash()
    {
        using namespace gitlane;
        const auto suggestion = suggestAutosquash({{"aaaa", "Target", {}}, {"bbbb", "Other", {}},
            {"cccc", "fixup! Target", {}}, {"dddd", "squash! aaaa", {}}, {"eeee", "fixup! Missing", {}}});
        QCOMPARE(suggestion[1].id, QString("cccc"));
        QCOMPARE(suggestion[1].action, QString("fixup"));
        QCOMPARE(suggestion[2].id, QString("dddd"));
        QCOMPARE(suggestion[2].action, QString("squash"));
        QCOMPARE(suggestion[3].id, QString("bbbb"));
        QCOMPARE(suggestion[4].action, QString("pick"));
        const auto ambiguous = suggestAutosquash({{"aaaa", "Repeated", {}}, {"bbbb", "Repeated", {}},
                                                {"cccc", "fixup! Repeated", {}}});
        QCOMPARE(ambiguous.last().action, QString("pick"));

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto put = [&](const QString &name) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write("content\n") == 8;
        };
        const auto git = [&](const QStringList &arguments) {
            QByteArray bytes;
            fixtureGit(root, arguments, &bytes);
            return bytes;
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"config", "user.name", "GitLane Test"}));
        QVERIFY(fixtureGit(root, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(fixtureGit(root, {"config", "commit.gpgsign", "false"}));
        QVERIFY(fixtureGit(root, {"commit", "--allow-empty", "-m", "Base"}));
        QVERIFY(fixtureGit(root, {"switch", "-c", "topic"}));
        for (const auto &step : QVector<QPair<QString, QString>>{{"target.txt", "Target"}, {"other.txt", "Other"},
                {"fix.txt", "fixup! Target"}, {"squash.txt", "squash! Target"}}) {
            QVERIFY(put(step.first));
            QVERIFY(fixtureGit(root, {"add", step.first}));
            QVERIFY(fixtureGit(root, {"commit", "-m", step.second}));
        }
        const auto original = git({"rev-parse", "HEAD"});
        const auto tree = git({"rev-parse", "HEAD^{tree}"});
        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.historyWritable());
        view.previewRebase("refs/heads/main");
        QTRY_COMPARE(view.rebasePreview().value("head").toByteArray(), original);
        const auto items = view.rebasePreview().value("autosquash").toList();
        QCOMPARE(items.size(), 4);
        QCOMPARE(items[1].toMap().value("action").toString(), QString("fixup"));
        QCOMPARE(items[2].toMap().value("action").toString(), QString("squash"));
        view.runRebase(true, items);
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(git({"rev-parse", "HEAD^{tree}"}), tree);
        QCOMPARE(git({"log", "--reverse", "--format=%s", "main..HEAD"}), QByteArray("Target\nOther"));
        QTRY_VERIFY(view.historyWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(git({"rev-parse", "HEAD"}), original);

        QTemporaryDir upstream;
        QVERIFY(upstream.isValid());
        QVERIFY(fixtureGit(root, {"worktree", "add", upstream.path(), "main"}));
        QFile conflicting(upstream.filePath("target.txt"));
        QVERIFY(conflicting.open(QIODevice::WriteOnly));
        QCOMPARE(conflicting.write("upstream content\n"), 17);
        conflicting.close();
        QVERIFY(fixtureGit(upstream.path(), {"add", "target.txt"}));
        QVERIFY(fixtureGit(upstream.path(), {"commit", "-m", "Upstream target"}));
        const auto initialStatus = git({"--no-optional-locks", "status", "--porcelain=v1"});
        const auto beforeAbort = git({"show-ref", "--heads"});
        QTRY_VERIFY(view.historyWritable());
        view.previewRebase("refs/heads/main");
        QTRY_COMPARE(view.rebasePreview().value("prediction").toMap().value("state").toString(), QString("conflict"));
        view.runRebase(true, view.rebasePreview().value("autosquash").toList());
        QTRY_COMPARE(writes.size(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::PartialFailure);
        QTRY_COMPARE(view.conflictOperation(), QString("rebase"));
        QTRY_VERIFY(view.changesWritable());
        view.finishConflictOperation(true);
        QTRY_COMPARE(writes.size(), 4);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.conflictOperation().isEmpty());
        QCOMPARE(git({"show-ref", "--heads"}), beforeAbort);
        QCOMPARE(git({"rev-parse", "HEAD^{tree}"}), tree);
        QCOMPARE(git({"--no-optional-locks", "status", "--porcelain=v1"}), initialStatus);

    }

    void rebaseSimulationPreservesLinkedWorktree()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.filePath("main");
        const auto linked = directory.filePath("linked");
        QVERIFY(QDir().mkpath(root));
        const auto write = [](const QString &path, const QByteArray &contents) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
        };
        const auto fileData = [](const QString &path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(write(root + "/shared.txt", "ancestor\n"));
        QVERIFY(write(root + "/staged.txt", "original\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        QVERIFY(fixtureGit(root, {"worktree", "add", "-b", "topic", linked}));
        QVERIFY(write(linked + "/independent.txt", "first replay\n"));
        QVERIFY(fixtureGit(linked, {"add", "independent.txt"}));
        QVERIFY(fixtureGit(linked, {"commit", "-m", "First replay"}));
        QVERIFY(write(linked + "/shared.txt", "topic work\n"));
        QVERIFY(fixtureGit(linked, {"commit", "-am", "Topic conflict"}));
        QVERIFY(write(root + "/shared.txt", "upstream work\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Upstream conflict"}));
        QVERIFY(write(linked + "/staged.txt", "preserve staged bytes\n"));
        QVERIFY(fixtureGit(linked, {"add", "staged.txt"}));
        QVERIFY(write(linked + "/staged.txt", "preserve unstaged bytes\n"));
        QVERIFY(write(linked + "/untracked.txt", "preserve untracked bytes\n"));

        const auto gitDir = root + "/.git/worktrees/linked";
        const auto common = root + "/.git";
        const auto target = WriteTarget::fromPaths(linked, gitDir, common);
        const auto index = fileData(gitDir + "/index");
        const auto headLog = fileData(gitDir + "/logs/HEAD");
        QVERIFY(!index.isEmpty());
        QVERIFY(!headLog.isEmpty());
        QByteArray refsBefore, objectsBefore;
        QVERIFY(fixtureGit(linked, {"show-ref"}, &refsBefore));
        QVERIFY(fixtureGit(linked, {"cat-file", "--batch-all-objects", "--batch-check"}, &objectsBefore));
        const auto sandboxes = QDir::temp().entryList({"gitlane-rebase-*"}, QDir::Dirs);
        const auto preview = readRebasePreview(target, "refs/heads/main");
        QVERIFY2(preview.error.isEmpty(), qPrintable(preview.error));
        QCOMPARE(preview.prediction.state, QString("conflict"));
        QCOMPARE(preview.prediction.commit, preview.head);
        QCOMPARE(preview.prediction.paths, QStringList{"shared.txt"});
        QCOMPARE(QDir::temp().entryList({"gitlane-rebase-*"}, QDir::Dirs), sandboxes);
        QByteArray refsAfter, objectsAfter;
        QVERIFY(fixtureGit(linked, {"show-ref"}, &refsAfter));
        QVERIFY(fixtureGit(linked, {"cat-file", "--batch-all-objects", "--batch-check"}, &objectsAfter));
        QCOMPARE(refsAfter, refsBefore);
        QCOMPARE(objectsAfter, objectsBefore);
        QCOMPARE(fileData(gitDir + "/index"), index);
        QCOMPARE(fileData(gitDir + "/logs/HEAD"), headLog);
        QCOMPARE(fileData(linked + "/staged.txt"), QByteArray("preserve unstaged bytes\n"));
        QCOMPARE(fileData(linked + "/untracked.txt"), QByteArray("preserve untracked bytes\n"));
        QCOMPARE(fileData(linked + "/shared.txt"), QByteArray("topic work\n"));
        QVERIFY(!QFileInfo::exists(gitDir + "/rebase-merge"));
    }

    void continuesAndAbortsConflictedRebase()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto put = [&](const QString &name, const QByteArray &contents) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
        };
        const auto revision = [&](const QString &ref = "HEAD") {
            QByteArray bytes;
            fixtureGit(root, {"rev-parse", ref}, &bytes);
            return bytes;
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"config", "user.name", "GitLane Test"}));
        QVERIFY(fixtureGit(root, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(fixtureGit(root, {"config", "commit.gpgsign", "false"}));
        QVERIFY(put("shared.txt", "base\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        QVERIFY(fixtureGit(root, {"switch", "-c", "topic"}));
        QVERIFY(put("shared.txt", "topic\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Topic conflict"}));
        const auto conflict = QString::fromLatin1(revision());
        QVERIFY(put("later.txt", "later\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Later"}));
        const auto original = revision();
        QVERIFY(fixtureGit(root, {"switch", "main"}));
        QVERIFY(put("shared.txt", "upstream\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Upstream conflict"}));
        const auto onto = revision();
        QVERIFY(fixtureGit(root, {"switch", "topic"}));

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.historyWritable());
        view.previewRebase("refs/heads/main");
        QTRY_COMPARE(view.rebasePreview().value("head").toByteArray(), original);
        const auto prediction = view.rebasePreview().value("prediction").toMap();
        QCOMPARE(prediction.value("state").toString(), QString("conflict"));
        QCOMPARE(prediction.value("commit").toString(), conflict);
        QCOMPARE(prediction.value("paths").toStringList(), QStringList{"shared.txt"});
        view.previewRebaseOrder({QString::fromLatin1(original), conflict});
        QTRY_COMPARE(view.rebasePrediction().value("state").toString(), QString("conflict"));
        QCOMPARE(view.rebasePrediction().value("commit").toString(), conflict);
        view.runRebase(true, {QVariantMap{{"id", conflict}, {"action", "reword"}, {"message", "Edited after conflict"}},
                              QVariantMap{{"id", QString::fromLatin1(original)}, {"action", "pick"}}});
        QTRY_COMPARE(writes.size(), 1);
        auto result = writes.last().first().value<WriteResult>();
        QCOMPARE(result.state, WriteState::PartialFailure);
        const auto gitDir = directory.filePath(".git");
        const auto target = WriteTarget::fromPaths(root, gitDir, gitDir);
        QCOMPARE(GitRecovery(target).inspect(result.recoveryId).phase, QString("completed"));
        QTRY_COMPARE(view.conflictOperation(), QString("rebase"));
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(revision("topic"), original);
        QCOMPARE(revision(), onto);
        QVERIFY(view.conflictPaths().contains("shared.txt"));

        view.finishConflictOperation(true);
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.conflictOperation().isEmpty());
        QCOMPARE(revision(), original);
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.conflictOperation(), QString("rebase"));
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(revision(), onto);
        QVERIFY(view.conflictPaths().contains("shared.txt"));

        view.openConflict("shared.txt");
        QTRY_VERIFY(!view.conflictPending());
        view.resolveConflict(-1, {}, "resolved\n", true, "shared.txt");
        QTRY_COMPARE(writes.size(), 4);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(view.conflictPaths().isEmpty());
        view.finishConflictOperation(false);
        QTRY_COMPARE(writes.size(), 5);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.conflictOperation().isEmpty());
        QCOMPARE(revision("HEAD~2"), onto);
        QCOMPARE(revision("main"), onto);
        QByteArray final;
        QVERIFY(fixtureGit(root, {"show", "HEAD:shared.txt"}, &final));
        QCOMPARE(final, QByteArray("resolved"));
        QVERIFY(fixtureGit(root, {"log", "-1", "--format=%B", "HEAD^"}, &final));
        QCOMPARE(final, QByteArray("Edited after conflict"));

        for (int i = 0; i < 3; ++i) {
            QTRY_VERIFY(view.changesWritable());
            QVERIFY(view.historyCanUndo());
            view.undoHistory();
            QTRY_COMPARE(writes.size(), 6 + i);
            QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        }
        QTRY_VERIFY(view.conflictOperation().isEmpty());
        QCOMPARE(revision(), original);
        QVERIFY(fixtureGit(root, {"status", "--porcelain"}, &final));
        QVERIFY(final.isEmpty());

        QVERIFY(fixtureGit(root, {"switch", "-c", "solo", conflict}));
        view.gitWriteCompleted(view.activeRepository(), All);
        QTRY_COMPARE(view.historyHead().value("branch").toString(), QString("solo"));
        QTRY_VERIFY(view.historyWritable());
        view.previewRebase("refs/heads/main");
        QTRY_COMPARE(view.rebasePreview().value("branch").toString(), QString("solo"));
        view.runRebase(false, {});
        QTRY_COMPARE(writes.size(), 9);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::PartialFailure);
        QTRY_COMPARE(view.conflictOperation(), QString("rebase"));
        QTRY_VERIFY(view.changesWritable());
        const QFileInfo todo(directory.filePath(".git/rebase-merge/git-rebase-todo"));
        QVERIFY(todo.isFile());
        QCOMPARE(todo.size(), qint64(0));
        view.openConflict("shared.txt");
        QTRY_VERIFY(!view.conflictPending());
        view.resolveConflict(-1, {}, "last conflict resolved\n", true, "shared.txt");
        QTRY_COMPARE(writes.size(), 10);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        view.finishConflictOperation(false);
        QTRY_COMPARE(writes.size(), 11);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.conflictOperation().isEmpty());
        QCOMPARE(revision("HEAD^"), onto);
    }

    void resolvesRealGitConflicts()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"config", "user.name", "GitLane Test"}));
        QVERIFY(fixtureGit(root, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(fixtureGit(root, {"config", "commit.gpgsign", "false"}));
        QVERIFY(fixtureGit(root, {"config", "core.autocrlf", "false"}));
        QByteArray common;
        for (int i = 0; i < 32; ++i)
            common += "stable line " + QByteArray::number(i) + '\n';
        const auto crlf = [](QByteArray bytes) { return bytes.replace("\n", "\r\n"); };
        const auto binBase = QByteArray("base\0", 5);
        const auto binOurs = QByteArray("ours\0", 5);
        const auto binTheirs = QByteArray("theirs\0", 7);
        QVERIFY(put("text.txt", crlf("base first\n" + common + "base last\n")));
        QVERIFY(put("manual.txt", "base\n"));
        QVERIFY(put("original.txt", common));
        QVERIFY(put("binary.dat", binBase));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        QVERIFY(fixtureGit(root, {"switch", "-c", "topic"}));
        QVERIFY(put("text.txt", crlf("theirs first\n" + common + "theirs last\n")));
        QVERIFY(put("manual.txt", "theirs\n"));
        QVERIFY(put("binary.dat", binTheirs));
        QVERIFY(fixtureGit(root, {"mv", "original.txt", "renamed-theirs.txt"}));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Topic"}));
        QVERIFY(fixtureGit(root, {"switch", "main"}));
        QVERIFY(put("text.txt", crlf("ours first\n" + common + "ours last\n")));
        QVERIFY(put("manual.txt", "ours\n"));
        QVERIFY(put("binary.dat", binOurs));
        QVERIFY(fixtureGit(root, {"mv", "original.txt", "renamed-ours.txt"}));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Main"}));
        QByteArray before;
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &before));
        const auto git = QStandardPaths::findExecutable("git");
        QProcess merge;
        merge.setWorkingDirectory(root);
        merge.start(git, {"-c", "merge.renames=true", "merge", "--no-edit", "topic"});
        QVERIFY(merge.waitForFinished(15000));
        QCOMPARE(merge.exitCode(), 1);
        QByteArray unresolved;
        QVERIFY(fixtureGit(root, {"ls-files", "-u"}, &unresolved));
        QVERIFY(unresolved.contains("text.txt"));
        QVERIFY(unresolved.contains("renamed-ours.txt"));
        QVERIFY(unresolved.contains("renamed-theirs.txt"));
        const auto originalConflicts = unresolved;

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, git);
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(view.conflictOperation(), QString("merge"));
        view.finishConflictOperation(false);
        QCOMPARE(writes.count(), 0);

        view.openConflict("text.txt");
        QTRY_VERIFY(!view.conflictPending());
        QCOMPARE(view.conflictDetails().value("hunks").toList().size(), 2);
        QCOMPARE(view.conflictDraft({3, 2}).toUtf8(), crlf("ours first\ntheirs first\n" + common + "theirs last\n"));
        QVERIFY(put("text.txt", "external edit\n"));
        view.resolveConflict(-1, {3, 2}, {}, false, "text.txt");
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::StalePatch);

        view.openConflict("text.txt");
        QTRY_VERIFY(!view.conflictPending());
        view.resolveConflict(-1, {3, 2}, {}, false, "text.txt");
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        QByteArray staged;
        QVERIFY(fixtureGit(root, {"show", ":text.txt"}, &staged));
        QCOMPARE(staged + "\r\n", crlf("ours first\ntheirs first\n" + common + "theirs last\n"));

        view.openConflict("manual.txt");
        QTRY_VERIFY(!view.conflictPending());
        view.resolveConflict(-1, {}, "manual result\n", true, "manual.txt");
        QTRY_COMPARE(writes.size(), 3);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(fixtureGit(root, {"show", ":manual.txt"}, &staged));
        QCOMPARE(staged, QByteArray("manual result"));

        view.openConflict("binary.dat");
        QTRY_VERIFY(!view.conflictPending());
        QVERIFY(!view.conflictDetails().value("text").toBool());
        view.resolveConflict(2, {}, {}, false, {});
        QTRY_COMPARE(writes.size(), 4);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(fixtureGit(root, {"show", ":binary.dat"}, &staged));
        QCOMPARE(staged, binTheirs);

        view.openConflict("renamed-ours.txt");
        QTRY_VERIFY(!view.conflictPending());
        QVERIFY(view.conflictDetails().value("rename").toBool());
        QCOMPARE(view.conflictDetails().value("paths").toStringList().size(), 3);
        view.resolveConflict(1, {}, {}, false, {});
        QTRY_COMPARE(writes.size(), 5);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(view.conflictPaths().isEmpty());
        QVERIFY(fixtureGit(root, {"ls-files", "-u"}, &unresolved));
        QVERIFY(unresolved.isEmpty());
        QVERIFY(fixtureGit(root, {"show", ":renamed-ours.txt"}, &staged));
        QCOMPARE(staged + '\n', common);
        QVERIFY(!QFileInfo::exists(directory.filePath("renamed-theirs.txt")));

        view.finishConflictOperation(false);
        QTRY_COMPARE(writes.size(), 6);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.conflictOperation().isEmpty());
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD^2"}, &staged));
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 7);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.conflictOperation(), QString("merge"));
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &staged));
        QCOMPARE(staged, before);
        QVERIFY(fixtureGit(root, {"show", ":manual.txt"}, &staged));
        QCOMPARE(staged, QByteArray("manual result"));
        QTRY_VERIFY(view.changesWritable());
        view.finishConflictOperation(false);
        QTRY_COMPARE(writes.size(), 8);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.conflictOperation().isEmpty());


        QVERIFY(fixtureGit(root, {"reset", "--hard", QString::fromLatin1(before)}));
        merge.start(git, {"-c", "merge.renames=true", "merge", "--no-edit", "topic"});
        QVERIFY(merge.waitForFinished(15000));
        QCOMPARE(merge.exitCode(), 1);
        QVERIFY2(QFileInfo::exists(directory.filePath(".git/MERGE_HEAD")),
                 qPrintable(QString::fromUtf8(merge.readAllStandardError() + merge.readAllStandardOutput())));
        QTRY_COMPARE(view.conflictOperation(), QString("merge"));
        QTRY_VERIFY(view.changesWritable());
        view.finishConflictOperation(true);
        QTRY_COMPARE(writes.size(), 9);
        const auto aborted = writes.last().first().value<WriteResult>();
        QCOMPARE(aborted.state, WriteState::Succeeded);
        QTRY_VERIFY(view.conflictOperation().isEmpty());
        QVERIFY(fixtureGit(root, {"status", "--porcelain"}, &staged));
        QVERIFY(staged.isEmpty());
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &staged));
        QCOMPARE(staged, before);
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 10);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.conflictOperation(), QString("merge"));
        QVERIFY(fixtureGit(root, {"ls-files", "-u"}, &staged));
        QCOMPARE(staged, originalConflicts);
        QVERIFY(staged.contains("renamed-ours.txt"));
    }

    void finishesSingleCommitConflicts_data()
    {
        QTest::addColumn<QString>("operation");
        QTest::addColumn<bool>("abort");
        QTest::newRow("cherry-pick-continue") << QString("cherry-pick") << false;
        QTest::newRow("cherry-pick-abort") << QString("cherry-pick") << true;
        QTest::newRow("revert-continue") << QString("revert") << false;
        QTest::newRow("revert-abort") << QString("revert") << true;
    }

    void finishesSingleCommitConflicts()
    {
        using namespace gitlane;
        QFETCH(QString, operation);
        QFETCH(bool, abort);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto put = [&](const QByteArray &bytes) {
            QFile file(directory.filePath("text.txt"));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"config", "user.name", "GitLane Test"}));
        QVERIFY(fixtureGit(root, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(fixtureGit(root, {"config", "commit.gpgsign", "false"}));
        QVERIFY(put("base\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        QVERIFY(fixtureGit(root, {"switch", "-c", "topic"}));
        QVERIFY(put("theirs\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Topic"}));
        QVERIFY(fixtureGit(root, {"switch", "main"}));
        QVERIFY(put("ours\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Main"}));
        QByteArray before;
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &before));

        const auto git = QStandardPaths::findExecutable("git");
        QProcess native;
        native.setWorkingDirectory(root);
        native.start(git, {operation, "--no-edit", "topic"});
        QVERIFY(native.waitForFinished(15000));
        QCOMPARE(native.exitCode(), 1);
        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, git);
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(view.conflictOperation(), operation);
        if (!abort) {
            view.openConflict("text.txt");
            QTRY_VERIFY(!view.conflictPending());
            QVERIFY(view.conflictDetails().value("text").toBool());
            view.resolveConflict(-1, {}, "resolved\n", true, "text.txt");
            QTRY_COMPARE(writes.size(), 1);
            QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
            QTRY_VERIFY(view.changesWritable());
        }
        view.finishConflictOperation(abort);
        QTRY_COMPARE(writes.size(), abort ? 1 : 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.conflictOperation().isEmpty());
        QByteArray result;
        QVERIFY(fixtureGit(root, {abort ? "rev-parse" : "show", abort ? "HEAD" : "HEAD:text.txt"}, &result));
        QCOMPARE(result, abort ? before : QByteArray("resolved"));
        QVERIFY(fixtureGit(root, {"status", "--porcelain"}, &result));
        QVERIFY(result.isEmpty());

        const auto count = writes.count();
        QTRY_VERIFY(view.changesWritable());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), count + 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.conflictOperation(), operation);
        QVERIFY(fixtureGit(root, {"rev-parse", "HEAD"}, &result));
        QCOMPARE(result, before);
        QVERIFY(fixtureGit(root, {"ls-files", "-u"}, &result));
        QCOMPARE(result.isEmpty(), !abort);
    }

    void protectedHistoryOperations()
    {
        using namespace gitlane;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto root = directory.path();
        const auto put = [&](const QString &name, const QByteArray &contents) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(contents) == contents.size();
        };
        const auto get = [&](const QString &name) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        const auto revision = [&](const QString &ref = "HEAD") {
            QByteArray id;
            fixtureGit(root, {"rev-parse", ref}, &id);
            return QString::fromLatin1(id);
        };
        QVERIFY(fixtureGit(root, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(root, {"config", "user.name", "GitLane Test"}));
        QVERIFY(fixtureGit(root, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(fixtureGit(root, {"config", "commit.gpgsign", "false"}));
        QVERIFY(fixtureGit(root, {"config", "core.autocrlf", "false"}));
        QVERIFY(put("shared.txt", "base\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Base"}));
        const auto base = revision();
        QVERIFY(fixtureGit(root, {"switch", "-c", "topic"}));
        QVERIFY(QDir().mkpath(directory.filePath("new")));
        QVERIFY(put("new/added.txt", "added\n"));
        QVERIFY(fixtureGit(root, {"add", "."}));
        QVERIFY(fixtureGit(root, {"commit", "-m", "Add nested file"}));
        const auto addition = revision();
        QVERIFY(put("shared.txt", "topic\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Topic change"}));
        const auto topic = revision();
        QVERIFY(fixtureGit(root, {"switch", "main"}));

        const auto git = QStandardPaths::findExecutable("git");
        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({root}, git);
        QTRY_VERIFY(view.historyWritable());
        auto *graph = static_cast<GraphListModel *>(view.graphModel());
        QTRY_VERIFY(graph->indexForCommit(base) >= 0);
        view.selectGraphRow(graph->indexForCommit(base));
        view.markRangeBase();
        QCOMPARE(view.rangeBase(), base);
        view.runHistory("merge", topic, "topic", base, "main", view.activeRepository());
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(revision(), topic);
        QCOMPARE(get("new/added.txt"), QByteArray("added\n"));
        QTRY_VERIFY(view.historyWritable());
        QTRY_VERIFY(graph->indexForCommit(topic) >= 0);
        view.selectGraphRow(graph->indexForCommit(topic));
        QCOMPARE(view.selectedCommit(), topic);
        view.compareRange(true);
        QTRY_COMPARE(view.commitDetails().value("comparisonBase").toString(), base);
        QCOMPARE(view.commitDetails().value("fileCount").toInt(), 2);
        QVERIFY(view.historyCanUndo());
        view.undoHistory();
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(revision(), base);
        QVERIFY(!QFileInfo::exists(directory.filePath("new/added.txt")));

        const auto changes = core::readCommitDetails(root.toStdString(), topic.toStdString(), base.toStdString());
        QVERIFY(changes && changes->filesAvailable);
        QCOMPARE(changes->fileCount, size_t(2));
        const auto combined = core::readFileDiff(root.toStdString(), topic.toStdString(), "shared.txt", "shared.txt",
                                                 core::Whitespace::Exact, base.toStdString());
        QVERIFY(!combined.hunks.empty());

        const auto gitDir = directory.filePath(".git");
        const auto target = WriteTarget::fromPaths(root, gitDir, gitDir);
        GitWriteQueue queue;
        QSignalSpy finished(&queue, &GitWriteQueue::finished);
        const auto enqueue = [&](HistoryAction action, const QString &commit, const QString &sourceRef = {}) {
            WritePlan plan;
            plan.summary = "History test";
            const auto current = revision();
            plan.expectedHead = ExpectedWriteHead{current, "main"};
            plan.history = HistoryRequest{action, commit, sourceRef};
            queue.submit(target, git, plan);
        };
        const auto last = [&] { return finished.last().first().value<WriteResult>(); };

        enqueue(HistoryAction::CherryPick, addition);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(last().state, WriteState::Succeeded);
        QCOMPARE(get("new/added.txt"), QByteArray("added\n"));
        enqueue(HistoryAction::Revert, addition);
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(last().state, WriteState::Succeeded);
        QVERIFY(!QFileInfo::exists(directory.filePath("new/added.txt")));
        queue.undo(target, last().recoveryId);
        QTRY_COMPARE(finished.size(), 3);
        QCOMPARE(last().state, WriteState::Succeeded);
        QCOMPARE(get("new/added.txt"), QByteArray("added\n"));

        QVERIFY(fixtureGit(root, {"reset", "--hard", base}));
        QVERIFY(put("shared.txt", "main\n"));
        QVERIFY(fixtureGit(root, {"commit", "-am", "Main change"}));
        const auto main = revision();
        QVERIFY(put("shared.txt", "staged\n"));
        QVERIFY(fixtureGit(root, {"add", "shared.txt"}));
        QVERIFY(put("shared.txt", "working\n"));
        const auto indexBefore = get(".git/index");
        enqueue(HistoryAction::Merge, topic, "refs/heads/topic");
        QTRY_COMPARE(finished.size(), 4);
        QCOMPARE(last().state, WriteState::HistoryPreflight);
        QCOMPARE(revision(), main);
        QCOMPARE(get(".git/index"), indexBefore);
        QCOMPARE(get("shared.txt"), QByteArray("working\n"));

        int count = 4;
        for (const auto mode : {HistoryAction::ResetSoft, HistoryAction::ResetMixed, HistoryAction::ResetHard}) {
            enqueue(mode, topic);
            ++count;
            QTRY_COMPARE(finished.size(), count);
            QCOMPARE(last().state, WriteState::Succeeded);
            QCOMPARE(revision(), topic);
            if (mode == HistoryAction::ResetSoft)
                QCOMPARE(get(".git/index"), indexBefore);
            if (mode == HistoryAction::ResetHard)
                QCOMPARE(get("shared.txt"), QByteArray("topic\n"));
            else
                QCOMPARE(get("shared.txt"), QByteArray("working\n"));
            queue.undo(target, last().recoveryId);
            ++count;
            QTRY_COMPARE(finished.size(), count);
            QCOMPARE(last().state, WriteState::Succeeded);
            QCOMPARE(revision(), main);
            QCOMPARE(get(".git/index"), indexBefore);
            QCOMPARE(get("shared.txt"), QByteArray("working\n"));
        }
        QVERIFY(fixtureGit(root, {"reset", "--hard", main}));
        enqueue(HistoryAction::Merge, addition, "refs/heads/topic");
        ++count;
        QTRY_COMPARE(finished.size(), count);
        QCOMPARE(last().state, WriteState::HistoryPreflight);
        QCOMPARE(revision(), main);

        enqueue(HistoryAction::Merge, addition);
        ++count;
        QTRY_COMPARE(finished.size(), count);
        QCOMPARE(last().state, WriteState::Succeeded);
        QCOMPARE(revision("HEAD^1"), main);
        QCOMPARE(revision("HEAD^2"), addition);
        QCOMPARE(get("new/added.txt"), QByteArray("added\n"));
        queue.undo(target, last().recoveryId);
        ++count;
        QTRY_COMPARE(finished.size(), count);
        QCOMPARE(last().state, WriteState::Succeeded);
        QCOMPARE(revision(), main);

        for (const auto action : {HistoryAction::Merge, HistoryAction::CherryPick, HistoryAction::Revert}) {
            enqueue(action, topic);
            ++count;
            QTRY_COMPARE(finished.size(), count);
            QCOMPARE(last().state, WriteState::PartialFailure);
            QVERIFY(get("shared.txt").contains("<<<<<<<"));
            QByteArray conflicts;
            QVERIFY(fixtureGit(root, {"ls-files", "-u"}, &conflicts));
            QVERIFY(!conflicts.isEmpty());
            const auto journal = last().recoveryId;
            QVERIFY(!journal.isEmpty());
            QCOMPARE(GitRecovery(target).inspect(journal).phase, QString("completed"));
            queue.undo(target, journal);
            ++count;
            QTRY_COMPARE(finished.size(), count);
            QCOMPARE(last().state, WriteState::Succeeded);
            QCOMPARE(revision(), main);
            QCOMPARE(get("shared.txt"), QByteArray("main\n"));
            QVERIFY(!QFileInfo::exists(directory.filePath("new/added.txt")));
            for (const auto *name : {"MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "AUTO_MERGE"})
                QVERIFY(!QFileInfo::exists(directory.filePath(QString(".git/") + name)));
            QVERIFY(fixtureGit(root, {"status", "--porcelain"}, &conflicts));
            QVERIFY(conflicts.isEmpty());
        }
    }

    void writeQueueSerializesCanonicalTargets()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto primary = root.filePath("primary");
        const auto linked = root.filePath("linked");
        const auto unrelated = root.filePath("unrelated");
        QVERIFY(QDir().mkpath(primary));
        QVERIFY(QDir().mkpath(unrelated));
        QVERIFY(fixtureGit(primary, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(primary, {"commit", "--allow-empty", "-m", "Queue fixture"}));
        QVERIFY(fixtureGit(primary, {"worktree", "add", "-b", "linked", linked}));
        QVERIFY(fixtureGit(unrelated, {"init", "-b", "main"}));

        const auto target = [](const QString &directory) {
            const auto snapshot = core::readRepository(directory.toUtf8().toStdString());
            return snapshot ? WriteTarget::fromPaths(directory, QString::fromStdString(snapshot->gitDirectory),
                                                       QString::fromStdString(snapshot->commonDirectory)) : WriteTarget{};
        };
        const auto first = target(primary);
        const auto alias = target(primary + "/../primary");
        const auto second = target(linked);
        const auto other = target(unrelated);
        QVERIFY(!first.commonDirectory.isEmpty());
        QCOMPARE(first.commonDirectory, alias.commonDirectory);
        QCOMPARE(first.commonDirectory, second.commonDirectory);
        QVERIFY(first.gitDirectory != second.gitDirectory);
        QVERIFY(first.commonDirectory != other.commonDirectory);
        QCOMPARE(first.affectedScopes(second, Refs | Index | Worktree), unsigned(Head | Refs));
        QCOMPARE(first.affectedScopes(other, All), 0u);

        GitWriteQueue queue;
        QSignalSpy finished(&queue, &GitWriteQueue::finished);
        QSignalSpy states(&queue, &GitWriteQueue::stateChanged);
        QSignalSpy progress(&queue, &GitWriteQueue::progressChanged);
        QVector<unsigned> changes;
        connect(&queue, &GitWriteQueue::repositoryChanged, &queue,
                [&](const WriteTarget &, unsigned scopes) { changes.push_back(scopes); });
        const auto executable = QCoreApplication::applicationFilePath();
        auto step = [&](const QString &name, const QString &mode, unsigned scopes) {
            return WriteStep{{"--fixture-write", root.path(), name, mode}, scopes};
        };
        const auto safePlan = [](QVector<WriteStep> steps) { return WritePlan{std::move(steps), false}; };
        const auto started = [&](const QString &name) { return QFile::exists(root.filePath(name + ".began")); };
        const auto release = [&](const QString &name) {
            QFile file(root.filePath(name + ".release"));
            return file.open(QIODevice::WriteOnly);
        };
        const auto sawState = [&](quint64 id, WriteState expected) {
            for (const auto &row : states)
                if (row.at(0).toULongLong() == id && row.at(1).value<WriteState>() == expected)
                    return true;
            return false;
        };
        const auto result = [&](quint64 id) {
            for (const auto &row : finished) {
                const auto item = row[0].value<WriteResult>();
                if (item.id == id)
                    return item;
            }
            return WriteResult{};
        };

        const auto running = queue.submit(first, executable, safePlan({step("first", "hold", Index), step("discarded", "ok", Worktree)}));
        const auto cancelled = queue.submit(alias, executable, safePlan({step("queued-cancel", "ok", Index)}));
        const auto sameRepo = queue.submit(alias, executable, safePlan({step("same", "ok", Index)}));
        const auto sharedRefs = queue.submit(second, executable, safePlan({step("linked", "ok", Refs), step("failure", "fail", Worktree)}));
        const auto independent = queue.submit(other, executable, safePlan({step("other", "ok", Index)}));
        QTRY_VERIFY(started("first"));
        QTRY_VERIFY(result(independent).id);
        QCOMPARE(result(independent).state, WriteState::Succeeded);
        QVERIFY(!started("same"));
        QVERIFY(!started("linked"));

        queue.cancel(cancelled);
        queue.cancel(running);
        QTRY_VERIFY(sawState(running, WriteState::Cancelling));
        QTRY_VERIFY(result(cancelled).id);
        QCOMPARE(result(cancelled).state, WriteState::Cancelled);
        QCOMPARE(result(cancelled).affectedScopes, 0u);
        QVERIFY(!started("queued-cancel"));
        QVERIFY(!started("same"));
        QVERIFY(release("first"));

        QTRY_VERIFY(result(sharedRefs).id);
        QCOMPARE(result(running).state, WriteState::Cancelled);
        QCOMPARE(result(running).completedSteps, 1);
        QCOMPARE(result(running).affectedScopes, unsigned(Index));
        QVERIFY(!started("discarded"));
        QCOMPARE(result(sameRepo).state, WriteState::Succeeded);
        QCOMPARE(result(sharedRefs).state, WriteState::PartialFailure);
        QCOMPARE(result(sharedRefs).exitCode, 7);
        QCOMPARE(result(sharedRefs).completedSteps, 1);
        QCOMPARE(result(sharedRefs).affectedScopes, unsigned(Refs | Worktree));
        QVERIFY(std::any_of(progress.begin(), progress.end(), [=](const auto &row) {
            return row[0].toULongLong() == running && row[1].toInt() == 21;
        }));
        QCOMPARE(changes.size(), 4);
        QStringList starts;
        for (const auto &row : states)
            if (row.at(1).value<WriteState>() == WriteState::Running && row.at(0).toULongLong() != independent)
                starts << QString::number(row.at(0).toULongLong());
        const QStringList expected{QString::number(running), QString::number(sameRepo), QString::number(sharedRefs)};
        QCOMPARE(starts, expected);

        const auto missing = queue.submit(first, executable + ".missing", safePlan({step("missing", "ok", Index)}));
        QTRY_VERIFY(result(missing).id);
        QCOMPARE(result(missing).state, WriteState::Failed);
        QCOMPARE(result(missing).affectedScopes, 0u);
        QCOMPARE(changes.size(), 4);
    }

    void queuedGitWriteRefreshesBothWorktrees()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto primary = root.filePath("primary");
        const auto linked = root.filePath("linked");
        QVERIFY(QDir().mkpath(primary));
        QVERIFY(fixtureGit(primary, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(primary, {"commit", "--allow-empty", "-m", "Root"}));
        QVERIFY(fixtureGit(primary, {"worktree", "add", "-b", "linked", linked}));

        AppViewModel view;
        QSignalSpy finished(&view, &AppViewModel::writeFinished);
        QSignalSpy metrics(&view, &AppViewModel::refreshMeasured);
        view.initialize({primary, linked}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.startupDone());
        QTRY_COMPARE(metrics.count(), 2);
        metrics.clear();
        const auto linkedId = view.activeRepository();
        const auto primaryId = view.repositoryTabs().first().toMap().value("id").toInt();
        const WriteOperation operation{"Create integration ref",
                                       {{{{"update-ref", "refs/heads/through-queue", "HEAD"}, Refs}}, false}};
        QCOMPARE(view.previewWrite(operation).scopes, unsigned(Refs));
        QVERIFY(!view.previewWrite(operation).undoAvailable);
        QVERIFY(!sidebarContains(view, "through-queue"));

        auto protectedOperation = operation;
        protectedOperation.forward.requiresRecovery = true;
        const auto blocked = view.runWrite(primaryId, protectedOperation);
        const auto undo = view.undoWrite(primaryId, {});
        QTRY_COMPARE(finished.count(), 2);
        QCOMPARE(finished[0][0].value<WriteResult>().id, blocked);
        QCOMPARE(finished[0][0].value<WriteResult>().state, WriteState::RecoveryRequired);
        QCOMPARE(finished[1][0].value<WriteResult>().id, undo);
        QCOMPARE(finished[1][0].value<WriteResult>().state, WriteState::RecoveryRequired);
        QVERIFY(!sidebarContains(view, "through-queue"));
        QVERIFY(metrics.isEmpty());

        const auto id = view.runWrite(primaryId, operation);
        QTRY_COMPARE(finished.count(), 3);
        QCOMPARE(finished[2][0].value<WriteResult>().id, id);
        QCOMPARE(finished[2][0].value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(sidebarContains(view, "through-queue"));
        view.activateRepository(primaryId);
        QTRY_VERIFY(sidebarContains(view, "through-queue"));
        const auto sawRefRefresh = [&](int repo) {
            return std::any_of(metrics.begin(), metrics.end(), [=](const auto &row) {
                return row[0].toInt() == repo && row[1].toUInt() == unsigned(Head | Refs);
            });
        };
        QVERIFY(sawRefRefresh(primaryId));
        QVERIFY(sawRefRefresh(linkedId));

        QFile file(QDir(primary).filePath("queued.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("staged through the queue\n"), qint64(25));
        file.close();
        QTRY_COMPARE(view.unstagedFiles().size(), 1);
        metrics.clear();
        const WriteOperation stage{"Stage fixture", {{{{"add", "--", "queued.txt"}, Index}}, false}};
        view.runWrite(primaryId, stage);
        QTRY_COMPARE(finished.count(), 4);
        QCOMPARE(finished[3][0].value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.stagedFiles().size(), 1);
        QVERIFY(view.unstagedFiles().isEmpty());
        QVERIFY(std::none_of(metrics.begin(), metrics.end(), [=](const auto &row) {
            return row[0].toInt() == linkedId && (row[1].toUInt() & Index);
        }));
        view.activateRepository(linkedId);
        QVERIFY(view.stagedFiles().isEmpty());
    }

    void protectedWriteRestoresIndexFilesAndRefs()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile file(root.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        auto get = [&](const QString &name) {
            QFile file(root.filePath(name));
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        QVERIFY(put("tracked.txt", "parent tracked"));
        QVERIFY(put("untracked.txt", "parent version"));
        QVERIFY(fixtureGit(dir, {"add", "."}));
        QVERIFY(fixtureGit(dir, {"commit", "-m", "Parent"}));
        QVERIFY(fixtureGit(dir, {"rm", "untracked.txt"}));
        QVERIFY(put("tracked.txt", "current tracked"));
        QVERIFY(fixtureGit(dir, {"add", "."}));
        QVERIFY(fixtureGit(dir, {"commit", "-m", "Current"}));
        QVERIFY(put("tracked.txt", "staged"));
        QVERIFY(fixtureGit(dir, {"add", "tracked.txt"}));
        QVERIFY(put("tracked.txt", "unstaged"));
        QVERIFY(put("untracked.txt", "precious untracked bytes"));
        QByteArray head;
        QVERIFY(fixtureGit(dir, {"rev-parse", "HEAD"}, &head));
        const auto originalIndex = get(".git/index");
        const auto snapshot = core::readRepository(dir.toStdString());
        QVERIFY(snapshot);
        const auto target = WriteTarget::fromPaths(dir, QString::fromStdString(snapshot->gitDirectory),
                                                       QString::fromStdString(snapshot->commonDirectory));
        GitWriteQueue queue;
        QSignalSpy finished(&queue, &GitWriteQueue::finished);
        const auto git = QStandardPaths::findExecutable("git");
        WritePlan reset{{{{"reset", "--hard", "HEAD~1"}, Head | Refs | Index | Worktree}}, true,
                             {{"tracked.txt", "untracked.txt"}, {"refs/heads/main"}}, "Reset fixture"};
        const auto preview = WriteOperation{"Reset fixture", reset}.preview();
        QCOMPARE(preview.paths.size(), 2);

        auto unsafe = reset;
        unsafe.recovery.paths << "../outside.txt";
        queue.submit(target, git, unsafe);
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished[0][0].value<WriteResult>().state, WriteState::RecoveryRequired);
        QCOMPARE(get(".git/index"), originalIndex);
        QCOMPARE(get("untracked.txt"), QByteArray("precious untracked bytes"));

        QFile lockedIndex(root.filePath(".git/index.lock"));
        QVERIFY(lockedIndex.open(QIODevice::WriteOnly | QIODevice::NewOnly));
        queue.submit(target, git, reset);
        QTRY_COMPARE(finished.count(), 2);
        QCOMPARE(finished[1][0].value<WriteResult>().state, WriteState::RecoveryRequired);
        QCOMPARE(get(".git/index"), originalIndex);
        lockedIndex.close();
        QVERIFY(lockedIndex.remove());

        queue.submit(target, git, reset);
        QTRY_COMPARE(finished.count(), 3);
        const auto result = finished[2][0].value<WriteResult>();
        QCOMPARE(result.state, WriteState::Succeeded);
        QVERIFY(!result.recoveryId.isEmpty());
        QVERIFY(GitRecovery(target).entries().contains(result.recoveryId));
        QCOMPARE(GitRecovery(target).inspect(result.recoveryId).phase, QString("completed"));
        QByteArray backup;
        QVERIFY(fixtureGit(dir, {"rev-parse", "refs/gitlane/backup/" + result.recoveryId + "/0"}, &backup));
        QCOMPARE(backup, head);
        QByteArray stagedBackup;
        QVERIFY(fixtureGit(dir, {"show", "refs/gitlane/backup/" + result.recoveryId + "/2:tracked.txt"}, &stagedBackup));
        QCOMPARE(stagedBackup, QByteArray("staged"));
        QCOMPARE(get("untracked.txt"), QByteArray("parent version"));
        const auto resetIndex = get(".git/index");

        QVERIFY(put("tracked.txt", "external edit"));
        queue.undo(target, result.recoveryId);
        QTRY_COMPARE(finished.count(), 4);
        QCOMPARE(finished[3][0].value<WriteResult>().state, WriteState::RecoveryConflict);
        QCOMPARE(get("tracked.txt"), QByteArray("external edit"));
        QCOMPARE(get(".git/index"), resetIndex);
        QVERIFY(put("tracked.txt", "parent tracked"));
        QByteArray resetHead;
        QVERIFY(fixtureGit(dir, {"rev-parse", "HEAD"}, &resetHead));
        QVERIFY(fixtureGit(dir, {"update-ref", "refs/heads/main", QString::fromLatin1(head)}));
        queue.undo(target, result.recoveryId);
        QTRY_COMPARE(finished.count(), 5);
        QCOMPARE(finished[4][0].value<WriteResult>().state, WriteState::RecoveryConflict);
        QCOMPARE(get(".git/index"), resetIndex);
        QVERIFY(fixtureGit(dir, {"update-ref", "refs/heads/main", QString::fromLatin1(resetHead)}));
        queue.undo(target, result.recoveryId);
        QTRY_COMPARE(finished.count(), 6);
        QCOMPARE(finished[5][0].value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(get("tracked.txt"), QByteArray("unstaged"));
        QCOMPARE(get("untracked.txt"), QByteArray("precious untracked bytes"));
        QCOMPARE(get(".git/index"), originalIndex);
        QByteArray restoredHead;
        QVERIFY(fixtureGit(dir, {"rev-parse", "HEAD"}, &restoredHead));
        QCOMPARE(restoredHead, head);
        QCOMPARE(GitRecovery(target).inspect(result.recoveryId).phase, QString("undone"));
    }

    void interruptedRecoveryRequiresFreshConfirmation()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        QFile file(root.filePath("local.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("before"), qint64(6));
        file.close();
        const auto snapshot = core::readRepository(dir.toStdString());
        QVERIFY(snapshot);
        const auto target = WriteTarget::fromPaths(dir, QString::fromStdString(snapshot->gitDirectory),
                                                       QString::fromStdString(snapshot->commonDirectory));
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {"--fixture-recovery-crash", dir});
        QVERIFY(child.waitForFinished(10000));
        QCOMPARE(child.exitCode(), 37);
        GitRecovery recovery(target);
        QCOMPARE(recovery.entries().size(), 1);
        const auto id = recovery.entries().first();
        const auto preview = recovery.inspect(id);
        QCOMPARE(preview.phase, QString("prepared"));
        QVERIFY(!preview.observedState.isEmpty());

        GitWriteQueue queue;
        QSignalSpy finished(&queue, &GitWriteQueue::finished);
        queue.undo(target, id);
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished[0][0].value<WriteResult>().state, WriteState::RecoveryConflict);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("external"), qint64(8));
        file.close();
        queue.undo(target, id, preview.observedState);
        QTRY_COMPARE(finished.count(), 2);
        QCOMPARE(finished[1][0].value<WriteResult>().state, WriteState::RecoveryConflict);
        queue.undo(target, id, recovery.inspect(id).observedState);
        QTRY_COMPARE(finished.count(), 3);
        QCOMPARE(finished[2][0].value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("before"));
    }

    void reviewsInterruptedRecoveryAcrossRestarts()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        const auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile file(root.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
        };
        QVERIFY(put("local.txt", "before"));
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {"--fixture-recovery-crash", dir});
        QVERIFY(child.waitForFinished(10000));
        QCOMPARE(child.exitCode(), 37);

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({dir}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        view.refreshRecovery();
        QTRY_COMPARE(view.recoveryRows().size(), 1);
        const auto id = view.recoveryRows().first().toMap().value("id").toString();
        QCOMPARE(view.recoveryRows().first().toMap().value("phase").toString(), QString("prepared"));
        view.restoreReviewedRecovery(id);
        QCOMPARE(writes.count(), 0);

        view.reviewRecovery(id);
        QTRY_COMPARE(view.recoveryReview().value("state").toString(), QString("ready"));
        QVERIFY(view.recoveryReview().value("differences").toStringList().contains("local.txt"));
        QVERIFY(put("local.txt", "after review"));
        view.restoreReviewedRecovery(id);
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::RecoveryConflict);
        QFile file(root.filePath("local.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("after review"));
        file.close();
        QTRY_VERIFY(!view.recoveryBusy());
        view.reviewRecovery(id);
        QTRY_COMPARE(view.recoveryReview().value("state").toString(), QString("ready"));
        view.restoreReviewedRecovery(id);
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QTRY_COMPARE(view.recoveryRows().first().toMap().value("phase").toString(), QString("undone"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("before"));
    }

    void resumesPartialRestoreAndDetectsExternalChanges()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        const auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile file(root.filePath(name));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
        };
        QVERIFY(put("one", "before one"));
        QVERIFY(put("two", "before two"));
        QVERIFY(fixtureGit(dir, {"add", "."}));
        QVERIFY(fixtureGit(dir, {"commit", "-m", "Base"}));
        const auto git = root.filePath(".git");
        const auto target = WriteTarget::fromPaths(dir, git, git);
        GitRecovery recovery(target);
        QVERIFY(!recovery.lockPath().isEmpty());
        const auto id = recovery.prepare("Two files", Worktree, {{"one", "two"}, {}});
        QVERIFY(!id.isEmpty());
        QVERIFY(put("one", "after one"));
        QVERIFY(put("two", "after two"));
        QVERIFY(recovery.seal(id));
        QCOMPARE(recovery.inspect(id).state, QString("ready"));
        QVERIFY(put("one", "external"));
        const auto changed = recovery.inspect(id);
        QCOMPARE(changed.state, QString("changed"));
        QCOMPARE(changed.differences, QStringList{"one"});
        QVERIFY(changed.observedState.isEmpty());

        const auto journal = ".git/gitlane/recovery/" + id + ".json";
        QFile file(root.filePath(journal));
        QVERIFY(file.open(QIODevice::ReadOnly));
        auto record = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        record.insert("phase", "restoring");
        QVERIFY(put(journal, QJsonDocument(record).toJson()));
        QCOMPARE(recovery.inspect(id).state, QString("changed"));
        QVERIFY(put("one", "before one"));
        QVERIFY(put(".git/HEAD.lock", "foreign lock"));
        QCOMPARE(recovery.inspect(id).state, QString("unavailable"));
        QVERIFY(put(".git/HEAD.lock", "GitLane recovery " + id.toLatin1() + '\n'));
        const auto resumed = recovery.inspect(id);
        QCOMPARE(resumed.state, QString("ready"));
        GitWriteQueue queue;
        QSignalSpy finished(&queue, &GitWriteQueue::finished);
        queue.undo(target, id, resumed.observedState);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QCOMPARE(recovery.inspect(id).phase, QString("undone"));
        QVERIFY(!QFileInfo::exists(root.filePath(".git/HEAD.lock")));
        QByteArray status;
        QVERIFY(fixtureGit(dir, {"status", "--porcelain"}, &status));
        QVERIFY(status.isEmpty());
    }

    void prunesOnlyExpiredRecoveryOwnedByTheWorktree()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(dir, {"commit", "--allow-empty", "-m", "Base"}));
        const auto linked = root.filePath("linked");
        QVERIFY(fixtureGit(dir, {"worktree", "add", "-b", "linked", linked}));
        const auto git = root.filePath(".git");
        const auto target = WriteTarget::fromPaths(dir, git, git);
        const auto linkedTarget = WriteTarget::fromPaths(linked, root.filePath(".git/worktrees/linked"), git);
        GitRecovery recovery(target);
        GitRecovery other(linkedTarget);
        QVERIFY(!recovery.lockPath().isEmpty());
        const auto now = QDateTime::currentDateTimeUtc();
        QString expired, pinned, resumedPrune;
        const auto revise = [&](const QString &id, int days, const QString &phase = {}) {
            QFile record(root.filePath(".git/gitlane/recovery/" + id + ".json"));
            if (!record.open(QIODevice::ReadOnly))
                return false;
            auto data = QJsonDocument::fromJson(record.readAll()).object();
            record.close();
            data["utc"] = now.addDays(-days).toString(Qt::ISODateWithMs);
            if (!phase.isEmpty())
                data["phase"] = phase;
            const auto payload = QJsonDocument(data).toJson();
            return record.open(QIODevice::WriteOnly | QIODevice::Truncate) && record.write(payload) == payload.size();
        };
        for (int i = 0; i < 21; ++i) {
            const auto id = recovery.prepare("Completed fixture", Head, {});
            QVERIFY(!id.isEmpty());
            QVERIFY(recovery.seal(id));
            QVERIFY(revise(id, 50 - i));
            if (i == 0) expired = id;
            if (i == 1) pinned = id;
        }
        const auto interrupted = recovery.prepare("Interrupted fixture", Head, {});
        const auto otherId = other.prepare("Linked fixture", Head, {});
        resumedPrune = recovery.prepare("Resumed cleanup", Head, {});
        QVERIFY(!interrupted.isEmpty() && !otherId.isEmpty() && !resumedPrune.isEmpty());
        QVERIFY(revise(interrupted, 100));
        QVERIFY(other.seal(otherId));
        QVERIFY(revise(otherId, 120));
        QVERIFY(revise(resumedPrune, 0, "pruning"));
        QVERIFY(fixtureGit(dir, {"update-ref", "-d", "refs/gitlane/backup/" + resumedPrune + "/0"}));

        QCOMPARE(recovery.prune(now), 2);
        QCOMPARE(recovery.prune(now), 0);
        QVERIFY(!recovery.entries().contains(expired));
        QVERIFY(!recovery.entries().contains(resumedPrune));
        QVERIFY(recovery.entries().contains(pinned));
        QVERIFY(recovery.entries().contains(interrupted));
        QCOMPARE(other.entries(), QStringList{otherId});
        QByteArray refs;
        QVERIFY(fixtureGit(dir, {"for-each-ref", "--format=%(refname)", "refs/gitlane/backup"}, &refs));
        QVERIFY(!refs.contains(expired.toLatin1()));
        QVERIFY(!refs.contains(resumedPrune.toLatin1()));
        QVERIFY(refs.contains(pinned.toLatin1()));
        QVERIFY(refs.contains(interrupted.toLatin1()));
        QVERIFY(refs.contains(otherId.toLatin1()));
    }

    void undoesPullLocallyAndKeepsFetchedRefs()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto seed = root.filePath("seed");
        const auto checkout = root.filePath("checkout");
        QVERIFY(QDir().mkpath(seed));
        QVERIFY(fixtureGit(seed, {"init", "-b", "main"}));
        const auto put = [&](const QByteArray &bytes) {
            QFile file(QDir(seed).filePath("tracked.txt"));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
        };
        QVERIFY(put("old bytes\n"));
        QVERIFY(fixtureGit(seed, {"add", "."}));
        QVERIFY(fixtureGit(seed, {"commit", "-m", "Old"}));
        QVERIFY(fixtureGit(root.path(), {"clone", "--no-local", seed, checkout}));
        QByteArray oldTip, oldTree, newTip, actual;
        QVERIFY(fixtureGit(checkout, {"rev-parse", "HEAD"}, &oldTip));
        QVERIFY(fixtureGit(checkout, {"rev-parse", "HEAD^{tree}"}, &oldTree));
        QVERIFY(put("new bytes\n"));
        QVERIFY(fixtureGit(seed, {"commit", "-am", "New"}));
        QVERIFY(fixtureGit(seed, {"rev-parse", "HEAD"}, &newTip));
        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({checkout}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        view.runRemote("pull", "origin", "main");
        QTRY_COMPARE(writes.size(), 1);
        const auto pull = writes.last().first().value<WriteResult>();
        QCOMPARE(pull.state, WriteState::Succeeded);
        QVERIFY(!pull.recoveryId.isEmpty());
        QVERIFY(fixtureGit(checkout, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, newTip);
        view.reviewRecovery(pull.recoveryId);
        QTRY_COMPARE(view.recoveryReview().value("state").toString(), QString("ready"));
        QTRY_VERIFY(!view.changesBusy());
        view.restoreReviewedRecovery(pull.recoveryId);
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(fixtureGit(checkout, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, oldTip);
        QVERIFY(fixtureGit(checkout, {"write-tree"}, &actual));
        QCOMPARE(actual, oldTree);
        QVERIFY(fixtureGit(checkout, {"rev-parse", "refs/remotes/origin/main"}, &actual));
        QCOMPARE(actual, newTip);
        QVERIFY(fixtureGit(seed, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, newTip);
        QFile file(QDir(checkout).filePath("tracked.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("old bytes\n"));
    }

    void stagesAndCommitsOnUnbornBranch()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(dir, {"config", "user.name", "GitLane Fixture"}));
        QVERIFY(fixtureGit(dir, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(fixtureGit(dir, {"config", "commit.gpgsign", "false"}));
        QVERIFY(QDir(dir).mkpath(".git/fixture-hooks"));
        QVERIFY(fixtureGit(dir, {"config", "core.hooksPath", ".git/fixture-hooks"}));
        QFile file(root.filePath("first.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("retained"), qint64(8));
        file.close();

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({dir}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        QVERIFY(!view.amendAvailable());
        QCOMPARE(view.unstagedFiles().size(), 1);
        view.stagePath("first.txt");
        QTRY_COMPARE(writes.count(), 1);
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(view.stagedFiles().size(), 1);
        view.unstagePath("first.txt");
        QTRY_COMPARE(writes.count(), 2);
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(view.stagedFiles().size(), 0);
        QCOMPARE(view.unstagedFiles().size(), 1);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("retained"));
        file.close();

        view.stagePath("first.txt");
        QTRY_COMPARE(writes.count(), 3);
        QTRY_VERIFY(view.changesWritable());
        view.setCommitDraft("First commit\n\nBody through stdin");
        view.submitCommit();
        QTRY_COMPARE(writes.count(), 4);
        QCOMPARE(writes.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.amendAvailable());
        QByteArray message;
        QVERIFY(fixtureGit(dir, {"log", "-1", "--format=%B"}, &message));
        QCOMPARE(message, QByteArray("First commit\n\nBody through stdin"));
        const auto initial = writes.last().first().value<WriteResult>();
        QByteArray original, tree, actual;
        QVERIFY(fixtureGit(dir, {"rev-parse", "HEAD"}, &original));
        QVERIFY(fixtureGit(dir, {"rev-parse", "HEAD^{tree}"}, &tree));

        view.setAmending(true);
        view.setCommitDraft("Amended fixture");
        view.submitCommit();
        QTRY_COMPARE(writes.count(), 5);
        const auto amend = writes.last().first().value<WriteResult>();
        QCOMPARE(amend.state, WriteState::Succeeded);
        QVERIFY(fixtureGit(dir, {"rev-parse", "HEAD"}, &actual));
        QVERIFY(actual != original);
        QTRY_VERIFY(view.changesWritable());
        view.undoWrite(view.activeRepository(), amend.recoveryId);
        QTRY_COMPARE(writes.count(), 6);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(fixtureGit(dir, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, original);
        QVERIFY(fixtureGit(dir, {"write-tree"}, &actual));
        QCOMPARE(actual, tree);
        view.undoWrite(view.activeRepository(), initial.recoveryId);
        QTRY_COMPARE(writes.count(), 7);
        QCOMPARE(writes.last().first().value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(!QFileInfo::exists(root.filePath(".git/refs/heads/main")));
        QVERIFY(fixtureGit(dir, {"write-tree"}, &actual));
        QCOMPARE(actual, tree);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("retained"));

    }

    void stagesResolvedFileWithRecoverableConflictIndex()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        auto put = [&](const QByteArray &bytes) {
            QFile file(root.filePath("conflicted.txt"));
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        QVERIFY(put("base\n"));
        QVERIFY(fixtureGit(dir, {"add", "."}));
        QVERIFY(fixtureGit(dir, {"commit", "-m", "Base"}));
        QVERIFY(fixtureGit(dir, {"checkout", "-b", "other"}));
        QVERIFY(put("other\n"));
        QVERIFY(fixtureGit(dir, {"commit", "-am", "Other"}));
        QVERIFY(fixtureGit(dir, {"checkout", "main"}));
        QVERIFY(put("main\n"));
        QVERIFY(fixtureGit(dir, {"commit", "-am", "Main"}));
        QVERIFY(!fixtureGit(dir, {"merge", "other"}));
        QByteArray stages;
        QVERIFY(fixtureGit(dir, {"ls-files", "-u"}, &stages));
        QCOMPARE(stages.split('\n').size(), 3);
        QVERIFY(put("resolved\n"));

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({dir}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        view.stagePath("conflicted.txt");
        QTRY_COMPARE(writes.count(), 1);
        const auto staged = writes.last().at(0).value<WriteResult>();
        QCOMPARE(staged.state, WriteState::Succeeded);
        QVERIFY(!staged.recoveryId.isEmpty());
        QByteArray resolved;
        QVERIFY(fixtureGit(dir, {"show", ":conflicted.txt"}, &resolved));
        QCOMPARE(resolved, QByteArray("resolved"));

        view.undoWrite(view.activeRepository(), staged.recoveryId);
        QTRY_COMPARE(writes.count(), 2);
        QCOMPARE(writes.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QByteArray recovered;
        QVERIFY(fixtureGit(dir, {"ls-files", "-u"}, &recovered));
        QCOMPARE(recovered, stages);
        QFile file(root.filePath("conflicted.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("resolved\n"));
    }

    void appliesSelectedPatchesAndRestoresEachDiscardLevel()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        const QString path = "patch [literal].txt";
        auto put = [&](const QByteArray &bytes) {
            QFile file(root.filePath(path));
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        auto get = [&] {
            QFile file(root.filePath(path));
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(dir, {"config", "core.autocrlf", "false"}));
        QByteArray base;
        for (int i = 1; i < 30; ++i)
            base += "Line " + QByteArray::number(i) + "\r\n";
        base += "Last line";
        auto firstOnly = base;
        firstOnly.replace("Line 3\r\n", "First replacement\r\n");
        auto lastOnly = base;
        lastOnly.replace("Last line", "Changed final line");
        auto both = firstOnly;
        both.replace("Last line", "Changed final line");
        QVERIFY(put(base));
        QVERIFY(fixtureGit(dir, {"add", "."}));
        QVERIFY(fixtureGit(dir, {"commit", "-m", "Patch baseline"}));
        QVERIFY(put(both));

        const auto snapshot = core::readRepository(dir.toStdString());
        QVERIFY(snapshot);
        const auto target = WriteTarget::fromPaths(dir, QString::fromStdString(snapshot->gitDirectory),
                                                       QString::fromStdString(snapshot->commonDirectory));
        const auto git = QStandardPaths::findExecutable("git");
        GitWriteQueue queue;
        QSignalSpy finished(&queue, &GitWriteQueue::finished);
        auto select = [](const PatchHunk &hunk) {
            QVariantList ids;
            for (const auto &line : hunk.lines)
                if (line.id >= 0)
                    ids << line.id;
            return ids;
        };

        const auto stage = readPatch(target, git, {path, PatchAction::Stage});
        QCOMPARE(stage.state, PatchPreview::State::Text);
        QCOMPARE(stage.hunks.size(), 2);
        QVERIFY(stage.raw.contains("\\ No newline at end of file"));
        QVERIFY(patchPlan(stage, PatchLevel::Lines, -1, {99999}).steps.isEmpty());
        const auto finalRows = select(stage.hunks.last());
        QVERIFY(patchPlan(stage, PatchLevel::Lines, -1, {finalRows.last()}).steps.isEmpty());
        queue.submit(target, git, patchPlan(stage, PatchLevel::Lines, -1, select(stage.hunks.last())));
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QByteArray index;
        QVERIFY(fixtureGit(dir, {"show", ":" + path}, &index));
        QCOMPARE(index, lastOnly);
        QCOMPARE(get(), both);

        const auto unstage = readPatch(target, git, {path, PatchAction::Unstage});
        QCOMPARE(unstage.state, PatchPreview::State::Text);
        queue.submit(target, git, patchPlan(unstage, PatchLevel::Hunk, 0, {}));
        QTRY_COMPARE(finished.count(), 2);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(fixtureGit(dir, {"show", ":" + path}, &index));
        QCOMPARE(index, base);

        const auto single = readPatch(target, git, {path, PatchAction::Stage});
        const auto plus = std::find_if(single.hunks.first().lines.begin(), single.hunks.first().lines.end(),
                                      [](const PatchLine &line) { return line.text.startsWith("+First replacement"); });
        QVERIFY(plus != single.hunks.first().lines.end());
        queue.submit(target, git, patchPlan(single, PatchLevel::Lines, -1, {plus->id}));
        QTRY_COMPARE(finished.count(), 3);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(fixtureGit(dir, {"show", ":" + path}, &index));
        auto onlyAddition = base;
        onlyAddition.replace("Line 3\r\n", "Line 3\r\nFirst replacement\r\n");
        QCOMPARE(index, onlyAddition);
        QCOMPARE(get(), both);
        queue.submit(target, git, patchPlan(readPatch(target, git, {path, PatchAction::Unstage}),
                                           PatchLevel::File, -1, {}));
        QTRY_COMPARE(finished.count(), 4);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);

        for (const auto level : {PatchLevel::Lines, PatchLevel::Hunk, PatchLevel::File}) {
            const auto discard = readPatch(target, git, {path, PatchAction::Discard});
            QCOMPARE(discard.state, PatchPreview::State::Text);
            queue.submit(target, git, patchPlan(discard, level, 0,
                level == PatchLevel::Lines ? select(discard.hunks.last()) : QVariantList{}));
            const auto expectedCount = finished.count() + 1;
            QTRY_COMPARE(finished.count(), expectedCount);
            const auto result = finished.last().at(0).value<WriteResult>();
            QCOMPARE(result.state, WriteState::Succeeded);
            const auto expectedFile = level == PatchLevel::Lines ? firstOnly : level == PatchLevel::Hunk ? lastOnly : base;
            QCOMPARE(get(), expectedFile);
            QVERIFY(!result.recoveryId.isEmpty());
            queue.undo(target, result.recoveryId);
            QTRY_COMPARE(finished.count(), expectedCount + 1);
            QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
            QCOMPARE(get(), both);
        }

        for (const auto action : {PatchAction::Stage, PatchAction::Unstage}) {
            if (action == PatchAction::Unstage)
                QVERIFY(fixtureGit(dir, {"--literal-pathspecs", "add", "--", path}));
            for (const auto level : {PatchLevel::File, PatchLevel::Hunk, PatchLevel::Lines}) {
                const auto before = action == PatchAction::Stage ? base : both;
                const auto patch = readPatch(target, git, {path, action});
                QCOMPARE(patch.state, PatchPreview::State::Text);
                const auto expectedCount = finished.count() + 1;
                queue.submit(target, git, patchPlan(patch, level, 0,
                    level == PatchLevel::Lines ? select(patch.hunks.first()) : QVariantList{}));
                QTRY_COMPARE(finished.count(), expectedCount);
                const auto result = finished.last().first().value<WriteResult>();
                QCOMPARE(result.state, WriteState::Succeeded);
                QVERIFY(fixtureGit(dir, {"show", ":" + path}, &index));
                QVERIFY(index != before);
                queue.undo(target, result.recoveryId);
                QTRY_COMPARE(finished.count(), expectedCount + 1);
                QCOMPARE(finished.last().first().value<WriteResult>().state, WriteState::Succeeded);
                QVERIFY(fixtureGit(dir, {"show", ":" + path}, &index));
                QCOMPARE(index, before);
                QCOMPARE(get(), both);
            }
        }
        QVERIFY(fixtureGit(dir, {"--literal-pathspecs", "restore", "--staged", "--", path}));

        const auto stale = readPatch(target, git, {path, PatchAction::Discard});
        QVERIFY(put("External edit"));
        const auto previous = finished.count();
        queue.submit(target, git, patchPlan(stale, PatchLevel::File, -1, {}));
        QTRY_COMPARE(finished.count(), previous + 1);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::StalePatch);
        QCOMPARE(get(), QByteArray("External edit"));

        QVERIFY(put(both));
        auto invalid = patchPlan(readPatch(target, git, {path, PatchAction::Discard}), PatchLevel::File, -1, {});
        QVERIFY(!invalid.steps.isEmpty());
        invalid.steps.first().input.replace("-Changed final line", "-Invalid final line");
        queue.submit(target, git, invalid);
        QTRY_COMPARE(finished.count(), previous + 2);
        QCOMPARE(finished.last().at(0).value<WriteResult>().exitCode, 1);
        QCOMPARE(get(), both);
        QVERIFY(fixtureGit(dir, {"show", ":" + path}, &index));
        QCOMPARE(index, base);

        const auto staleIndex = readPatch(target, git, {path, PatchAction::Stage});
        QVERIFY(put("External staging\n"));
        QVERIFY(fixtureGit(dir, {"--literal-pathspecs", "add", "--", path}));
        QVERIFY(put(both));
        queue.submit(target, git, patchPlan(staleIndex, PatchLevel::File, -1, {}));
        QTRY_COMPARE(finished.count(), previous + 3);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::StalePatch);
        QVERIFY(fixtureGit(dir, {"show", ":" + path}, &index));
        QCOMPARE(index, QByteArray("External staging"));
        QCOMPARE(get(), both);
    }

    void patchPreviewsGuardRenamesAndUnsupportedFiles()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(dir, {"config", "core.autocrlf", "false"}));
        auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile file(root.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        QVERIFY(put("old.txt", "rename me\n"));
        QVERIFY(put("binary.bin", QByteArray("binary\0before", 13)));
        QVERIFY(put("large.txt", "base\n"));
        QVERIFY(fixtureGit(dir, {"add", "."}));
        QVERIFY(fixtureGit(dir, {"commit", "-m", "Patch fixture"}));
        QVERIFY(QFile::rename(root.filePath("old.txt"), root.filePath("new.txt")));
        QVERIFY(put("binary.bin", QByteArray("binary\0after", 12)));
        QVERIFY(put("large.txt", QByteArray(530000, 'a')));
        const auto snapshot = core::readRepository(dir.toStdString());
        QVERIFY(snapshot);
        const auto target = WriteTarget::fromPaths(dir, QString::fromStdString(snapshot->gitDirectory),
                                                       QString::fromStdString(snapshot->commonDirectory));
        const auto git = QStandardPaths::findExecutable("git");
        const auto deleted = readPatch(target, git, {"old.txt", PatchAction::Discard});
        const auto added = readPatch(target, git, {"new.txt", PatchAction::Discard, true});
        QCOMPARE(deleted.state, PatchPreview::State::WholeFileOnly);
        QCOMPARE(added.state, PatchPreview::State::WholeFileOnly);
        QVERIFY(patchPlan(deleted, PatchLevel::Hunk, 0, {}).steps.isEmpty());
        QCOMPARE(readPatch(target, git, {"binary.bin", PatchAction::Stage}).state, PatchPreview::State::Binary);
        QCOMPARE(readPatch(target, git, {"large.txt", PatchAction::Stage}).state, PatchPreview::State::Large);

        GitWriteQueue queue;
        QSignalSpy finished(&queue, &GitWriteQueue::finished);
        queue.submit(target, git, patchPlan(added, PatchLevel::File, -1, {}));
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(!QFile::exists(root.filePath("new.txt")));
        const auto removedDestination = finished.last().at(0).value<WriteResult>().recoveryId;
        queue.submit(target, git, patchPlan(deleted, PatchLevel::File, -1, {}));
        QTRY_COMPARE(finished.count(), 2);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QFile restored(root.filePath("old.txt"));
        QVERIFY(restored.open(QIODevice::ReadOnly));
        QCOMPARE(restored.readAll(), QByteArray("rename me\n"));
        restored.close();
        queue.undo(target, finished.last().at(0).value<WriteResult>().recoveryId);
        QTRY_COMPARE(finished.count(), 3);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QVERIFY(!QFile::exists(root.filePath("old.txt")));
        queue.undo(target, removedDestination);
        QTRY_COMPARE(finished.count(), 4);
        QCOMPARE(finished.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QFile destination(root.filePath("new.txt"));
        QVERIFY(destination.open(QIODevice::ReadOnly));
        QCOMPARE(destination.readAll(), QByteArray("rename me\n"));
    }

    void managesBranchesAndTagsWithRecovery()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto dir = root.path();
        auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile file(root.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        QVERIFY(fixtureGit(dir, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(dir, {"config", "user.name", "Ref Fixture"}));
        QVERIFY(fixtureGit(dir, {"config", "user.email", "fixture@example.invalid"}));
        QVERIFY(fixtureGit(dir, {"config", "core.autocrlf", "false"}));
        QVERIFY(fixtureGit(dir, {"config", "tag.gpgSign", "false"}));
        QVERIFY(put("shared.txt", "main"));
        QVERIFY(fixtureGit(dir, {"add", "."}));
        QVERIFY(fixtureGit(dir, {"commit", "-m", "Main"}));
        QVERIFY(fixtureGit(dir, {"checkout", "-b", "other"}));
        QVERIFY(put("shared.txt", "other"));
        QVERIFY(fixtureGit(dir, {"commit", "-am", "Other"}));
        QVERIFY(fixtureGit(dir, {"checkout", "main"}));
        QVERIFY(fixtureGit(dir, {"config", "branch.main.remote", "."}));
        QVERIFY(fixtureGit(dir, {"config", "branch.main.merge", "refs/heads/main"}));

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        view.initialize({dir}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.changesWritable());
        auto waitResult = [&](int count, WriteState state) {
            QTRY_COMPARE(writes.size(), count);
            QCOMPARE(writes.last().at(0).value<WriteResult>().state, state);
            QTRY_VERIFY(view.changesWritable());
        };
        view.changeRef("branch", "topic");
        waitResult(1, WriteState::Succeeded);
        QTRY_VERIFY(sidebarContains(view, "topic"));
        view.changeRef("pin", "topic");
        QVERIFY(sidebarContains(view, QString::fromUtf8("★ topic")));
        view.changeRef("hide", "topic");
        QVERIFY(!sidebarContains(view, "topic"));
        view.toggleHiddenRefs();
        QVERIFY(sidebarContains(view, "topic"));
        view.changeRef("hide", "topic");

        view.changeRef("rename", "main", "renamed");
        waitResult(2, WriteState::Succeeded);
        QTRY_COMPARE(view.headName(), QString("renamed"));
        QByteArray config;
        QVERIFY(fixtureGit(dir, {"config", "--get", "branch.renamed.remote"}, &config));
        QCOMPARE(config, QByteArray("."));
        view.undoRefChange();
        waitResult(3, WriteState::Succeeded);
        QTRY_COMPARE(view.headName(), QString("main"));
        QVERIFY(fixtureGit(dir, {"config", "--get", "branch.main.remote"}, &config));
        QCOMPARE(config, QByteArray("."));

        view.changeRef("deleteBranch", "topic");
        waitResult(4, WriteState::Succeeded);
        QTRY_VERIFY(!sidebarContains(view, "topic"));
        view.undoRefChange();
        waitResult(5, WriteState::Succeeded);
        QTRY_VERIFY(sidebarContains(view, "topic"));

        view.changeRef("tag", "light");
        waitResult(6, WriteState::Succeeded);
        view.changeRef("tag", "annotated", "annotated", "Release note");
        waitResult(7, WriteState::Succeeded);
        QByteArray type;
        QVERIFY(fixtureGit(dir, {"cat-file", "-t", "refs/tags/light"}, &type));
        QCOMPARE(type, QByteArray("commit"));
        QVERIFY(fixtureGit(dir, {"cat-file", "-t", "refs/tags/annotated"}, &type));
        QCOMPARE(type, QByteArray("tag"));
        QByteArray tagId;
        QVERIFY(fixtureGit(dir, {"rev-parse", "refs/tags/annotated"}, &tagId));
        view.changeRef("deleteTag", "annotated");
        waitResult(8, WriteState::Succeeded);
        view.undoRefChange();
        waitResult(9, WriteState::Succeeded);
        QByteArray restored;
        QVERIFY(fixtureGit(dir, {"rev-parse", "refs/tags/annotated"}, &restored));
        QCOMPARE(restored, tagId);

        QVERIFY(put("shared.txt", "dirty user edit"));
        view.changeRef("checkout", "other");
        waitResult(10, WriteState::PartialFailure);
        QCOMPARE(view.headName(), QString("main"));
        QFile tracked(root.filePath("shared.txt"));
        QVERIFY(tracked.open(QIODevice::ReadOnly));
        QCOMPARE(tracked.readAll(), QByteArray("dirty user edit"));
        tracked.close();
        QVERIFY(fixtureGit(dir, {"restore", "--", "shared.txt"}));
        QVERIFY(put("local.txt", "untracked survives"));
        view.changeRef("checkout", "other");
        waitResult(11, WriteState::Succeeded);
        QTRY_COMPARE(view.headName(), QString("other"));
        QFile local(root.filePath("local.txt"));
        QVERIFY(local.open(QIODevice::ReadOnly));
        QCOMPARE(local.readAll(), QByteArray("untracked survives"));
        local.close();
        QVERIFY(local.remove());
        view.changeRef("checkout", "main");
        waitResult(12, WriteState::Succeeded);
        QTRY_COMPARE(view.headName(), QString("main"));

        view.changeRef("branch", "occupied");
        waitResult(13, WriteState::Succeeded);
        QTemporaryDir worktree;
        QVERIFY(worktree.isValid());
        const auto linked = worktree.filePath("linked");
        QVERIFY(fixtureGit(dir, {"worktree", "add", linked, "occupied"}));
        view.undoRefChange();
        waitResult(14, WriteState::RecoveryConflict);
        QVERIFY(fixtureGit(linked, {"symbolic-ref", "--short", "HEAD"}, &restored));
        QCOMPARE(restored, QByteArray("occupied"));
        QVERIFY(fixtureGit(dir, {"rev-parse", "refs/heads/occupied"}, &restored));

    }

    void synchronizesWithLocalRemoteAndRejectsStaleLease()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto seed = root.filePath("seed");
        const auto remote = root.filePath("bare remote");
        const auto clone = root.filePath("cloned copy");
        QVERIFY(QDir().mkpath(seed));
        QVERIFY(QDir().mkpath(remote));
        QVERIFY(fixtureGit(seed, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(remote, {"init", "--bare", "-b", "main"}));
        QVERIFY(fixtureGit(seed, {"remote", "add", "origin", remote}));
        QVERIFY(fixtureGit(seed, {"commit", "--allow-empty", "-m", "A"}));
        QVERIFY(fixtureGit(seed, {"push", "origin", "main"}));
        QByteArray a, b, c, d, actual;
        QVERIFY(fixtureGit(seed, {"rev-parse", "HEAD"}, &a));

        AppViewModel view;
        QSignalSpy writes(&view, &AppViewModel::writeFinished);
        QSignalSpy progress(&view, &AppViewModel::writeProgressChanged);
        view.initialize({}, QStandardPaths::findExecutable("git"));
        QTRY_VERIFY(view.remoteInfo().value("git").toBool());
        view.cloneRepository(remote, clone);
        QTRY_COMPARE(writes.size(), 1);
        QCOMPARE(writes.last().at(0).value<WriteResult>().state, WriteState::Succeeded);
        QTRY_VERIFY(view.changesWritable());
        QCOMPARE(view.remoteInfo().value("names").toStringList(), QStringList{"origin"});
        QCOMPARE(view.remoteInfo().value("upstreamBranch").toString(), QString("main"));
        QCOMPARE(view.remoteLease("origin", "main").toLatin1(), a);
        QVERIFY(progress.size() >= 2);

        view.cloneRepository(remote, clone);
        QTRY_COMPARE(writes.size(), 2);
        QCOMPARE(writes.last().at(0).value<WriteResult>().state, WriteState::Failed);
        QVERIFY(fixtureGit(clone, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, a);

        auto expect = [&](int count, WriteState state) {
            QTRY_COMPARE(writes.size(), count);
            QCOMPARE(writes.last().at(0).value<WriteResult>().state, state);
            QTRY_VERIFY(view.changesWritable());
        };
        QVERIFY(fixtureGit(seed, {"commit", "--allow-empty", "-m", "B"}));
        QVERIFY(fixtureGit(seed, {"push", "origin", "main"}));
        QVERIFY(fixtureGit(seed, {"rev-parse", "HEAD"}, &b));
        view.runRemote("fetch", "origin", {});
        expect(3, WriteState::Succeeded);
        QTRY_COMPARE(view.remoteLease("origin", "main").toLatin1(), b);
        QVERIFY(fixtureGit(clone, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, a);

        view.runRemote("pull", "origin", "main");
        expect(4, WriteState::Succeeded);
        QVERIFY(fixtureGit(clone, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, b);

        QVERIFY(fixtureGit(clone, {"commit", "--allow-empty", "-m", "C"}));
        QVERIFY(fixtureGit(clone, {"rev-parse", "HEAD"}, &c));
        QTRY_VERIFY(view.headSummary().contains(QString::fromLatin1(c)));
        view.runRemote("push", "origin", "main");
        expect(5, WriteState::Succeeded);
        QVERIFY(fixtureGit(remote, {"rev-parse", "refs/heads/main"}, &actual));
        QCOMPARE(actual, c);
        QTRY_COMPARE(view.remoteLease("origin", "main").toLatin1(), c);

        QVERIFY(fixtureGit(seed, {"pull", "--ff-only", "origin", "main"}));
        QVERIFY(fixtureGit(seed, {"commit", "--allow-empty", "-m", "D"}));
        QVERIFY(fixtureGit(seed, {"push", "origin", "main"}));
        QVERIFY(fixtureGit(seed, {"rev-parse", "HEAD"}, &d));
        QVERIFY(fixtureGit(clone, {"reset", "--hard", QString::fromLatin1(b)}));
        QTRY_VERIFY(view.headSummary().contains(QString::fromLatin1(b)));

        view.runRemote("force", "origin", "main", QString::fromLatin1(c));
        expect(6, WriteState::StaleLease);
        QVERIFY(view.remoteInfo().value("feedback").toString().contains("remote branch changed"));
        QVERIFY(fixtureGit(remote, {"rev-parse", "refs/heads/main"}, &actual));
        QCOMPARE(actual, d);
        view.runRemote("fetch", "origin", {});
        expect(7, WriteState::Succeeded);
        QTRY_COMPARE(view.remoteLease("origin", "main").toLatin1(), d);
        view.runRemote("force", "origin", "main", QString::fromLatin1(d));
        expect(8, WriteState::Succeeded);
        QVERIFY(fixtureGit(remote, {"rev-parse", "refs/heads/main"}, &actual));
        QCOMPARE(actual, b);

        QVERIFY(fixtureGit(seed, {"push", "origin", "main"}));
        QVERIFY(fixtureGit(clone, {"commit", "--allow-empty", "-m", "Diverged local"}));
        QByteArray diverged;
        QVERIFY(fixtureGit(clone, {"rev-parse", "HEAD"}, &diverged));
        QTRY_VERIFY(view.headSummary().contains(QString::fromLatin1(diverged)));
        view.runRemote("pull", "origin", "main");
        expect(9, WriteState::PartialFailure);
        QVERIFY(fixtureGit(clone, {"rev-parse", "HEAD"}, &actual));
        QCOMPARE(actual, diverged);
        QCOMPARE(writes.last().at(0).value<WriteResult>().completedSteps, 1);

    }

    void remoteCredentialsAreDelegatedAndTraceIsSuppressed()
    {
        using namespace gitlane;
        QVERIFY(!validCloneSource("https://user:fixture-secret@example.invalid/repo"));
        QVERIFY(!validCloneSource("https://fixture-secret@example.invalid/repo"));
        QVERIFY(!validCloneSource("https://example.invalid/repo?secret=fixture-secret"));
        QVERIFY(!validCloneSource("ext::fixture"));
        QVERIFY(validCloneSource("git@example.invalid:project/repo.git"));
        QVERIFY(validCloneSource("ssh://git@example.invalid/project/repo.git"));

        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto trace = root.filePath("trace.log");
        GitCli cli;
        QSignalSpy finished(&cli, &GitCli::finished);
        QByteArray output;
        connect(&cli, &GitCli::standardOutput, &cli, [&](const QByteArray &bytes) { output += bytes; });
        GitCommand command;
        command.executable = QStandardPaths::findExecutable("git");
        command.workingDirectory = root.path();
        command.arguments = QStringList{"-c", "credential.helper=", "-c",
            "credential.helper=!f() { echo username=fixture; echo password=fixture-only-secret; }; f",
            "credential", "fill"};
        command.network = true;
        command.input = "protocol=https\nhost=example.invalid\n\n";
        command.environment.insert("GIT_TRACE", trace);
        command.environment.insert("GIT_TRACE2_EVENT", trace);
        QVERIFY(cli.start(command));
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished[0][0].value<GitCli::Outcome>(), GitCli::Outcome::Success);
        QVERIFY(output.contains("password=fixture-only-secret"));
        QVERIFY(!QFile::exists(trace));
    }

    void detectsGitVersionAndOptionalLfs()
    {
        gitlane::GitProbe probe;
        int detections = 0;
        gitlane::GitCapabilities result;
        connect(&probe, &gitlane::GitProbe::detected, &probe, [&](const gitlane::GitCapabilities &capabilities) {
            result = capabilities;
            ++detections;
        });
        probe.start(QCoreApplication::applicationFilePath());
        QTRY_COMPARE(detections, 1);
        QCOMPARE(result.version, QVersionNumber(2, 43, 1));
        QVERIFY(result.cliAvailable);
        QVERIFY(result.worktree);
        QVERIFY(result.sparseCheckout);
        QVERIFY(result.lfs);

        qputenv("GITLANE_TEST_VERSION", "2.42.9");
        probe.start(QCoreApplication::applicationFilePath());
        qunsetenv("GITLANE_TEST_VERSION");
        QTRY_COMPARE(detections, 2);
        QCOMPARE(result.version, QVersionNumber(2, 42, 9));
        QVERIFY(!result.cliAvailable);

        probe.start(QCoreApplication::applicationFilePath() + QStringLiteral(".missing"));
        QCOMPARE(detections, 3);
        QVERIFY(!result.cliAvailable);
        QVERIFY(!result.lfs);
    }

    void isolatesRepositoryTabsAndWorktreeSettings()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QDir folder(root.path());
        QVERIFY(folder.mkdir("first"));
        QVERIFY(folder.mkdir("second"));
        QVERIFY(folder.mkdir("unborn"));
        QVERIFY(folder.mkdir("invalid"));
        const auto first = folder.filePath("first");
        const auto second = folder.filePath("second");
        const auto unborn = folder.filePath("unborn");
        const auto invalid = folder.filePath("invalid");
        const auto linked = folder.filePath("linked");

        QVERIFY(fixtureGit(first, {"init", "-b", "main"}));
        QVERIFY(fixtureGit(first, {"commit", "--allow-empty", "-m", "First fixture"}));
        QVERIFY(fixtureGit(first, {"tag", "first-tag"}));
        QVERIFY(fixtureGit(first, {"update-ref", "refs/remotes/origin/first-remote", "HEAD"}));
        QVERIFY(fixtureGit(first, {"worktree", "add", "-b", "linked-branch", linked}));
        QFile untracked(QDir(first).filePath("draft.txt"));
        QVERIFY(untracked.open(QIODevice::WriteOnly));
        QCOMPARE(untracked.write("stash fixture"), qint64(13));
        untracked.close();
        QVERIFY(fixtureGit(first, {"stash", "push", "--include-untracked", "-m", "first-stash"}));
        QFile mergeHead(QDir(first).filePath(".git/MERGE_HEAD"));
        QVERIFY(mergeHead.open(QIODevice::WriteOnly));
        QCOMPARE(mergeHead.write("0000000000000000000000000000000000000001\n"), qint64(41));
        mergeHead.close();

        QVERIFY(fixtureGit(second, {"init", "-b", "second-branch"}));
        QVERIFY(fixtureGit(second, {"commit", "--allow-empty", "-m", "Second fixture"}));
        QVERIFY(fixtureGit(unborn, {"init", "-b", "future"}));

        QStandardPaths::setTestModeEnabled(true);
        gitlane::AppViewModel view;
        view.initialize({first, second, linked, unborn, invalid}, folder.filePath("missing-git"));
        QTRY_VERIFY(view.startupDone());
        QCOMPARE(view.repositoryTabs().size(), 5);
        QCOMPARE(view.repositoryState(), QStringLiteral("error"));
        QVERIFY(view.sidebarRows().isEmpty());

        const auto tabs = view.repositoryTabs();
        const auto tab = [&](int index) { return tabs[index].toMap().value("id").toInt(); };
        view.activateRepository(tab(0));
        QCOMPARE(view.repositoryState(), QStringLiteral("repository"));
        QCOMPARE(view.headName(), QStringLiteral("main"));
        QCOMPARE(view.operationName(), QStringLiteral("Merge in progress"));
        const auto firstHead = view.headSummary();
        QVERIFY(sidebarContains(view, QStringLiteral("HEAD  main")));
        QVERIFY(sidebarContains(view, QStringLiteral("first-tag")));
        QVERIFY(sidebarContains(view, QStringLiteral("origin/first-remote")));
        QVERIFY(sidebarContains(view, QStringLiteral("first-stash")));
        QTRY_VERIFY(view.graphReady());
        bool stashDecorated = false;
        const auto *graph = view.graphModel();
        for (int row = 0; row < graph->rowCount(); ++row) {
            for (const auto &ref : graph->data(graph->index(row, 0), gitlane::GraphListModel::Decorations).toList()) {
                const auto data = ref.toMap();
                if (data.value("kind").toInt() == int(gitlane::core::DecorationKind::Stash)
                    && data.value("label").toString().contains("first-stash"))
                    stashDecorated = true;
            }
        }
        QVERIFY(stashDecorated);
        view.toggleSidebar();
        QVERIFY(!view.sidebarVisible());

        view.activateRepository(tab(1));
        QCOMPARE(view.headName(), QStringLiteral("second-branch"));
        QVERIFY(view.headSummary() != firstHead);
        QVERIFY(!sidebarContains(view, QStringLiteral("first-tag")));
        QVERIFY(!sidebarContains(view, QStringLiteral("first-stash")));
        QVERIFY(view.sidebarVisible());

        view.activateRepository(tab(2));
        QCOMPARE(view.headName(), QStringLiteral("linked-branch"));
        QCOMPARE(view.headSummary(), firstHead);
        QVERIFY(view.operationName().isEmpty());
        QVERIFY(sidebarContains(view, QStringLiteral("HEAD  linked-branch")));
        QVERIFY(sidebarContains(view, QStringLiteral("first-tag")));
        QVERIFY(view.sidebarVisible());

        view.activateRepository(tab(3));
        QCOMPARE(view.repositoryState(), QStringLiteral("unborn"));
        QCOMPARE(view.headName(), QStringLiteral("future"));
        QVERIFY(sidebarContains(view, QStringLiteral("Unborn: future")));

        view.closeRepository(tab(0));
        view.openRepository(first);
        QTRY_VERIFY(view.startupDone());
        QCOMPARE(view.headSummary(), firstHead);
        QVERIFY(!view.sidebarVisible());

        view.closeRepository(tab(4));
        view.openRepository(invalid);
        view.closeRepository(view.activeRepository());
        view.activateRepository(tab(1));
        QTRY_VERIFY(view.startupDone());
        QCOMPARE(view.headName(), QStringLiteral("second-branch"));
        QCOMPARE(view.repositoryTabs().size(), 4);
    }


    void showsSelectedCommitAndChangedFileTree()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto directory = root.path();
        QVERIFY(fixtureGit(directory, {"init", "-b", "main"}));
        QDir folder(directory);
        QVERIFY(folder.mkdir("src"));
        QVERIFY(folder.mkdir("docs"));
        const auto write = [&folder](const QString &path, const QByteArray &contents) {
            QFile file(folder.filePath(path));
            return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
        };
        QVERIFY(write("previous.txt", "a unique rename fixture\n"));
        QVERIFY(write("removed.txt", "delete this\n"));
        QVERIFY(write("src/working.txt", "before\n"));
        QVERIFY(fixtureGit(directory, {"add", "."}));
        QVERIFY(fixtureGit(directory, {"commit", "-m", "Root fixture"}, nullptr, 978307200));

        QVERIFY(folder.rename("previous.txt", "docs/new-name.txt"));
        QVERIFY(folder.remove("removed.txt"));
        QVERIFY(write("docs/added.txt", "independent new file\n"));
        QVERIFY(write("src/working.txt", "after\n"));
        QVERIFY(fixtureGit(directory, {"add", "-A"}));
        QVERIFY(fixtureGit(directory, {"commit", "-m", "Update fixture", "-m", "Preserve the full message."},
                           nullptr, 978307201));

        gitlane::AppViewModel view;
        view.initialize({directory}, folder.filePath("missing-git"));
        QTRY_COMPARE(view.graphModel()->rowCount(), 2);
        QCOMPARE(view.selectedGraphRow(), -1);
        view.selectGraphRow(0);
        QTRY_VERIFY(!view.detailsPending());
        QCOMPARE(view.selectedGraphRow(), 0);
        const auto detail = view.commitDetails();
        QCOMPARE(detail.value("author").toString(), QStringLiteral("GitLane Test"));
        QCOMPARE(detail.value("email").toString(), QStringLiteral("fixture@example.invalid"));
        QCOMPARE(detail.value("message").toString(), QStringLiteral("Update fixture\n\nPreserve the full message."));
        QCOMPARE(detail.value("parents").toStringList().size(), 1);
        QCOMPARE(detail.value("fileCount").toInt(), 4);
        QVERIFY(detail.value("filesAvailable").toBool());

        const auto *files = view.changedFiles();
        const auto value = [files](int row, int role) { return files->data(files->index(row, 0), role); };
        QCOMPARE(files->rowCount(), 6);
        QCOMPARE(value(0, gitlane::ChangedFilesModel::Path).toString(), QStringLiteral("docs"));
        QCOMPARE(value(2, gitlane::ChangedFilesModel::Path).toString(), QStringLiteral("docs/new-name.txt"));
        QCOMPARE(value(2, gitlane::ChangedFilesModel::PreviousPath).toString(), QStringLiteral("previous.txt"));
        QCOMPARE(value(2, gitlane::ChangedFilesModel::Kind).toInt(), int(gitlane::core::ChangeKind::Renamed));
        view.toggleChangedFolder(0);
        QCOMPARE(files->rowCount(), 4);
        QVERIFY(!value(0, gitlane::ChangedFilesModel::Expanded).toBool());
        view.toggleChangedFolder(0);
        QCOMPARE(files->rowCount(), 6);
        QVERIFY(value(0, gitlane::ChangedFilesModel::Expanded).toBool());

        view.selectGraphRow(1);
        view.selectGraphRow(0);
        view.selectGraphRow(1);
        QTRY_VERIFY(!view.detailsPending());
        QCOMPARE(view.selectedGraphRow(), 1);
        QCOMPARE(view.commitDetails().value("message").toString(), QStringLiteral("Root fixture"));
        QVERIFY(view.commitDetails().value("parents").toStringList().isEmpty());
        QCOMPARE(view.commitDetails().value("fileCount").toInt(), 3);

        auto *search = view.searchModel();
        const auto searchId = [&] { return search->data(search->index(0, 0), gitlane::GraphListModel::CommitId).toString(); };
        view.searchHistory(0, "FULL MESSAGE");
        QTRY_VERIFY(!view.searchPending());
        QCOMPARE(search->rowCount(), 1);
        const auto updated = searchId();
        auto parents = search->data(search->index(0, 0), gitlane::GraphListModel::Ancestry).toStringList();
        QCOMPARE(parents.size(), 1);
        view.selectGraphRow(0);
        QTRY_VERIFY(!view.detailsPending());
        QCOMPARE(view.commitDetails().value("id").toString(), updated);

        view.searchHistory(1, "FIXTURE@EXAMPLE.INVALID");
        QTRY_VERIFY(!view.searchPending());
        QCOMPARE(search->rowCount(), 2);
        view.searchHistory(2, parents.first());
        QTRY_VERIFY(!view.searchPending());
        QCOMPARE(search->rowCount(), 1);
        QCOMPARE(searchId(), parents.first());
        view.searchHistory(3, "docs");
        QTRY_VERIFY(!view.searchPending());
        QCOMPARE(search->rowCount(), 1);
        QCOMPARE(searchId(), updated);
        view.searchHistory(4, "2001-01-01..2001-01-02");
        QTRY_VERIFY(!view.searchPending());
        QCOMPARE(search->rowCount(), 2);
        view.searchHistory(4, "2001-01-01..invalid");
        QVERIFY(!view.searchError().isEmpty());
        view.searchHistory(0, "root");
        view.clearSearch();
        QCoreApplication::processEvents();
        QVERIFY(!view.searchActive());
        QCOMPARE(search->rowCount(), 0);
        QCOMPARE(view.graphModel()->rowCount(), 2);
    }

    void comparesFilesAndBoundsPreviews()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto directory = root.path();
        QDir folder(directory);
        const auto write = [&folder](const QString &path, const QByteArray &contents) {
            QFile file(folder.filePath(path));
            return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
        };
        QVERIFY(fixtureGit(directory, {"init", "-b", "main"}));
        QVERIFY(write("words.cpp", "int result = first + second;\n"));
        QVERIFY(write("space.txt", "a b\n"));
        QVERIFY(write("removed.txt", "remove me\n"));
        QVERIFY(write("rename.txt", "keep identical data\n"));
        QVERIFY(write("binary.dat", QByteArray("\0old", 4)));
        QImage image(4, 4, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(folder.filePath("picture.png")));
        QVERIFY(fixtureGit(directory, {"add", "."}));
        QVERIFY(fixtureGit(directory, {"commit", "-m", "Before"}, nullptr, 978307200));

        QVERIFY(write("words.cpp", "int result = first + third; // <b>safe</b>\n"));
        QVERIFY(write("space.txt", "a    b\n"));
        QVERIFY(folder.remove("removed.txt"));
        QVERIFY(folder.rename("rename.txt", "renamed.txt"));
        QVERIFY(write("added.txt", "new path\n"));
        QVERIFY(write("binary.dat", QByteArray("\0new", 4)));
        image.fill(Qt::blue);
        QVERIFY(image.save(folder.filePath("picture.png")));
        QVERIFY(write("large.txt", QByteArray(5 * 1024 * 1024, 'x')));
        QVERIFY(fixtureGit(directory, {"add", "-A"}));
        QVERIFY(fixtureGit(directory, {"commit", "-m", "After"}, nullptr, 978307201));
        QByteArray head;
        QVERIFY(fixtureGit(directory, {"rev-parse", "HEAD"}, &head));

        using namespace gitlane::core;
        const auto compare = [&](const char *oldPath, const char *newPath, Whitespace mode = Whitespace::Exact) {
            return readFileDiff(directory.toUtf8().toStdString(), head.toStdString(), oldPath, newPath, mode);
        };
        const auto addition = compare("", "added.txt");
        QVERIFY(addition.state == DiffState::Text && !addition.hunks.empty());
        QCOMPARE(addition.hunks[0].lines[0].origin, '+');
        const auto deletion = compare("removed.txt", "");
        QVERIFY(deletion.state == DiffState::Text && !deletion.hunks.empty());
        QCOMPARE(deletion.hunks[0].lines[0].origin, '-');
        const auto rename = compare("rename.txt", "renamed.txt");
        QVERIFY(rename.state == DiffState::Text && rename.hunks.empty());
        QCOMPARE(QByteArray::fromStdString(rename.before.id), QByteArray::fromStdString(rename.after.id));
        const auto binary = compare("binary.dat", "binary.dat");
        QVERIFY(binary.state == DiffState::Binary);
        QVERIFY(binary.before.id != binary.after.id);
        const auto large = compare("", "large.txt");
        QVERIFY(large.state == DiffState::Large && large.hunks.empty());
        QCOMPARE(large.after.size, std::size_t(5 * 1024 * 1024));
        QVERIFY(!compare("space.txt", "space.txt").hunks.empty());
        QVERIFY(compare("space.txt", "space.txt", Whitespace::IgnoreAmount).hunks.empty());
        QVERIFY(compare("space.txt", "space.txt", Whitespace::IgnoreAll).hunks.empty());

        gitlane::AppViewModel view;
        view.initialize({directory}, folder.filePath("missing-git"));
        QTRY_COMPARE(view.graphModel()->rowCount(), 2);
        view.selectGraphRow(0);
        QTRY_VERIFY(!view.detailsPending());
        const auto indexFor = [&](const QString &path) {
            const auto *files = view.changedFiles();
            for (int i = 0; i < files->rowCount(); ++i) {
                if (files->data(files->index(i, 0), gitlane::ChangedFilesModel::Path).toString() == path)
                    return i;
            }
            return -1;
        };
        QVERIFY(indexFor("words.cpp") >= 0);
        view.openChangedFile(indexFor("words.cpp"));
        auto *diff = view.diffModel();
        QCOMPARE(diff->state(), QStringLiteral("loading"));
        QTRY_COMPARE(diff->state(), QStringLiteral("text"));
        const auto row = diff->data(diff->index(1, 0), Qt::UserRole + 1).toMap();
        const auto changed = row.value("right").toString();
        QVERIFY(changed.contains("background-color"));
        QVERIFY(changed.contains("&lt;"));
        QVERIFY(!changed.contains("<b>"));

        view.openChangedFile(indexFor("large.txt"));
        QCOMPARE(diff->state(), QStringLiteral("loading"));
        bool eventDelivered = false;
        QTimer::singleShot(0, &view, [&] { eventDelivered = true; });
        QTRY_VERIFY(eventDelivered);
        QTRY_COMPARE(diff->state(), QStringLiteral("large"));
        QCOMPARE(diff->rowCount(), 0);

        view.openChangedFile(indexFor("picture.png"));
        QTRY_COMPARE(diff->state(), QStringLiteral("binary"));
        QVERIFY(diff->before().value("image").toString().startsWith("data:image/png;base64,"));
        QVERIFY(diff->before().value("image") != diff->after().value("image"));

        view.openChangedFile(indexFor("words.cpp"));
        view.selectGraphRow(1);
        QTRY_VERIFY(!view.detailsPending());
        QVERIFY(diff->path().isEmpty());
    }

    void refreshDebounceAndSupersession()
    {
        using namespace gitlane;
        RefreshSchedule schedule;
        schedule.notify(0, {Worktree, false, {"a"}});
        QVERIFY(!schedule.ready(149));
        QVERIFY(schedule.ready(150));
        QCOMPARE(schedule.start().paths, QSet<QString>{"a"});
        const auto first = schedule.revision();

        schedule.notify(220, {Index, false, {}});
        schedule.notify(340, {Worktree, false, {"b"}});
        QVERIFY(!schedule.ready(489));
        QVERIFY(schedule.ready(490));
        const auto merged = schedule.start();
        QCOMPARE(merged.scopes, unsigned(Index | Worktree));
        const QSet<QString> both{"a", "b"};
        QCOMPARE(merged.paths, both);
        const auto second = schedule.revision();
        QVERIFY(schedule.complete(second));
        QVERIFY(!schedule.complete(first));
        QVERIFY(!schedule.ready(600));

        schedule.notify(700, {Head, false, {}});
        QVERIFY(!schedule.ready(849));
        QVERIFY(schedule.ready(850));
        QCOMPARE(schedule.start().scopes, unsigned(Head));
    }

    void refreshRejectsLateWorkerAndKeepsUiResponsive()
    {
        using namespace gitlane;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(fixtureGit(root.path(), {"init", "-b", "main"}));
        const auto snapshot = core::readRepository(root.path().toStdString());
        QVERIFY(snapshot);

        QSemaphore unblock;
        std::atomic_bool olderStarted{false};
        std::atomic_bool olderFinished{false};
        QStringList applied;
        RepositoryRefresh refresh([&](int, const RefreshResult &result) {
            applied << QString::fromStdString(result.status->files.begin()->first);
        }, nullptr, [&](const RepositoryRefresh::Snapshot &, const RefreshRequest &request) {
            auto status = std::make_shared<core::WorkingTreeStatus>();
            const auto older = request.paths.contains("old") && !request.paths.contains("new");
            if (older) {
                olderStarted = true;
                unblock.tryAcquire(1, 4000);
                olderFinished = true;
            }
            status->files.emplace(request.paths.contains("new") ? "new" : older ? "old" : "initial",
                                  core::WorkingFileStatus{0, core::Modified});
            return RefreshResult{{}, status, false};
        });
        refresh.add(1, snapshot);
        QTRY_COMPARE(applied, QStringList{"initial"});
        refresh.notify(1, {Worktree, false, {"old"}});
        QTRY_VERIFY(olderStarted.load());
        bool heartbeat = false;
        QTimer::singleShot(0, this, [&] { heartbeat = true; });
        QTRY_VERIFY(heartbeat);
        QVERIFY(!olderFinished.load());
        refresh.notify(1, {Worktree, false, {"new"}});
        QTRY_COMPARE(applied.size(), 2);
        QCOMPARE(applied.last(), QString("new"));
        QVERIFY(!olderFinished.load());
        unblock.release();
        QTRY_VERIFY(olderFinished.load());
        QTest::qWait(50);
        QCOMPARE(applied.size(), 2);
    }

    void refreshWorkingTreeScenarios()
    {
        using namespace gitlane;
        const bool benchmark = qEnvironmentVariableIsSet("GITLANE_REFRESH_BENCHMARK");
        // Keep the portable functional fixture below macOS's per-process watch
        // descriptor budget. The separate Linux timing gate still uses 10,000 files.
        const int fileCount = benchmark ? 10000 : 30;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const auto primary = root.filePath("primary");
        const auto linked = root.filePath("linked");
        QVERIFY(QDir().mkpath(primary));
        QVERIFY(fixtureGit(primary, {"init", "-b", "main"}));
        auto relative = [](int i) {
            return QString("group%1/nested%2/file%3.txt").arg(i % 10).arg(i % 100).arg(i);
        };
        auto write = [&](const QString &repo, int number, const QByteArray &data) {
            QFile file(QDir(repo).filePath(relative(number)));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
        };
        for (int i = 0; i < fileCount; ++i) {
            QVERIFY(QDir(primary).mkpath(QString("group%1/nested%2").arg(i % 10).arg(i % 100)));
            QVERIFY(write(primary, i, "original tracked content\n"));
        }
        QVERIFY(fixtureGit(primary, {"add", "."}));
        QVERIFY(fixtureGit(primary, {"commit", "-m", "Fixed refresh fixture"}, nullptr, 978307200));
        QVERIFY(fixtureGit(primary, {"worktree", "add", "-b", "linked", linked}));
        QVERIFY(write(primary, 0, "staged initial\n"));
        QVERIFY(fixtureGit(primary, {"add", relative(0)}));
        QVERIFY(write(primary, 1, "unstaged initial\n"));

        AppViewModel view;
        QSignalSpy metrics(&view, &AppViewModel::refreshMeasured);
        view.initialize({primary, linked}, {});
        QTRY_COMPARE_WITH_TIMEOUT(metrics.size(), 2, 10000);
        const auto tabs = view.repositoryTabs();
        const int primaryId = tabs.at(0).toMap().value("id").toInt();
        const int linkedId = tabs.at(1).toMap().value("id").toInt();
        view.activateRepository(primaryId);
        auto hasFile = [&](bool staged, int number) {
            const auto files = staged ? view.stagedFiles() : view.unstagedFiles();
            return std::any_of(files.begin(), files.end(), [&](const QVariant &row) {
                return row.toMap().value("path").toString() == relative(number);
            });
        };
        QVERIFY(hasFile(true, 0));
        QVERIFY(hasFile(false, 1));

        QElapsedTimer heartbeat;
        QTimer probe;
        probe.setTimerType(Qt::PreciseTimer);
        probe.setInterval(5);
        qint64 maxGap = 0;
        connect(&probe, &QTimer::timeout, &view, [&] { maxGap = qMax(maxGap, heartbeat.restart()); });

        auto expect = [&](const char *scenario, int id, unsigned required, unsigned forbidden = 0,
                          bool separateNativeNotifications = false, int sharedRefTab = 0) {
            maxGap = 0;
            heartbeat.start();
            probe.start();
            const auto matches = [=](const auto &row) {
                return row.at(0).toInt() == id && (row.at(1).toUInt() & required) == required;
            };
            const auto matchesSharedRef = [sharedRefTab](const auto &row) {
                return row.at(0).toInt() == sharedRefTab && (row.at(1).toUInt() & Refs);
            };
            auto hasSample = [&] {
                return std::any_of(metrics.begin(), metrics.end(), matches)
                    && (!sharedRefTab || std::any_of(metrics.begin(), metrics.end(), matchesSharedRef));
            };
            QElapsedTimer timeout;
            timeout.start();
            while (!hasSample() && timeout.elapsed() < 5000)
                metrics.wait(static_cast<int>(5000 - timeout.elapsed()));
            QTest::qWait(benchmark ? 210 : 700);
            probe.stop();
            const auto samples = static_cast<const QList<QList<QVariant>> &>(metrics);
            metrics.clear();
            QVERIFY2(std::any_of(samples.begin(), samples.end(), matches), scenario);
            if (sharedRefTab)
                QVERIFY2(std::any_of(samples.begin(), samples.end(), matchesSharedRef), scenario);
            for (const auto &row : samples) {
                if (row.at(0).toInt() != id)
                    continue;
                const auto scopes = row.at(1).toUInt();
                const auto debounce = row.at(2).toLongLong();
                const auto elapsed = row.at(3).toLongLong();
                qInfo().noquote() << "REFRESH" << scenario << "scopes" << scopes << "debounce_ms" << debounce
                                  << "execution_ms" << elapsed << "heartbeat_max_gap_ms" << maxGap;
                const bool completeScope = (scopes & required) == required;
                const bool nativeSubset = !benchmark && separateNativeNotifications && (scopes & ~required) == 0;
                QVERIFY2((completeScope || nativeSubset) && !(scopes & forbidden), scenario);
                QVERIFY2(debounce >= RefreshSchedule::debounceMs, scenario);
                if (benchmark) {
                    QVERIFY2(elapsed < 100, scenario);
                    QVERIFY2(maxGap < 100, scenario);
                }
            }
            // Native file notifications can arrive in separate bursts after a
            // cross-directory edit or an explicit write-completion event.
            // Keep the single-refresh gate for the Linux reference workload.
            if (benchmark || !separateNativeNotifications)
                QCOMPARE(std::count_if(samples.begin(), samples.end(), matches), 1);
        };

        metrics.clear();
        QVERIFY(write(primary, 2, "one changed file\n"));
        expect("single-file", primaryId, Worktree, Head | Refs | Index);
        QVERIFY(hasFile(false, 2));

        QVERIFY(write(primary, 2, "original tracked content\n"));
        if (benchmark)
            QTest::qWait(30);
        QVERIFY(write(primary, 3, "newest burst entry\n"));
        expect("burst-across-directories", primaryId, Worktree, Head | Refs | Index, true);
        QVERIFY(!hasFile(false, 2));
        QVERIFY(hasFile(false, 3));

        QVERIFY(fixtureGit(primary, {"add", relative(3)}));
        expect("index-only", primaryId, Index, Worktree);
        QVERIFY(hasFile(true, 3));
        QVERIFY(!hasFile(false, 3));

        QVERIFY(fixtureGit(primary, {"update-ref", "refs/heads/extra", "HEAD"}));
        expect("shared-ref", primaryId, Refs, Worktree | Index);
        const auto refs = view.sidebarRows();
        QVERIFY(std::any_of(refs.begin(), refs.end(), [](const QVariant &row) {
            return row.toMap().value("label").toString() == "extra";
        }));

        QVERIFY(fixtureGit(primary, {"symbolic-ref", "HEAD", "refs/heads/extra"}));
        expect("head-only", primaryId, Head, Worktree | Index | Refs);
        QCOMPARE(view.headName(), QString("extra"));

        QVERIFY(fixtureGit(primary, {"commit", "-m", "Refresh completed write"}, nullptr, 978307300));
        view.gitWriteCompleted(primaryId, Head | Refs | Index);
        // Consume the linked tab's shared-ref update before starting its independent file edit.
        expect("git-write-completion", primaryId, Head | Refs | Index, Worktree, true, linkedId);
        QVERIFY(view.stagedFiles().isEmpty());

        view.activateRepository(linkedId);
        QVERIFY(write(linked, 4, "linked working tree edit\n"));
        expect("linked-worktree-file", linkedId, Worktree, Index | Head | Refs);
        QVERIFY(hasFile(false, 4));
        QVERIFY(fixtureGit(linked, {"add", relative(4)}));
        expect("linked-worktree-index", linkedId, Index, Worktree);
        QVERIFY(hasFile(true, 4));
    }

    void graphLanes_data()
    {
        QTest::addColumn<QString>("fixture");
        QTest::addColumn<int>("parentCount");
        QTest::newRow("linear") << QStringLiteral("linear") << 1;
        QTest::newRow("merge") << QStringLiteral("merge") << 2;
        QTest::newRow("octopus") << QStringLiteral("octopus") << 3;
    }

    void graphLanes()
    {
        QFETCH(QString, fixture);
        QFETCH(int, parentCount);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QVERIFY(fixtureGit(root.path(), {"init", "-b", "main"}));
        QByteArray tree;
        QVERIFY(fixtureGit(root.path(), {"mktree"}, &tree));

        int date = 978307200;
        auto create = [&](const QString &message, const QList<QByteArray> &parents, QByteArray &id) {
            QStringList args{"commit-tree", QString::fromLatin1(tree), "-m", message};
            for (const auto &parent : parents)
                args << "-p" << QString::fromLatin1(parent);
            return fixtureGit(root.path(), args, &id, ++date);
        };
        QByteArray base;
        QVERIFY(create("root", {}, base));
        QByteArray left;
        QVERIFY(create("left", {base}, left));
        QByteArray right;
        QByteArray third;
        if (parentCount >= 2)
            QVERIFY(create("right", {base}, right));
        if (parentCount == 3)
            QVERIFY(create("third", {base}, third));

        QList<QByteArray> parents{left};
        if (!right.isEmpty())
            parents << right;
        if (!third.isEmpty())
            parents << third;
        QByteArray tip;
        QVERIFY(create("tip", parents, tip));
        QVERIFY(fixtureGit(root.path(), {"update-ref", "refs/heads/main", QString::fromLatin1(tip)}));
        QVERIFY(fixtureGit(root.path(), {"update-ref", "refs/remotes/origin/left", QString::fromLatin1(left)}));
        QVERIFY(fixtureGit(root.path(), {"tag", "-a", "base-tag", "-m", "annotated", QString::fromLatin1(base)},
                           nullptr, date + 1));

        const auto snapshot = gitlane::core::readRepository(root.path().toUtf8().toStdString());
        QVERIFY(snapshot);
        QFile expected(QStringLiteral(":/graph-fixtures/%1.graph").arg(fixture));
        QVERIFY(expected.open(QIODevice::ReadOnly | QIODevice::Text));
        const auto golden = expected.readAll();

        for (const std::size_t chunk : {1u, 2u, 2048u}) {
            gitlane::core::GraphWalk graph(*snapshot);
            QByteArray serialized;
            std::size_t offset = 0;
            bool complete = false;
            while (!complete) {
                const auto page = graph.nextPage(chunk);
                QVERIFY(!page->failed);
                QCOMPARE(page->offset, offset);
                QVERIFY(page->rows.size() <= chunk);
                QVERIFY(page->complete || !page->rows.empty());
                offset += page->rows.size();
                complete = page->complete;
                QVERIFY(offset <= 5u);
                for (const auto &row : page->rows) {
                    serialized += QByteArray::fromStdString(row.summary) + ' '
                        + QByteArray::number(static_cast<qulonglong>(row.lane))
                        + (row.incoming ? " in " : " new ") + laneList(row.through)
                        + " -> " + laneList(row.parentLanes);
                    for (const auto &ref : row.refs)
                        serialized += " | " + QByteArray::fromStdString(ref.label);
                    serialized += '\n';
                }
            }
            QCOMPARE(serialized, golden);
        }

        QVERIFY(fixtureGit(root.path(), {"commit-graph", "write", "--reachable"}));
        QByteArray ordered;
        QVERIFY(fixtureGit(root.path(), {"rev-list", "--date-order", "HEAD"}, &ordered));
        gitlane::AppViewModel indexed;
        indexed.initialize({root.path()}, QStandardPaths::findExecutable(QStringLiteral("git")));
        QTRY_COMPARE(indexed.graphModel()->rowCount(), static_cast<int>(ordered.split('\n').size()));
        const auto ids = ordered.split('\n');
        for (int i = 0; i < ids.size(); ++i)
            QCOMPARE(indexed.graphModel()->index(i, 0).data(gitlane::GraphListModel::CommitId).toByteArray(),
                     ids.at(i));
    }

};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().size() == 3 && app.arguments().at(1) == "--gitlane-sequence-editor")
        return gitlane::writeRebaseSequence(app.arguments().at(2));
    const auto arguments = app.arguments();
    if (arguments.value(1) == QStringLiteral("--fixture-recovery-crash")) {
        using namespace gitlane;
        const auto path = arguments.value(2);
        const auto snapshot = core::readRepository(path.toStdString());
        if (!snapshot)
            return 25;
        const auto target = WriteTarget::fromPaths(path, QString::fromStdString(snapshot->gitDirectory),
                                                        QString::fromStdString(snapshot->commonDirectory));
        GitRecovery recovery(target);
        QLockFile lock(recovery.lockPath());
        if (!lock.tryLock(0) || recovery.prepare("Interrupted fixture", Worktree, {{"local.txt"}, {}}).isEmpty())
            return 26;
        QFile file(QDir(path).filePath("local.txt"));
        if (!file.open(QIODevice::WriteOnly) || file.write("interrupted") != 11)
            return 27;
        file.close();
        std::_Exit(37);
    }
    if (arguments.value(1) == QStringLiteral("--fixture-write")) {
        const auto base = QDir(arguments.value(2)).filePath(arguments.value(3));
        QFile marker(base + ".began");
        if (!marker.open(QIODevice::WriteOnly))
            return 8;
        marker.close();
        const auto mode = arguments.value(4);
        std::fputs("Writing fixture: 42%\r", stderr);
        std::fflush(stderr);
        if (mode == "hold") {
            QElapsedTimer clock;
            clock.start();
            while (!QFile::exists(base + ".release") && clock.elapsed() < 8000)
                QThread::msleep(10);
        }
        return mode == "fail" ? 7 : 0;
    }
    if (arguments.value(1) == QStringLiteral("--fixture-stream")) {
        const auto stdoutBytes = qgetenv("GIT_TERMINAL_PROMPT") + ':' + qgetenv("GITLANE_TEST_MARKER")
            + ':' + arguments.value(2).toUtf8();
        std::fwrite(stdoutBytes.constData(), 1, size_t(stdoutBytes.size()), stdout);
        std::fputs("Receiving objects: ", stderr);
        std::fflush(stderr);
        QThread::msleep(20);
        std::fputs("42% (42/100)\rResolving deltas: 99%", stderr);
        return 0;
    }
    if (arguments.value(1) == QStringLiteral("--fixture-wait")) {
        QThread::msleep(10000);
        return 0;
    }
    if (arguments.value(1) == QStringLiteral("--fixture-exit"))
        return 7;
    if (arguments.value(1) == QStringLiteral("--version")) {
        const auto version = qEnvironmentVariable("GITLANE_TEST_VERSION", QStringLiteral("2.43.1.windows.1"));
        std::puts(("git version " + version.toLatin1()).constData());
        return 0;
    }
    if (arguments.value(1) == QStringLiteral("--list-cmds=builtins")) {
        std::puts("add status worktree sparse-checkout");
        return 0;
    }
    if (arguments.mid(1) == QStringList{QStringLiteral("lfs"), QStringLiteral("version")}) {
        std::puts("git-lfs/3.6.1");
        return 0;
    }

    qRegisterMetaType<GitCli::Outcome>("gitlane::GitCli::Outcome");
    qRegisterMetaType<gitlane::WriteState>("gitlane::WriteState");
    qRegisterMetaType<gitlane::WriteResult>("gitlane::WriteResult");
    CoreTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_core.moc"
