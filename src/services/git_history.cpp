#include "git_history.h"

#include "git_reader_private.h"
#include "git_write_queue.h"
#include "repository_scope.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QRegularExpression>

#include <algorithm>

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

constexpr int rebaseCommitLimit = 128;
constexpr int rebaseTodoLimit = 16 * 1024;
constexpr int rebaseMessageLimit = 2048;

QString oidString(const git_oid *oid)
{
    return QString::fromStdString(core::detail::oidText(oid));
}

bool readRebaseRange(git_repository *repo, const QString &head, const QString &onto,
                     RebasePreview &preview, QSet<QString> *paths = nullptr, const WriteTarget *target = nullptr)
{
    const auto tip = commitAt(repo, head);
    const auto upstream = commitAt(repo, onto);
    if (!tip || !upstream)
        return false;
    git_oidarray common{};
    if (git_merge_bases(&common, repo, git_commit_id(tip.get()), git_commit_id(upstream.get())) != 0)
        return false;
    const auto base = common.count == 1 ? oidString(&common.ids[0]) : QString{};
    git_oidarray_dispose(&common);
    if (base.isEmpty())
        return false;
    preview.base = base;
    if (paths) {
        const auto tipTree = treeAt(tip.get());
        const auto ontoTree = treeAt(upstream.get());
        if (!tipTree || !ontoTree || !addChangedPaths(repo, tipTree.get(), ontoTree.get(), *paths)
            || !fitsRecoveryBudget(*target, repo, *paths, {tipTree.get(), ontoTree.get()}))
            return false;
    }

    auto commit = commitAt(repo, head);
    while (commit && oidString(git_commit_id(commit.get())) != base) {
        if (git_commit_parentcount(commit.get()) != 1 || preview.commits.size() >= rebaseCommitLimit)
            return false;
        git_commit *parentRaw = nullptr;
        if (git_commit_parent(&parentRaw, commit.get(), 0) != 0)
            return false;
        Commit parent(parentRaw, git_commit_free);
        if (paths) {
            const auto older = treeAt(parent.get());
            const auto newer = treeAt(commit.get());
            QSet<QString> step;
            if (!older || !newer || !addChangedPaths(repo, older.get(), newer.get(), step)
                || !fitsRecoveryBudget(*target, repo, step, {older.get(), newer.get()}))
                return false;
            paths->unite(step);
        }
        preview.commits.append(RebaseCommit{oidString(git_commit_id(commit.get())),
            QString::fromUtf8(git_commit_summary(commit.get())).left(200),
            QString::fromUtf8(git_commit_message(commit.get())).left(rebaseMessageLimit)});
        commit = std::move(parent);
    }
    std::reverse(preview.commits.begin(), preview.commits.end());
    return bool(commit);
}

RebasePreview inspectRebase(git_repository *repo, const QString &upstream)
{
    RebasePreview preview;
    preview.upstream = upstream;
    preview.error = QObject::tr("Choose a local or remote upstream and a checked-out local branch.");
    if ((!upstream.startsWith("refs/heads/") && !upstream.startsWith("refs/remotes/"))
        || upstream.contains(QChar::Null) || git_repository_state(repo) != GIT_REPOSITORY_STATE_NONE)
        return preview;
    git_reference *ref = nullptr;
    if (git_repository_head(&ref, repo) != 0)
        return preview;
    const std::unique_ptr<git_reference, decltype(&git_reference_free)> head(ref, git_reference_free);
    git_oid onto{};
    if (!git_reference_is_branch(head.get())
        || git_reference_name_to_id(&onto, repo, upstream.toUtf8().constData()) != 0
        || upstream == QString::fromUtf8(git_reference_name(head.get())))
        return preview;
    preview.branch = QString::fromUtf8(git_reference_shorthand(head.get()));
    preview.head = oidString(git_reference_target(head.get()));
    preview.onto = oidString(&onto);
    if (!readRebaseRange(repo, preview.head, preview.onto, preview)) {
        preview.commits.clear();
        preview.error = QObject::tr("Rebase requires a single common base and a linear history of up to 128 commits.");
        return preview;
    }
    preview.error.clear();
    return preview;
}

