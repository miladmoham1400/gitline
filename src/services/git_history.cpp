#include "git_history.h"

#include "git_reader_private.h"
#include "git_write_queue.h"
#include "repository_scope.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSet>

#include <cstring>

namespace gitlane {
namespace {

using Commit = std::unique_ptr<git_commit, decltype(&git_commit_free)>;
using Tree = std::unique_ptr<git_tree, decltype(&git_tree_free)>;

Commit commitAt(git_repository *repo, const QString &id)
{
    git_oid oid{};
    git_commit *commit = nullptr;
    if (id.size() == GIT_OID_SHA1_HEXSIZE && git_oid_fromstr(&oid, id.toLatin1().constData()) == 0)
        git_commit_lookup(&commit, repo, &oid);
    return {commit, git_commit_free};
}

Tree treeAt(git_commit *commit)
{
    git_tree *tree = nullptr;
    if (commit)
        git_commit_tree(&tree, commit);
    return {tree, git_tree_free};
}

bool addPath(QSet<QString> &paths, const char *path, uint16_t mode)
{
    if (!path || mode == GIT_FILEMODE_LINK || mode == GIT_FILEMODE_COMMIT)
        return false;
    const QByteArray original(path);
    const auto text = QString::fromUtf8(original);
    if (text.toUtf8() != original)
        return false;
    paths.insert(text);
    return true;
}

bool addChangedPaths(git_repository *repo, git_tree *before, git_tree *after, QSet<QString> &paths)
{
    git_diff *raw = nullptr;
    if (git_diff_tree_to_tree(&raw, repo, before, after, nullptr) != 0)
        return false;
    const std::unique_ptr<git_diff, decltype(&git_diff_free)> diff(raw, git_diff_free);
    for (size_t i = 0; i < git_diff_num_deltas(diff.get()); ++i) {
        const auto *delta = git_diff_get_delta(diff.get(), i);
        for (const auto *file : {&delta->old_file, &delta->new_file})
            if (file->mode && !addPath(paths, file->path, file->mode))
                return false;
    }
    return true;
}

bool cleanTrackedTree(const WriteTarget &target, const QString &executable)
{
    const auto command = boundGitCommand(target, executable, {"--no-replace-objects", "--no-optional-locks",
        "-c", "protocol.allow=never", "status", "--porcelain=v1", "--untracked-files=no", "--ignore-submodules=none"});
    QProcess git;
    git.setWorkingDirectory(command.workingDirectory);
    git.setProcessEnvironment(command.environment);
    git.setStandardErrorFile(QProcess::nullDevice());
    git.start(command.executable, command.arguments);
    if (!git.waitForFinished(5000)) {
        git.kill();
        git.waitForFinished(1000);
        return false;
    }
    return git.exitStatus() == QProcess::NormalExit && git.exitCode() == 0 && git.readAllStandardOutput().isEmpty();
}

bool addResetPaths(git_repository *repo, git_tree *destination, QSet<QString> &paths)
{
    git_index *raw = nullptr;
    if (git_repository_index(&raw, repo) != 0)
        return false;
    const std::unique_ptr<git_index, decltype(&git_index_free)> index(raw, git_index_free);
    if (git_index_read(index.get(), 1) != 0)
        return false;
    for (size_t i = 0; i < git_index_entrycount(index.get()); ++i) {
        const auto *entry = git_index_get_byindex(index.get(), i);
        if (!addPath(paths, entry->path, entry->mode))
            return false;
    }
    return git_tree_walk(destination, GIT_TREEWALK_PRE,
        [](const char *root, const git_tree_entry *entry, void *payload) {
            const auto mode = git_tree_entry_filemode(entry);
            if (mode == GIT_FILEMODE_TREE)
                return 0;
            const QByteArray path = QByteArray(root) + git_tree_entry_name(entry);
            return addPath(*static_cast<QSet<QString> *>(payload), path.constData(), mode) ? 0 : GIT_EUSER;
        }, &paths) == 0;
}

bool fitsRecoveryBudget(const WriteTarget &target, git_repository *repo, const QSet<QString> &paths,
                        std::initializer_list<git_tree *> trees)
{
    if (paths.isEmpty())
        return true;
    git_odb *raw = nullptr;
    if (git_repository_odb(&raw, repo) != 0)
        return false;
    const std::unique_ptr<git_odb, decltype(&git_odb_free)> odb(raw, git_odb_free);
    qint64 budget = RecoverySnapshotLimit - QFileInfo(QDir(target.gitDirectory).filePath("index")).size();
    for (const auto &path : paths) {
        const auto encoded = path.toUtf8();
        QSet<QByteArray> counted;
        for (auto *tree : trees) {
            if (!tree)
                continue;
            git_tree_entry *rawEntry = nullptr;
            const auto error = git_tree_entry_bypath(&rawEntry, tree, encoded.constData());
            if (error == GIT_ENOTFOUND)
                continue;
            if (error != 0)
                return false;
            const std::unique_ptr<git_tree_entry, decltype(&git_tree_entry_free)> entry(rawEntry, git_tree_entry_free);
            const auto oid = git_tree_entry_id(entry.get());
            const QByteArray key = QByteArray::fromStdString(core::detail::oidText(oid));
            if (counted.contains(key))
                continue;
            counted.insert(key);
            size_t bytes = 0;
            git_object_t type = GIT_OBJECT_INVALID;
            if (git_odb_read_header(&bytes, &type, odb.get(), oid) != 0 || type != GIT_OBJECT_BLOB
                || git_tree_entry_filemode(entry.get()) == GIT_FILEMODE_LINK || budget <= 0
                || bytes >= static_cast<size_t>(budget))
                return false;
            budget -= static_cast<qint64>(bytes);
        }
    }
    return true;
}

bool addMergePaths(git_repository *repo, git_commit *head, git_commit *source,
                   git_tree *current, git_tree *destination, QSet<QString> &paths)
{
    git_oidarray bases{};
    if (git_merge_bases(&bases, repo, git_commit_id(head), git_commit_id(source)) != 0)
        return false;
    bool supported = bases.count == 1;
    if (supported) {
        const auto base = commitAt(repo, QString::fromStdString(core::detail::oidText(&bases.ids[0])));
        const auto tree = treeAt(base.get());
        supported = tree && addChangedPaths(repo, tree.get(), current, paths)
            && addChangedPaths(repo, tree.get(), destination, paths);
    }
    git_oidarray_dispose(&bases);
    return supported;
}

} // namespace

bool prepareConflictFinish(const WriteTarget &target, WritePlan &plan)
{
    if (!plan.expectedHead || target.bare)
        return false;
    const auto &request = *plan.conflictFinish;
    const QDir gitDir(target.gitDirectory);
    if (QFileInfo::exists(gitDir.filePath("sequencer")) || QFileInfo::exists(gitDir.filePath("MERGE_AUTOSTASH")))
        return false;

    core::detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (!lib.initialized || git_repository_open(&raw, target.directory.toUtf8().constData()) != 0)
        return false;
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(raw, git_repository_free);
    const auto state = git_repository_state(repo.get());
    if (!((request.operation == "merge" && state == GIT_REPOSITORY_STATE_MERGE)
        || (request.operation == "cherry-pick" && state == GIT_REPOSITORY_STATE_CHERRYPICK)
        || (request.operation == "revert" && state == GIT_REPOSITORY_STATE_REVERT)))
        return false;
    git_index *rawIndex = nullptr;
    if (git_repository_index(&rawIndex, repo.get()) != 0)
        return false;
    const std::unique_ptr<git_index, decltype(&git_index_free)> index(rawIndex, git_index_free);
    if (git_index_read(index.get(), 1) != 0 || (!request.abort && git_index_has_conflicts(index.get())))
        return false;

    unsigned scopes = Head | Index;
    if (!plan.expectedHead->branch.isEmpty()) {
        const auto ref = "refs/heads/" + plan.expectedHead->branch;
        plan.recovery.refs = QStringList{ref};
        plan.recovery.expectedRefs.insert(ref, plan.expectedHead->id);
        scopes |= Refs;
    }
    plan.recovery.historyState = true;
    if (request.abort) {
        const auto current = commitAt(repo.get(), plan.expectedHead->id);
        git_oid original{};
        const auto revision = request.operation == "merge" ? "ORIG_HEAD" : "HEAD";
        if (!current || git_reference_name_to_id(&original, repo.get(), revision) != 0)
            return false;
        const auto orig = commitAt(repo.get(), QString::fromStdString(core::detail::oidText(&original)));
        const auto before = treeAt(current.get());
        const auto after = treeAt(orig.get());
        QSet<QString> paths;
        if (!before || !after || !addResetPaths(repo.get(), before.get(), paths)
            || !addResetPaths(repo.get(), after.get(), paths)
            || !fitsRecoveryBudget(target, repo.get(), paths, {after.get()}))
            return false;
        plan.recovery.paths = paths.values();
        plan.recovery.paths.sort(Qt::CaseSensitive);
        if (!paths.isEmpty())
            scopes |= Worktree;
    }
    plan.steps = {{{"-c", "core.editor=true", "-c", "rerere.enabled=false", "-c", "submodule.recurse=false",
                   "-c", "protocol.allow=never", request.operation, request.abort ? "--abort" : "--continue"},
                   scopes, {}}};
    return true;
}

bool prepareHistoryWrite(const WriteTarget &target, const QString &executable, WritePlan &plan)
{
    if (!plan.history || !plan.expectedHead || target.bare)
        return false;
    const auto &request = *plan.history;
    core::detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (!lib.initialized || git_repository_open(&raw, target.directory.toUtf8().constData()) != 0)
        return false;
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(raw, git_repository_free);
    if (git_repository_state(repo.get()) != GIT_REPOSITORY_STATE_NONE)
        return false;
    git_reference *rawHead = nullptr;
    if (git_repository_head(&rawHead, repo.get()) != 0)
        return false;
    const std::unique_ptr<git_reference, decltype(&git_reference_free)> headRef(rawHead, git_reference_free);
    plan.recovery.refs.clear();
    plan.recovery.expectedRefs.clear();
    if (git_reference_is_branch(headRef.get())) {
        const auto ref = QString::fromUtf8(git_reference_name(headRef.get()));
        plan.recovery.refs << ref;
        plan.recovery.expectedRefs.insert(ref, plan.expectedHead->id);
    }
    const auto head = commitAt(repo.get(), plan.expectedHead->id);
    const auto source = commitAt(repo.get(), request.commit);
    if (!head || !source)
        return false;
    if (!request.sourceRef.isEmpty()) {
        git_oid oid{};
        if (git_reference_name_to_id(&oid, repo.get(), request.sourceRef.toUtf8().constData()) != 0
            || !git_oid_equal(&oid, git_commit_id(source.get())))
            return false;
    }

    QSet<QString> paths;
    const auto current = treeAt(head.get());
    const auto destination = treeAt(source.get());
    Tree mainline(nullptr, git_tree_free);
    if (!current || !destination)
        return false;

    const bool reset = request.action == HistoryAction::ResetSoft || request.action == HistoryAction::ResetMixed
        || request.action == HistoryAction::ResetHard;
    QStringList arguments{"--no-replace-objects", "-c", "rerere.enabled=false", "-c", "merge.renames=false",
        "-c", "merge.directoryRenames=false", "-c", "merge.autostash=false", "-c", "submodule.recurse=false",
        "-c", "protocol.allow=never"};
    unsigned scopes = Head;
    if (!plan.recovery.refs.isEmpty())
        scopes |= Refs;
    if (reset) {
        const bool hard = request.action == HistoryAction::ResetHard;
        const bool soft = request.action == HistoryAction::ResetSoft;
        if (hard && !addResetPaths(repo.get(), destination.get(), paths))
            return false;
        arguments << "reset" << (hard ? "--hard" : soft ? "--soft" : "--mixed") << request.commit << "--";
        if (!soft)
            scopes |= Index;
    } else {
        if (!cleanTrackedTree(target, executable))
            return false;
        if (request.action == HistoryAction::Merge) {
            if (plan.recovery.refs.isEmpty()
                || !addMergePaths(repo.get(), head.get(), source.get(), current.get(), destination.get(), paths))
                return false;
            arguments << "merge" << "--ff" << "--commit" << "--no-squash" << "--no-edit" << "--no-autostash"
                      << "--no-overwrite-ignore" << "--no-rerere-autoupdate" << "--strategy=ort" << "-Xno-renames";
        } else {
            const auto parentCount = git_commit_parentcount(source.get());
            const auto *header = git_commit_raw_header(source.get());
            if (!parentCount && header && std::strstr(header, "\nparent "))
                return false; // The source is at a shallow boundary.
            git_commit *parentRaw = nullptr;
            if (parentCount && git_commit_parent(&parentRaw, source.get(), 0) != 0)
                return false;
            const Commit parent(parentRaw, git_commit_free);
            mainline = treeAt(parent.get());
            if ((parent && !mainline) || !addChangedPaths(repo.get(), mainline.get(), destination.get(), paths))
                return false;
            arguments << (request.action == HistoryAction::CherryPick ? "cherry-pick" : "revert")
                      << "--no-edit" << "--no-rerere-autoupdate" << "--strategy=ort" << "-Xno-renames";
            if (parentCount > 1)
                arguments << "--mainline" << "1";
        }
        arguments << "--" << request.commit;
        scopes |= Index;
    }

    QSet<QString> foldedPaths;
    for (const auto &path : paths)
        foldedPaths.insert(path.toCaseFolded());
    if (foldedPaths.size() != paths.size())
        return false;
    for (const auto &path : foldedPaths) {
        auto slash = path.lastIndexOf('/');
        while (slash >= 0) {
            if (foldedPaths.contains(path.left(slash)))
                return false; // Git can create extra conflict paths for directory/file collisions.
            slash = slash > 0 ? path.lastIndexOf('/', slash - 1) : -1;
        }
    }

    if (!fitsRecoveryBudget(target, repo.get(), paths, request.action == HistoryAction::ResetHard
            ? std::initializer_list<git_tree *>{destination.get()}
            : std::initializer_list<git_tree *>{current.get(), destination.get(), mainline.get()}))
        return false;

    plan.recovery.paths = paths.values();
    plan.recovery.paths.sort(Qt::CaseSensitive);
    plan.recovery.historyState = true;
    if (!paths.isEmpty())
        scopes |= Worktree;
    plan.steps = {{arguments, scopes, {}}};
    return true;
}

} // namespace gitlane
