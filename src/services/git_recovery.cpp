#include "git_recovery.h"

#include "git_reader_private.h"
#include "git_write_queue.h"
#include "repository_scope.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

namespace gitlane {
namespace {


QString journalDirectory(const WriteTarget &target)
{
    if (target.commonDirectory.isEmpty())
        return {};
    const auto parent = QDir(target.commonDirectory).filePath("gitlane");
    const auto directory = QDir(parent).filePath("recovery");
    return QFileInfo(parent).isSymLink() || QFileInfo(directory).isSymLink() ? QString{} : directory;
}

QStringList strings(const QJsonValue &value)
{
    QStringList result;
    for (const auto &item : value.toArray())
        result << item.toString();
    return result;
}

const QStringList historyFiles{"AUTO_MERGE", "CHERRY_PICK_HEAD", "MERGE_HEAD", "MERGE_MODE",
                               "MERGE_MSG", "ORIG_HEAD", "REVERT_HEAD"};

QString historyPath(const WriteTarget &target, const QString &name)
{
    return QDir(target.gitDirectory).filePath(name);
}

QString pathInTree(const WriteTarget &target, const QString &path, bool allowMissingParents = false)
{
    if (path.isEmpty() || QDir::isAbsolutePath(path) || path.contains('\\') || path.contains(':')
        || path.contains(QChar::Null))
        return {};
    QString absolute = target.directory;
    const auto parts = path.split('/');
    for (int i = 0; i < parts.size(); ++i) {
        const auto &part = parts[i];
        if (part.isEmpty() || part == "." || part == ".." || part.endsWith('.') || part.endsWith(' ')
            || part.compare(".git", Qt::CaseInsensitive) == 0)
            return {};
        absolute = QDir(absolute).filePath(part);
        const QFileInfo info(absolute);
        if (info.isSymLink() || (i + 1 < parts.size() && ((!info.isDir() && (!allowMissingParents || info.exists()))
            || QFileInfo(QDir(absolute).filePath(".git")).exists())))
            return {};
    }
    return absolute;
}

QJsonObject fileState(const QString &path, qint64 &budget)
{
    if (path.isEmpty())
        return {};
    const QFileInfo info(path);
    if (info.isSymLink())
        return {};
    if (!info.exists())
        return {{"present", false}};
    if (!info.isFile() || info.size() > budget)
        return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto data = file.read(budget + 1);
    if (file.error() != QFileDevice::NoError || data.size() > budget || data.size() != info.size())
        return {};
    budget -= data.size();
    return {{"present", true}, {"data", QString::fromLatin1(data.toBase64())},
            {"mode", int(info.permissions() & (QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther))}};
}

bool restoreFile(const QString &path, const QJsonObject &value)
{
    if (path.isEmpty() || !value.contains("present"))
        return false;
    if (!value.value("present").toBool())
        return !QFileInfo::exists(path) || QFile::remove(path);
    const auto bytes = QByteArray::fromBase64(value.value("data").toString().toLatin1());
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size()
        && file.setPermissions(QFile::Permissions(value.value("mode").toInt())) && file.commit();
}

const QString rebaseDirectory = QStringLiteral("rebase-merge");

bool validRebaseFile(const QString &name)
{
    static const QRegularExpression allowed(QStringLiteral("^[a-zA-Z0-9_-][a-zA-Z0-9_.-]*$"));
    return allowed.match(name).hasMatch() && !name.endsWith(".lock") && !name.endsWith('.');
}

QJsonObject rebaseSnapshot(const QString &path, qint64 &budget)
{
    const QFileInfo info(path);
    if (info.isSymLink() || (info.exists() && !info.isDir()))
        return {};
    QJsonObject contents;
    if (info.isDir()) {
        const auto files = QDir(path).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        if (files.size() > 100)
            return {};
        for (const auto &file : files) {
            if (!validRebaseFile(file.fileName()) || !file.isFile())
                return {};
            const auto state = fileState(file.absoluteFilePath(), budget);
            if (state.isEmpty() || !state.value("present").toBool())
                return {};
            contents.insert(file.fileName(), state);
        }
    }
    return {{"present", info.isDir()}, {"files", contents}};
}

bool restoreRebase(const QString &path, const QJsonObject &before, const QJsonObject &current, const QJsonObject &expected)
{
    const auto oldFiles = before.value("files").toObject();
    const auto currentFiles = current.value("files").toObject();
    const auto expectedFiles = expected.value("files").toObject();
    QSet<QString> names;
    for (const auto &snapshot : {oldFiles, currentFiles, expectedFiles})
        for (auto it = snapshot.begin(); it != snapshot.end(); ++it)
            names.insert(it.key());
    const QJsonObject missing{{"present", false}};
    const auto file = [&](const QJsonObject &snapshot, const QString &name) {
        return snapshot.contains(name) ? snapshot.value(name).toObject() : missing;
    };
    for (const auto &name : names) {
        const auto seen = file(currentFiles, name);
        if (!validRebaseFile(name) || (seen != file(oldFiles, name) && seen != file(expectedFiles, name)))
            return false;
    }
    qint64 snapshotBudget = RecoverySnapshotLimit;
    if (rebaseSnapshot(path, snapshotBudget) != current)
        return false;
    if (before.value("present").toBool() && !QDir().mkpath(path))
        return false;
    for (const auto &name : names) {
        const auto needed = file(oldFiles, name);
        const auto seen = file(currentFiles, name);
        if (needed == seen)
            continue;
        qint64 budget = RecoverySnapshotLimit;
        const auto destination = QDir(path).filePath(name);
        if (fileState(destination, budget) != seen || !restoreFile(destination, needed))
            return false;
    }
    return before.value("present").toBool() || !QFileInfo::exists(path) || QDir().rmdir(path);
}

using Repository = std::unique_ptr<git_repository, decltype(&git_repository_free)>;

Repository openRepository(const WriteTarget &target)
{
    git_repository *raw = nullptr;
    git_repository_open(&raw, target.directory.toUtf8().constData());
    return Repository(raw, git_repository_free);
}

QString refValue(git_repository *repo, const QString &name)
{
    git_reference *raw = nullptr;
    const int error = git_reference_lookup(&raw, repo, name.toUtf8().constData());
    if (error == GIT_ENOTFOUND)
        return QStringLiteral("");
    if (error != 0)
        return {};
    const std::unique_ptr<git_reference, decltype(&git_reference_free)> ref(raw, git_reference_free);
    if (git_reference_type(ref.get()) != GIT_REFERENCE_DIRECT)
        return {};
    return QString::fromStdString(core::detail::oidText(git_reference_target(ref.get())));
}

bool checkedOutElsewhere(git_repository *repo, const QString &name, const QJsonObject &headFile)
{
    if (!name.startsWith("refs/heads/"))
        return false;
    const auto utf8 = name.toUtf8();
    const auto current = QByteArray::fromBase64(headFile.value("data").toString().toLatin1()).trimmed();
    if (current == "ref: " + utf8)
        return false;
    git_reference *raw = nullptr;
    if (git_reference_lookup(&raw, repo, utf8.constData()) != 0)
        return false;
    const std::unique_ptr<git_reference, decltype(&git_reference_free)> ref(raw, git_reference_free);
    return git_branch_is_checked_out(ref.get()) != 0;
}

QString headCommit(git_repository *repo)
{
    git_oid oid{};
    return git_reference_name_to_id(&oid, repo, "HEAD") == 0
        ? QString::fromStdString(core::detail::oidText(&oid)) : QStringLiteral("");
}

bool validRef(const QString &ref)
{
    int valid = 0;
    return ref.startsWith("refs/") && !ref.startsWith("refs/gitlane/", Qt::CaseInsensitive)
        && !ref.contains(QChar::Null) && git_reference_name_is_valid(&valid, ref.toUtf8().constData()) == 0 && valid;
}

QByteArray fingerprint(const QJsonObject &snapshot)
{
    return snapshot.isEmpty() ? QByteArray{} : QCryptographicHash::hash(
        QJsonDocument(snapshot).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex();
}

bool updateRefs(git_repository *repository, const QJsonObject &from, const QJsonObject &to)
{
    git_transaction *raw = nullptr;
    if (git_transaction_new(&raw, repository) != 0)
        return false;
    const std::unique_ptr<git_transaction, decltype(&git_transaction_free)> transaction(raw, git_transaction_free);
    for (auto it = to.begin(); it != to.end(); ++it) {
        if (from.value(it.key()) == it.value())
            continue;
        const auto name = it.key().toUtf8();
        if (git_transaction_lock_ref(transaction.get(), name.constData()) != 0
            || refValue(repository, it.key()) != from.value(it.key()).toString())
            return false;
        if (it.value().toString().isEmpty()) {
            if (git_transaction_remove(transaction.get(), name.constData()) != 0)
                return false;
        } else {
            git_oid oid{};
            if (git_oid_fromstr(&oid, it.value().toString().toLatin1().constData()) != 0
                || git_transaction_set_target(transaction.get(), name.constData(), &oid, nullptr, "GitLane recovery") != 0)
                return false;
        }
    }
    return git_transaction_commit(transaction.get()) == 0;
}

bool writeIndexBackupTree(git_oid *tree, git_index *index, git_repository *repo)
{
    if (!git_index_has_conflicts(index))
        return git_index_write_tree_to(tree, index, repo) == 0;

    // An unmerged index has multiple entries per path and cannot be written
    // as a checkout tree. Retain its blobs under unique names instead.
    git_treebuilder *raw = nullptr;
    if (git_treebuilder_new(&raw, repo, nullptr) != 0)
        return false;
    const std::unique_ptr<git_treebuilder, decltype(&git_treebuilder_free)> builder(raw, git_treebuilder_free);
    for (std::size_t position = 0; position < git_index_entrycount(index); ++position) {
        const auto *entry = git_index_get_byindex(index, position);
        if (!entry)
            return false;
        // A gitlink identifies a commit owned by the submodule, not this ODB.
        if (entry->mode == GIT_FILEMODE_COMMIT)
            continue;
        const auto name = std::to_string(position);
        if (git_treebuilder_insert(nullptr, builder.get(), name.c_str(), &entry->id,
                                   static_cast<git_filemode_t>(entry->mode)) != 0)
            return false;
    }
    return git_treebuilder_write(tree, builder.get()) == 0;
}

} // namespace

GitRecovery::GitRecovery(const WriteTarget &target) : target_(target) {}

QString GitRecovery::lockPath() const
{
    const auto directory = journalDirectory(target_);
    return !directory.isEmpty() && QDir().mkpath(directory) ? QDir(directory).filePath("writer.lock") : QString{};
}

QString GitRecovery::worktreePath(const QString &relative) const
{
    return pathInTree(target_, relative, true);
}

QJsonObject GitRecovery::capture(unsigned scopes, const QStringList &paths, const QStringList &refs,
                                 bool branchConfig, bool historyState, bool rebaseState) const
{
    core::detail::Libgit2Session lib;
    const auto repo = openRepository(target_);
    if (!repo || !lib.initialized)
        return {};
    if (QFileInfo::exists(QDir(target_.gitDirectory).filePath("HEAD.lock")))
        return {};
    qint64 budget = RecoverySnapshotLimit;
    QJsonObject files;
    const auto head = fileState(QDir(target_.gitDirectory).filePath("HEAD"), budget);
    if (!head.value("present").toBool())
        return {};
    files.insert("HEAD", head);
    if (scopes & Index) {
        QDir directory(target_.gitDirectory);
        if (!directory.entryList({"sharedindex.*"}, QDir::Files | QDir::Hidden).isEmpty()
            || QFileInfo::exists(directory.filePath("index.lock")))
            return {};
        const auto value = fileState(directory.filePath("index"), budget);
        if (value.isEmpty())
            return {};
        files.insert("index", value);
    }
    if (branchConfig) {
        const auto config = QDir(target_.commonDirectory).filePath("config");
        if (QFileInfo::exists(config + ".lock"))
            return {};
        const auto value = fileState(config, budget);
        if (!value.value("present").toBool())
            return {};
        files.insert("config", value);
    }
    if (historyState) {
        for (const auto &name : historyFiles) {
            const auto path = historyPath(target_, name);
            const auto value = fileState(path, budget);
            if (value.isEmpty() || QFileInfo::exists(path + ".lock"))
                return {};
            files.insert(name, value);
        }
    }
    if (rebaseState) {
        const auto value = rebaseSnapshot(historyPath(target_, rebaseDirectory), budget);
        if (value.isEmpty())
            return {};
        files.insert(rebaseDirectory, value);
    }
    for (const auto &name : paths) {
        const auto value = fileState(pathInTree(target_, name, historyState), budget);
        if (value.isEmpty())
            return {};
        files.insert("worktree:" + name, value);
    }
    QJsonObject values;
    for (const auto &name : refs) {
        if (!validRef(name))
            return {};
        const auto value = refValue(repo.get(), name);
        if (value.isNull())
            return {};
        values.insert(name, value);
    }
    const auto commit = headCommit(repo.get());
    if (commit.isEmpty() && git_repository_head_unborn(repo.get()) != 1)
        return {};
    return {{"files", files}, {"refs", values}, {"headCommit", commit}};
}

QString GitRecovery::prepare(const QString &summary, unsigned scopes, const RecoverySpec &spec) const
{
    if (summary.trimmed().isEmpty() || (!(scopes & Worktree) && !spec.paths.isEmpty())
        || ((scopes & Worktree) && (target_.bare || spec.paths.isEmpty()))
        || (bool(scopes & Refs) != !spec.refs.isEmpty())
        || QFileInfo::exists(QDir(target_.gitDirectory).filePath("HEAD.lock")))
        return {};
    const auto before = capture(scopes, spec.paths, spec.refs, spec.branchConfig, spec.historyState, spec.rebaseState);
    if (before.isEmpty())
        return {};
    const auto capturedRefs = before.value("refs").toObject();
    for (auto it = spec.expectedRefs.begin(); it != spec.expectedRefs.end(); ++it)
        if (!capturedRefs.contains(it.key()) || capturedRefs.value(it.key()).toString() != it.value())
            return {};
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    core::detail::Libgit2Session lib;
    const auto repo = openRepository(target_);
    if (!repo)
        return {};
    if (spec.branchConfig) {
        const auto headFile = before.value("files").toObject().value("HEAD").toObject();
        for (const auto &name : spec.refs)
            if (checkedOutElsewhere(repo.get(), name, headFile))
                return {};
    }
    QJsonObject backups;
    int index = 0;
    const auto add = [&](const QString &oid) {
        if (!oid.isEmpty())
            backups.insert(QString("refs/gitlane/backup/%1/%2").arg(id).arg(index++), oid);
    };
    add(before.value("headCommit").toString());
    const auto refs = before.value("refs").toObject();
    for (const auto &oid : refs)
        add(oid.toString());
    if ((scopes & Index) && before.value("files").toObject().value("index").toObject().value("present").toBool()) {
        // The raw index preserves staging metadata. A tree ref separately keeps
        // staged blobs reachable even after a later Git garbage collection.
        git_index *raw = nullptr;
        if (git_repository_index(&raw, repo.get()) != 0)
            return {};
        const std::unique_ptr<git_index, decltype(&git_index_free)> index(raw, git_index_free);
        git_oid tree{};
        if (git_index_read(index.get(), 1) != 0 || !writeIndexBackupTree(&tree, index.get(), repo.get()))
            return {};
        add(QString::fromStdString(core::detail::oidText(&tree)));
    }
    QJsonObject record{{"version", 1}, {"phase", "preparing"}, {"summary", summary},
        {"utc", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}, {"gitDirectory", target_.gitDirectory},
        {"scopes", int(scopes)}, {"branchConfig", spec.branchConfig}, {"historyState", spec.historyState},
        {"rebaseState", spec.rebaseState}, {"paths", QJsonArray::fromStringList(spec.paths)},
        {"refs", QJsonArray::fromStringList(spec.refs)}, {"before", before}, {"backups", backups}};
    if (!save(id, record) || !updateRefs(repo.get(), {}, backups))
        return {};
    for (auto it = backups.begin(); it != backups.end(); ++it)
        if (refValue(repo.get(), it.key()) != it.value().toString())
            return {};
    if (capture(scopes, spec.paths, spec.refs, spec.branchConfig, spec.historyState, spec.rebaseState) != before)
        return {};
    record.insert("phase", "prepared");
    return save(id, record) ? id : QString{};
}

bool GitRecovery::seal(const QString &id) const
{
    auto record = load(id);
    if (record.value("phase") != "prepared")
        return false;
    const auto after = capture(record.value("scopes").toInt(), strings(record.value("paths")), strings(record.value("refs")),
                               record.value("branchConfig").toBool(), record.value("historyState").toBool(), record.value("rebaseState").toBool());
    if (after.isEmpty())
        return false;
    record.insert("after", after);
    record.insert("phase", "completed");
    return save(id, record);
}

QJsonObject GitRecovery::load(const QString &id) const
{
    if (QUuid(id).isNull() || QUuid(id).toString(QUuid::WithoutBraces) != id)
        return {};
    const auto directory = journalDirectory(target_);
    const auto path = QDir(directory).filePath(id + ".json");
    QFile file(path);
    if (directory.isEmpty() || QFileInfo(path).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size() > 5 * RecoverySnapshotLimit)
        return {};
    const auto record = QJsonDocument::fromJson(file.readAll()).object();
    if (record.value("version").toInt() != 1 || record.value("gitDirectory") != target_.gitDirectory)
        return {};
    return record;
}

bool GitRecovery::save(const QString &id, const QJsonObject &record) const
{
    const auto directory = journalDirectory(target_);
    const auto path = QDir(directory).filePath(id + ".json");
    if (directory.isEmpty() || QFileInfo(path).isSymLink())
        return false;
    QSaveFile file(path);
    const bool created = !QFileInfo::exists(path);
    const auto data = QJsonDocument(record).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && (!created || file.setPermissions(QFile::ReadOwner | QFile::WriteOwner))
        && file.write(data) == data.size() && file.commit();
}

QStringList GitRecovery::entries() const
{
    QStringList ids;
    const auto directory = journalDirectory(target_);
    if (directory.isEmpty())
        return ids;
    const auto files = QDir(directory).entryList({"*.json"}, QDir::Files, QDir::Time);
    for (const auto &file : files) {
        const auto id = file.chopped(5);
        if (!load(id).isEmpty())
            ids << id;
    }
    return ids;
}

RecoveryPreview GitRecovery::inspect(const QString &id) const
{
    const auto record = load(id);
    if (record.isEmpty())
        return {};
    RecoveryPreview result{id, record.value("summary").toString(), record.value("phase").toString(), {},
                           strings(record.value("paths")), strings(record.value("refs"))};
    if (result.phase == "prepared")
        result.observedState = fingerprint(capture(record.value("scopes").toInt(), result.paths, result.refs,
                                                     record.value("branchConfig").toBool(), record.value("historyState").toBool(), record.value("rebaseState").toBool()));
    return result;
}

bool GitRecovery::restore(const QString &id, const QByteArray &observedState, unsigned &affected) const
{
    auto record = load(id);
    const auto phase = record.value("phase").toString();
    if (phase != "completed" && phase != "prepared" && phase != "restoring")
        return false;
    const unsigned scopes = record.value("scopes").toInt();
    if (!scopes || (scopes & ~All))
        return false;
    const auto lockToken = QByteArray("GitLane recovery ") + id.toLatin1() + '\n';
    const bool historyState = record.value("historyState").toBool();
    if (phase == "restoring") {
        QStringList lockFiles{"HEAD", "index", "config"};
        if (historyState)
            lockFiles += historyFiles;
        for (const auto &name : lockFiles) {
            const auto path = QDir(name == "config" ? target_.commonDirectory : target_.gitDirectory)
                .filePath(name + ".lock");
            QFile lock(path);
            if (!QFileInfo(path).isSymLink() && lock.open(QIODevice::ReadOnly)
                && lock.read(lockToken.size() + 1) == lockToken) {
                lock.close();
                if (!lock.remove())
                    return false;
            }
        }
    }
    const auto paths = strings(record.value("paths"));
    const auto refs = strings(record.value("refs"));
    const auto before = record.value("before").toObject();
    auto expected = record.value("after").toObject();
    const auto current = capture(scopes, paths, refs, record.value("branchConfig").toBool(), record.value("historyState").toBool(), record.value("rebaseState").toBool());
    if (current.isEmpty() || before.isEmpty())
        return false;
    if (phase == "prepared") {
        if (observedState.isEmpty() || observedState != fingerprint(current))
            return false;
        expected = current;
    } else if (phase == "completed" && current != expected) {
        return false;
    }

    const auto oldFiles = before.value("files").toObject();
    const auto newFiles = current.value("files").toObject();
    const auto expectedFiles = expected.value("files").toObject();
    const auto oldRefs = before.value("refs").toObject();
    const auto newRefs = current.value("refs").toObject();
    const auto expectedRefs = expected.value("refs").toObject();
    if (oldFiles.keys() != newFiles.keys() || expectedFiles.keys() != newFiles.keys()
        || oldRefs.keys() != newRefs.keys() || expectedRefs.keys() != newRefs.keys())
        return false;
    for (auto it = newFiles.begin(); it != newFiles.end(); ++it)
        if ((it.key() != rebaseDirectory && it.value() != oldFiles.value(it.key()) && it.value() != expectedFiles.value(it.key()))
            || (it.key() == "HEAD" && !(scopes & Head) && it.value() != oldFiles.value(it.key())))
            return false;
    for (auto it = newRefs.begin(); it != newRefs.end(); ++it)
        if (it.value() != oldRefs.value(it.key()) && it.value() != expectedRefs.value(it.key()))
            return false;
    if (current.value("headCommit") != before.value("headCommit")
        && current.value("headCommit") != expected.value("headCommit")) {
        const auto headFile = newFiles.value("HEAD").toObject();
        const auto rawHead = QByteArray::fromBase64(headFile.value("data").toString().toLatin1()).trimmed();
        // An interrupted rename undo may have restored symbolic HEAD before its
        // old branch is recreated. The ref itself already passed the prior-state check.
        const auto pointed = QString::fromUtf8(rawHead.mid(5));
        if (phase != "restoring" || !current.value("headCommit").toString().isEmpty()
            || !rawHead.startsWith("ref: ") || !newRefs.contains(pointed)
            || !newRefs.value(pointed).toString().isEmpty())
            return false;
    }

    core::detail::Libgit2Session lib;
    const auto repo = openRepository(target_);
    if (!repo)
        return false;
    const auto activeHead = newFiles.value("HEAD").toObject();
    for (auto it = oldRefs.begin(); it != oldRefs.end(); ++it)
        if (it.value() != newRefs.value(it.key()) && checkedOutElsewhere(repo.get(), it.key(), activeHead))
            return false;
    const auto backups = record.value("backups").toObject();
    for (auto it = backups.begin(); it != backups.end(); ++it)
        if (!it.key().startsWith("refs/gitlane/backup/" + id + '/')
            || refValue(repo.get(), it.key()) != it.value().toString())
            return false;

    record.insert("after", expected);
    record.insert("phase", "restoring");
    if (!save(id, record))
        return false;
    for (auto it = oldFiles.begin(); it != oldFiles.end(); ++it) {
        if (it.value() == newFiles.value(it.key()))
            continue;
        if (it.key() == rebaseDirectory) {
            affected |= Head;
            if (!restoreRebase(historyPath(target_, rebaseDirectory), it.value().toObject(),
                               newFiles.value(it.key()).toObject(), expectedFiles.value(it.key()).toObject()))
                return false;
            continue;
        }
        const bool worktree = it.key().startsWith("worktree:");
        const auto destination = worktree ? pathInTree(target_, it.key().mid(9), historyState)
                                          : QDir(it.key() == "config" ? target_.commonDirectory : target_.gitDirectory).filePath(it.key());
        QFile nativeLock(destination + ".lock");
        if (!worktree) {
            if (!nativeLock.open(QIODevice::WriteOnly | QIODevice::NewOnly))
                return false;
            if (nativeLock.write(lockToken) != lockToken.size() || !nativeLock.flush()) {
                nativeLock.remove();
                return false;
            }
        }
        qint64 budget = RecoverySnapshotLimit;
        const bool unchanged = fileState(destination, budget) == newFiles.value(it.key()).toObject();
        if (unchanged)
            affected |= worktree ? Worktree : it.key() == "config" ? Refs : it.key() == "index" ? Index : Head;
        const bool makeParent = worktree && historyState && it.value().toObject().value("present").toBool();
        const bool saved = unchanged && (!makeParent || QDir().mkpath(QFileInfo(destination).absolutePath()))
            && restoreFile(destination, it.value().toObject());
        if (!worktree) {
            nativeLock.close();
            nativeLock.remove();
        }
        if (!saved)
            return false;
    }
    if (oldRefs != newRefs) {
        affected |= Refs;
        if (!updateRefs(repo.get(), newRefs, oldRefs))
            return false;
    }
    if (capture(scopes, paths, refs, record.value("branchConfig").toBool(), historyState, record.value("rebaseState").toBool()) != before)
        return false;
    record.insert("phase", "undone");
    return save(id, record);
}

} // namespace gitlane