QByteArray shellArgument(const QString &command)
{
    auto bytes = command.toUtf8();
    bytes.replace("'", "'\"'\"'");
    return "'" + bytes + "'";
}

QByteArray rewordPrefix() { return "exec printf '%b' '"; }

QByteArray rewordSuffix(const QString &git)
{
    return "' | " + shellArgument(QDir::fromNativeSeparators(git))
        + " -c protocol.allow=never commit --amend --allow-empty --cleanup=verbatim -F -";
}

QByteArray todoFor(const RebaseRequest &request, const RebasePreview &preview, const QString &executable)
{
    if (request.items.size() != preview.commits.size() || executable.contains('\n') || executable.contains('\r'))
        return {};
    QSet<QString> remaining;
    for (const auto &commit : preview.commits)
        remaining.insert(commit.id);
    QByteArray todo;
    for (const auto &item : request.items) {
        const auto &action = item.action;
        if (!remaining.remove(item.id) || (action != "pick" && action != "reword" && action != "squash" && action != "fixup")
            || (todo.isEmpty() && (action == "squash" || action == "fixup")))
            return {};
        todo += (action == "reword" ? QByteArray("pick") : action.toLatin1()) + ' ' + item.id.toLatin1() + '\n';
        if (action == "reword") {
            auto message = item.message.toUtf8();
            if (message.trimmed().isEmpty() || message.contains('\0') || message.size() > rebaseMessageLimit)
                return {};
            message.replace("\r\n", "\n");
            if (!message.endsWith('\n'))
                message += '\n';
            todo += rewordPrefix();
            for (const unsigned char byte : message)
                todo += "\\0" + QByteArray::number(byte, 8).rightJustified(3, '0');
            todo += rewordSuffix(executable) + '\n';
        }
        if (todo.size() > rebaseTodoLimit)
            return {};
    }
    return todo;
}

bool safeRebasePaths(const QSet<QString> &paths)
{
    QSet<QString> folded;
    for (const auto &path : paths)
        folded.insert(path.toCaseFolded());
    if (folded.size() != paths.size())
        return false;
    for (const auto &path : folded)
        for (auto slash = path.lastIndexOf('/'); slash > 0; slash = path.lastIndexOf('/', slash - 1))
            if (folded.contains(path.left(slash)))
                return false;
    return true;
}

QStringList rebaseArguments()
{
    return {"--no-replace-objects", "-c", "protocol.allow=never", "-c", "rerere.enabled=false",
        "-c", "merge.renames=false", "-c", "merge.directoryRenames=false", "-c", "submodule.recurse=false",
        "-c", "rebase.abbreviateCommands=false", "-c", "rebase.missingCommitsCheck=error", "rebase"};
}

void protectRebase(WritePlan &plan, const QString &branch, const QString &tip,
                   const QSet<QString> &paths, WriteStep step)
{
    plan.recovery.paths = paths.values();
    plan.recovery.paths.sort(Qt::CaseSensitive);
    plan.recovery.refs = QStringList{branch};
    plan.recovery.expectedRefs = {{branch, tip}};
    plan.recovery.historyState = true;
    plan.recovery.rebaseState = true;
    step.scopes = Head | Refs | Index | (paths.isEmpty() ? 0u : Worktree);
    step.environment.insert("GIT_EDITOR", "true");
    plan.steps = {step};
}

QByteArray rebaseFile(const QDir &state, const QString &name)
{
    const auto path = state.filePath(name);
    QFile file(path);
    if (QFileInfo(path).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size() > 2 * rebaseTodoLimit)
        return {};
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return {};
    return bytes.isEmpty() ? QByteArray("") : bytes;
}

