#include "app_view_model.h"
#include "git_backend_version.h"
#include "git_capabilities.h"
#include "git_cli.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QtTest>

#include <cstdio>

using gitlane::GitCli;
using gitlane::GitCommand;

namespace {

bool fixtureGit(const QString &path, const QStringList &arguments)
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
    git.setProcessEnvironment(environment);
    git.start(QStringLiteral("git"), QStringList{
        QStringLiteral("-c"), QStringLiteral("user.name=GitLane Test"),
        QStringLiteral("-c"), QStringLiteral("user.email=fixture@example.invalid"),
        QStringLiteral("-c"), QStringLiteral("commit.gpgsign=false"),
    } + arguments);
    if (!git.waitForFinished(15000) || git.exitStatus() != QProcess::NormalExit || git.exitCode() != 0) {
        qWarning().noquote() << git.readAllStandardError();
        return false;
    }
    return true;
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

};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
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
    CoreTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_core.moc"
