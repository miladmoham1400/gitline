#include "git_backend_version.h"
#include "git_capabilities.h"
#include "git_cli.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QtTest>

#include <cstdio>

using gitlane::GitCli;
using gitlane::GitCommand;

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