bool safeRemainingTodo(const QByteArray &todo, const RebasePreview &preview, const QString &git)
{
    static const QRegularExpression octal(QStringLiteral("^(?:\\\\0[0-3][0-7]{2})+$"));
    const auto prefix = rewordPrefix();
    const auto suffix = rewordSuffix(git);
    for (auto line : todo.split('\n')) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (line.startsWith(prefix) && line.endsWith(suffix)) {
            const auto encoded = line.mid(prefix.size(), line.size() - prefix.size() - suffix.size());
            if (!octal.match(QString::fromLatin1(encoded)).hasMatch())
                return false;
            continue;
        }
        const auto pieces = line.simplified().split(' ');
        if (pieces.size() < 2 || (pieces[0] != "pick" && pieces[0] != "reword" && pieces[0] != "squash" && pieces[0] != "fixup"))
            return false;
        const auto id = QString::fromLatin1(pieces[1]);
        if (id.size() < 4 || std::count_if(preview.commits.cbegin(), preview.commits.cend(),
            [&](const RebaseCommit &commit) { return commit.id.startsWith(id); }) != 1)
            return false;
    }
    return true;
}

bool prepareRebaseFinish(const WriteTarget &target, const QString &executable, git_repository *repo, WritePlan &plan)
{
    const QDir state(QDir(target.gitDirectory).filePath("rebase-merge"));
    if (!state.exists() || QFileInfo(state.absolutePath()).isSymLink()
        || QFileInfo::exists(state.filePath("autostash")) || QFileInfo::exists(state.filePath("update-refs"))
        || QFileInfo::exists(state.filePath("rewritten")))
        return false;
    const auto branch = QString::fromUtf8(rebaseFile(state, "head-name").trimmed());
    const auto tip = QString::fromLatin1(rebaseFile(state, "orig-head").trimmed());
    const auto onto = QString::fromLatin1(rebaseFile(state, "onto").trimmed());
    if (!branch.startsWith("refs/heads/"))
        return false;
    git_oid ref{};
    if (git_reference_name_to_id(&ref, repo, branch.toUtf8().constData()) != 0 || oidString(&ref) != tip)
        return false;
    QSet<QString> paths;
    RebasePreview preview;
    if (!readRebaseRange(repo, tip, onto, preview, &paths, &target) || !safeRebasePaths(paths))
        return false;
    if (!plan.conflictFinish->abort) {
        const auto todo = rebaseFile(state, "git-rebase-todo");
        if (todo.isNull() || !safeRemainingTodo(todo, preview, executable))
            return false;
    }
    auto arguments = rebaseArguments();
    arguments << (plan.conflictFinish->abort ? "--abort" : "--continue");
    protectRebase(plan, branch, tip, paths, {arguments, 0, {}});
    return true;
}

} // namespace

bool prepareFastForward(const WriteTarget &target, WritePlan &plan)
{
    if (!plan.expectedHead || plan.expectedHead->branch.isEmpty() || target.bare || plan.steps.size() != 2)
        return false;
    core::detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (!lib.initialized || git_repository_open(&raw, target.directory.toUtf8().constData()) != 0)
        return false;
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(raw, git_repository_free);
    git_oid fetched{};
    if (git_repository_state(repo.get()) != GIT_REPOSITORY_STATE_NONE
        || git_reference_name_to_id(&fetched, repo.get(), plan.pullTrackingRef.toUtf8().constData()) != 0)
        return false;
    const auto tip = commitAt(repo.get(), plan.expectedHead->id);
    const auto source = commitAt(repo.get(), oidString(&fetched));
    if (!tip || !source)
        return false;
    const auto beforeId = git_commit_id(tip.get());
    const auto afterId = git_commit_id(source.get());
    QSet<QString> paths;
    if (!git_oid_equal(beforeId, afterId) && git_graph_descendant_of(repo.get(), beforeId, afterId) != 1) {
        const auto beforeTree = treeAt(tip.get());
        const auto afterTree = treeAt(source.get());
        if (git_graph_descendant_of(repo.get(), afterId, beforeId) != 1 || !beforeTree || !afterTree
            || !addChangedPaths(repo.get(), beforeTree.get(), afterTree.get(), paths) || !safeRebasePaths(paths)
            || !fitsRecoveryBudget(target, repo.get(), paths, {afterTree.get()}))
            return false;
    }
    const auto ref = "refs/heads/" + plan.expectedHead->branch;
    plan.recovery.refs = QStringList{ref};
    plan.recovery.expectedRefs = {{ref, plan.expectedHead->id}};
    plan.recovery.paths = paths.values();
    plan.recovery.paths.sort(Qt::CaseSensitive);
    plan.recovery.historyState = true;
    const unsigned scopes = Head | Refs | Index | (paths.isEmpty() ? 0u : Worktree);
    plan.steps[1] = {{"--no-replace-objects", "-c", "protocol.allow=never", "-c", "submodule.recurse=false",
        "merge", "--ff-only", "--no-overwrite-ignore", "--no-autostash", "--no-squash", "--", oidString(&fetched)},
        scopes, {}};
    return true;
}

