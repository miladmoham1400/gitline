#include "app_view_model.h"
#include "commit_graph.h"
#include "commit_details.h"
#include "file_diff.h"
#include "git_backend_version.h"
#include "git_capabilities.h"
#include "git_cli.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSignalSpy>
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
