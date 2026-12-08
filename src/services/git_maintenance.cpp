#include "git_maintenance.h"
#include "git_write_queue.h"
#include "repository_scope.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QElapsedTimer>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <algorithm>

namespace gitlane {
namespace {

constexpr int minimumObjectAgeDays = 30;
constexpr int maximumPruneObjects = 2000;

std::optional<QByteArray> runGit(const WriteTarget &target, const QString &git, const QStringList &arguments)
{
    if (git.isEmpty())
        return std::nullopt;
    auto command = boundGitCommand(target, git,
        QStringList{"--no-optional-locks", "--no-replace-objects", "-c", "protocol.allow=never", "-c", "gc.auto=0"} + arguments);
    command.environment.insert("LC_ALL", "C");
    command.environment.insert("GIT_NO_LAZY_FETCH", "1");
    command.environment.insert("GIT_ALLOW_PROTOCOL", "");
    QProcess process;
    process.setWorkingDirectory(command.workingDirectory);
    process.setProcessEnvironment(command.environment);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(command.executable, command.arguments);
    process.closeWriteChannel();
    QByteArray output;
    QElapsedTimer elapsed;
    elapsed.start();
    while (process.state() != QProcess::NotRunning) {
        process.waitForReadyRead(100);
        output += process.readAllStandardOutput();
        if (output.size() > 1024 * 1024 || elapsed.hasExpired(60000)) {
            process.kill();
            process.waitForFinished();
            return std::nullopt;
        }
    }
    output += process.readAllStandardOutput();
    if (process.error() == QProcess::FailedToStart || process.exitStatus() != QProcess::NormalExit
        || process.exitCode() != 0 || output.size() > 1024 * 1024)
        return std::nullopt;
    return output;
}

bool hasWriters(const QDir &directory)
{
    const QStringList states{"MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "REBASE_HEAD",
                             "BISECT_START", "sequencer", "rebase-apply", "rebase-merge", "gc.pid",
                             "shallow", "objects/info/alternates", "objects/info/http-alternates"};
    for (const auto &state : states)
        if (directory.exists(state))
            return true;
    const auto filters = QDir::Files | QDir::Hidden | QDir::System;
    if (!directory.entryList({"*.lock"}, filters).isEmpty())
        return true;
    for (const auto &path : {"refs", "objects"}) {
        QDirIterator entries(directory.filePath(path), {"*.lock", "tmp_*", "*.promisor"},
                             filters, QDirIterator::Subdirectories);
        if (entries.hasNext())
            return true;
    }
    return false;
}

QString objectPath(const QString &oid)
{
    return oid.left(2) + '/' + oid.mid(2);
}

QByteArray digest(const QString &path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return file.open(QIODevice::ReadOnly) && hash.addData(&file) ? hash.result() : QByteArray{};
}

bool saveObject(const QString &source, const QString &destination)
{
    QFile original(source);
    QSaveFile backup(destination);
    if (!original.open(QIODevice::ReadOnly) || !backup.open(QIODevice::WriteOnly))
        return false;
    while (!original.atEnd()) {
        const auto block = original.read(64 * 1024);
        if (block.isEmpty() || backup.write(block) != block.size())
            return false;
    }
    if (!backup.commit())
        return false;
    QFile saved(destination);
    return saved.open(QIODevice::ReadOnly) &&
        saved.setFileTime(original.fileTime(QFileDevice::FileModificationTime), QFileDevice::FileModificationTime);
}

bool regularObject(const QString &path)
{
    const QFileInfo file(path);
    return file.isFile() && !file.isSymLink() && !QFileInfo(file.absolutePath()).isSymLink();
}

bool connected(const WriteTarget &target, const QString &git)
{
    return runGit(target, git, {"fsck", "--full", "--no-dangling", "--no-progress"}).has_value();
}

} // namespace

MaintenanceReview reviewMaintenance(const WriteTarget &target, const QString &git,
                                    const QString &action, qint64 cutoff)
{
    const auto oldestAllowed = QDateTime::currentSecsSinceEpoch() - minimumObjectAgeDays * 86400;
    MaintenanceReview review{action, cutoff ? cutoff : oldestAllowed, {}, {}};
    if (action != "repack" && action != "gc" && action != "prune") {
        review.error = "invalid";
        return review;
    }
    if (target.commonDirectory.isEmpty() || target.standalone) {
        review.error = "unavailable";
        return review;
    }
    const auto worktrees = runGit(target, git, {"worktree", "list", "--porcelain", "-z"});
    if (!worktrees) {
        review.error = "unavailable";
        return review;
    }
    const auto records = worktrees->split('\0');
    if (std::count_if(records.begin(), records.end(), [](const QByteArray &line) {
            return line.startsWith("worktree ");
        }) != 1 || target.commonDirectory != target.gitDirectory) {
        review.error = "worktrees";
        return review;
    }
    const QDir common(target.commonDirectory);
    if (hasWriters(common) || QFileInfo(common.filePath("objects")).isSymLink()) {
        review.error = "busy";
        return review;
    }
    const auto config = runGit(target, git, {"config", "--null", "--list", "--name-only"});
    if (!config) {
        review.error = "unavailable";
        return review;
    }
    for (const auto &key : config->split('\0')) {
        if (key == "gc.recentobjectshook" || key == "extensions.partialclone" ||
            (key.startsWith("remote.") && key.endsWith(".promisor"))) {
            review.error = "busy";
            return review;
        }
    }
    if (action != "prune")
        return review;
    const auto output = review.cutoff <= oldestAllowed
        ? runGit(target, git, {"prune", "--dry-run", "--expire=@" + QString::number(review.cutoff)})
        : std::nullopt;
    if (!output) {
        review.error = "unavailable";
        return review;
    }
    const QRegularExpression entry("^([0-9a-f]{40}|[0-9a-f]{64}) (blob|tree|commit|tag)$");
    for (const auto &line : output->split('\n')) {
        if (line.isEmpty())
            continue;
        const auto match = entry.match(QString::fromLatin1(line));
        const auto oid = match.captured(1);
        if (!match.hasMatch() || review.objects.size() == maximumPruneObjects ||
            !regularObject(common.filePath("objects/" + objectPath(oid)))) {
            review.error = "inventory";
            review.objects.clear();
            return review;
        }
        review.objects << oid;
    }
    review.objects.sort();
    review.objects.removeDuplicates();
    return review;
}

bool matchesMaintenanceReview(const WriteTarget &target, const QString &git, const MaintenanceReview &review)
{
    if (!review.error.isEmpty() || !review.cutoff)
        return false;
    const auto current = reviewMaintenance(target, git, review.action, review.cutoff);
    return current.error.isEmpty() && current.objects == review.objects;
}

void prepareMaintenanceSteps(WritePlan &plan)
{
    const QMap<QString, QString> offline{{"GIT_NO_LAZY_FETCH", "1"}, {"GIT_ALLOW_PROTOCOL", ""}, {"GIT_NO_REPLACE_OBJECTS", "1"}};
    if (plan.maintenance->action == "repack") {
        plan.steps = {{{"repack", "-d", "--no-write-bitmap-index"}, Refs, {}, false, offline}};
    } else {
        // Keep unreachable objects and avoid git gc's configured reflog expiry.
        plan.steps = {
            {{"repack", "-a", "-d", "--no-cruft", "--keep-unreachable", "--no-write-bitmap-index"},
             Refs, {}, false, offline},
            {{"commit-graph", "write", "--reachable"}, Refs, {}, false, offline}
        };
    }
}

PruneOutcome pruneReviewedObjects(const WriteTarget &target, const QString &git,
                                  const MaintenanceReview &review, QString &backupDirectory)
{
    if (review.objects.isEmpty() || !connected(target, git))
        return PruneOutcome::Failed;
    const QDir common(target.commonDirectory);
    if (QFileInfo(common.filePath("localgit-maintenance")).isSymLink() ||
        !common.mkpath("localgit-maintenance"))
        return PruneOutcome::Failed;
    QTemporaryDir backup(common.filePath("localgit-maintenance/prune-XXXXXX"));
    if (!backup.isValid())
        return PruneOutcome::Failed;
    QDir saved(backup.path());
    QMap<QString, QByteArray> checksums;
    for (const auto &oid : review.objects) {
        const auto object = objectPath(oid);
        const auto original = common.filePath("objects/" + object);
        if (!regularObject(original))
            return PruneOutcome::Failed;
        const auto hash = digest(original);
        if (hash.isEmpty() || !saved.mkpath("objects/" + oid.left(2)) ||
            !saveObject(original, saved.filePath("objects/" + object)) ||
            digest(saved.filePath("objects/" + object)) != hash)
            return PruneOutcome::Failed;
        checksums.insert(object, hash);
    }
    QSaveFile manifest(saved.filePath("SHA256SUMS"));
    if (!manifest.open(QIODevice::WriteOnly))
        return PruneOutcome::Failed;
    for (auto it = checksums.cbegin(); it != checksums.cend(); ++it) {
        const auto line = it.value().toHex() + "  objects/" + it.key().toLatin1() + '\n';
        if (manifest.write(line) != line.size())
            return PruneOutcome::Failed;
    }
    if (!manifest.commit() || !matchesMaintenanceReview(target, git, review))
        return PruneOutcome::Failed;

    backup.setAutoRemove(false);
    backupDirectory = saved.dirName();
    QStringList removed;
    for (auto it = checksums.cbegin(); it != checksums.cend(); ++it) {
        const auto original = common.filePath("objects/" + it.key());
        if (!regularObject(original) || digest(original) != it.value() ||
            !QFile::remove(original))
            break;
        removed << it.key();
    }
    if (removed.size() == checksums.size() && !hasWriters(common) && connected(target, git))
        return PruneOutcome::Succeeded;

    bool restored = true;
    for (const auto &path : removed) {
        const auto original = common.filePath("objects/" + path);
        const auto backupFile = saved.filePath("objects/" + path);
        if (!QFileInfo::exists(original) && QFile::copy(backupFile, original)) {
            QFile restoredFile(original);
            restored &= restoredFile.open(QIODevice::ReadOnly) &&
                restoredFile.setFileTime(QFileInfo(backupFile).lastModified(), QFileDevice::FileModificationTime);
        }
        restored &= digest(original) == checksums.value(path);
    }
    return restored && connected(target, git) ? PruneOutcome::Restored : PruneOutcome::RecoveryRequired;
}

} // namespace gitlane