RebasePrediction predictRebase(const WriteTarget &target, const RebasePreview &preview, const QStringList &order)
{
    const RebasePrediction unavailable{QStringLiteral("unavailable"), {}, {}};
    if (!preview.error.isEmpty() || order.size() != preview.commits.size())
        return unavailable;

    QSet<QString> remaining;
    for (const auto &step : preview.commits)
        remaining.insert(step.id);
    for (const auto &id : order) {
        if (!remaining.remove(id))
            return unavailable;
    }
    if (order.isEmpty())
        return {QStringLiteral("clean"), {}, {}};

    core::detail::Libgit2Session lib;
    if (!lib.initialized || target.commonDirectory.isEmpty())
        return unavailable;
    QTemporaryDir directory(QDir::temp().filePath(QStringLiteral("gitlane-rebase-XXXXXX")));
    if (!directory.isValid())
        return unavailable;
    git_repository *raw = nullptr;
    git_repository_init_options init = GIT_REPOSITORY_INIT_OPTIONS_INIT;
    init.flags = GIT_REPOSITORY_INIT_BARE | GIT_REPOSITORY_INIT_NO_REINIT;
    if (git_repository_init_ext(&raw, directory.path().toUtf8().constData(), &init) != 0)
        return unavailable;
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> sandbox(raw, git_repository_free);
    git_odb *rawOdb = nullptr;
    if (git_repository_odb(&rawOdb, sandbox.get()) != 0)
        return unavailable;
    const std::unique_ptr<git_odb, decltype(&git_odb_free)> odb(rawOdb, git_odb_free);
    const auto objects = QDir(target.commonDirectory).filePath("objects").toUtf8();
    if (git_odb_add_disk_alternate(odb.get(), objects.constData()) != 0)
        return unavailable;

    auto parent = commitAt(sandbox.get(), preview.onto);
    git_merge_options options = GIT_MERGE_OPTIONS_INIT;
    options.flags &= ~GIT_MERGE_FIND_RENAMES;
    for (const auto &id : order) {
        const auto commit = commitAt(sandbox.get(), id);
        git_index *rawIndex = nullptr;
        if (!parent || !commit || git_cherrypick_commit(&rawIndex, sandbox.get(), commit.get(), parent.get(), 0, &options) != 0)
            return unavailable;
        const std::unique_ptr<git_index, decltype(&git_index_free)> index(rawIndex, git_index_free);
        if (git_index_has_conflicts(index.get())) {
            QSet<QString> paths;
            for (size_t i = 0; i < git_index_entrycount(index.get()); ++i) {
                const auto *entry = git_index_get_byindex(index.get(), i);
                if (git_index_entry_stage(entry) != 0)
                    paths.insert(QString::fromUtf8(entry->path));
                if (paths.size() >= 200)
                    break;
            }
            auto sorted = paths.values();
            sorted.sort(Qt::CaseSensitive);
            return {QStringLiteral("conflict"), id, sorted};
        }
        git_oid treeId{};
        git_tree *rawTree = nullptr;
        if (git_index_write_tree_to(&treeId, index.get(), sandbox.get()) != 0 ||
            git_tree_lookup(&rawTree, sandbox.get(), &treeId) != 0)
            return unavailable;
        const Tree tree(rawTree, git_tree_free);
        const git_commit *parents[] = {parent.get()};
        git_oid next{};
        const auto *author = git_commit_author(commit.get());
        if (git_commit_create(&next, sandbox.get(), nullptr, author, author, nullptr, "GitLane rebase preview",
                              tree.get(), 1, parents) != 0)
            return unavailable;
        git_commit *nextCommit = nullptr;
        if (git_commit_lookup(&nextCommit, sandbox.get(), &next) != 0)
            return unavailable;
        parent.reset(nextCommit);
    }
    return {QStringLiteral("clean"), {}, {}};
}

RebasePreview readRebasePreview(const WriteTarget &target, const QString &upstream)
{
    core::detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (!target.bare && lib.initialized && git_repository_open(&raw, target.directory.toUtf8().constData()) == 0) {
        const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(raw, git_repository_free);
        auto preview = inspectRebase(repo.get(), upstream);
        if (preview.error.isEmpty()) {
            QStringList order;
            for (const auto &commit : preview.commits)
                order << commit.id;
            preview.prediction = predictRebase(target, preview, order);
        }
        return preview;
    }
    RebasePreview failed;
    failed.error = QObject::tr("The repository is unavailable for rebase.");
    return failed;
}

bool prepareRebaseWrite(const WriteTarget &target, const QString &executable, WritePlan &plan)
{
    if (!plan.rebase || !plan.expectedHead || target.bare)
        return false;
    core::detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (!lib.initialized || git_repository_open(&raw, target.directory.toUtf8().constData()) != 0)
        return false;
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(raw, git_repository_free);
    const auto &request = *plan.rebase;
    const auto preview = inspectRebase(repo.get(), request.upstream);
    if (!preview.error.isEmpty() || preview.head != plan.expectedHead->id || preview.branch != plan.expectedHead->branch
        || preview.onto != request.onto || preview.base != request.base || !cleanTrackedTree(target, executable))
        return false;
    RebasePreview checked;
    QSet<QString> paths;
    if (!readRebaseRange(repo.get(), preview.head, preview.onto, checked, &paths, &target) || !safeRebasePaths(paths))
        return false;

    auto arguments = rebaseArguments();
    arguments << "--merge" << "--no-rebase-merges" << "--no-update-refs" << "--no-autostash" << "--no-fork-point"
              << "--no-autosquash" << "--reapply-cherry-picks" << "--empty=keep" << "-Xno-renames";
    QMap<QString, QString> environment{{"GIT_SEQUENCE_EDITOR", "true"}};
    if (request.interactive) {
        const auto todo = todoFor(request, preview, executable);
        if (todo.isEmpty())
            return false;
        arguments << "--interactive" << "--force-rebase";
        environment["GIT_SEQUENCE_EDITOR"] = QString::fromUtf8(shellArgument(QDir::fromNativeSeparators(
            QCoreApplication::applicationFilePath())) + " --gitlane-sequence-editor");
        environment["GITLANE_REBASE_TODO"] = QString::fromLatin1(todo.toBase64());
    }
    arguments << "--onto" << preview.onto << preview.base;
    protectRebase(plan, "refs/heads/" + preview.branch, preview.head, paths, {arguments, 0, {}, false, environment});
    return true;
}

int writeRebaseSequence(const QString &todoPath)
{
    const QFileInfo target(todoPath);
    const auto todo = QByteArray::fromBase64(qgetenv("GITLANE_REBASE_TODO"));
    if (target.fileName() != "git-rebase-todo" || target.isSymLink() || !target.isFile()
        || todo.isEmpty() || todo.size() > rebaseTodoLimit || todo.contains('\0'))
        return 1;
    QSaveFile file(target.absoluteFilePath());
    return file.open(QIODevice::WriteOnly) && file.write(todo) == todo.size() && file.commit() ? 0 : 1;
}

bool prepareConflictFinish(const WriteTarget &target, const QString &executable, WritePlan &plan)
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
    if (request.operation == "rebase") {
        if (state != GIT_REPOSITORY_STATE_REBASE_MERGE && state != GIT_REPOSITORY_STATE_REBASE_INTERACTIVE)
            return false;
        if (!request.abort) {
            git_index *rawIndex = nullptr;
            if (git_repository_index(&rawIndex, repo.get()) != 0)
                return false;
            const std::unique_ptr<git_index, decltype(&git_index_free)> index(rawIndex, git_index_free);
            if (git_index_read(index.get(), 1) != 0 || git_index_has_conflicts(index.get()))
                return false;
        }
        return prepareRebaseFinish(target, executable, repo.get(), plan);
    }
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
