#include "git_repository_tools.h"

#include "git_reader.h"
#include "git_reader_private.h"
#include "git_write_queue.h"
#include "repository_scope.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <algorithm>

namespace gitlane {
namespace {

using Repository = std::unique_ptr<git_repository, decltype(&git_repository_free)>;

Repository openRepository(const WriteTarget &target)
{
    git_repository *raw = nullptr;
    git_repository_open(&raw, target.directory.toUtf8().constData());
    return {raw, git_repository_free};
}

QString oid(const git_oid *id)
{
    return QString::fromStdString(core::detail::oidText(id));
}

std::optional<QByteArray> readGit(const WriteTarget &target, const QString &executable, const QStringList &arguments)
{
    if (executable.isEmpty())
        return std::nullopt;
    const auto command = boundGitCommand(target, executable,
        QStringList{"--no-optional-locks", "-c", "protocol.allow=never"} + arguments);
    QProcess process;
    process.setWorkingDirectory(command.workingDirectory);
    process.setProcessEnvironment(command.environment);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(command.executable, command.arguments);
    process.closeWriteChannel();
    if (!process.waitForFinished(6000)) {
        process.kill();
        process.waitForFinished(1000);
        return std::nullopt;
    }
    const auto output = process.readAllStandardOutput();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 || output.size() > 8 * 1024 * 1024)
        return std::nullopt;
    return output;
}

struct Stash
{
    QString selector;
    QString id;
    QString message;
};

QList<Stash> stashes(git_repository *repo)
{
    QList<Stash> list;
    git_stash_foreach(repo, [](size_t index, const char *description, const git_oid *id, void *payload) {
        static_cast<QList<Stash> *>(payload)->append(Stash{QString("stash@{%1}").arg(qulonglong(index)),
            oid(id), QString::fromUtf8(description)});
        return 0;
    }, &list);
    return list;
}

QVariantList worktrees(const WriteTarget &target, const QString &git)
{
    QVariantList list;
    const auto output = readGit(target, git, {"worktree", "list", "--porcelain", "-z"});
    if (!output)
        return list;
    QVariantMap row;
    for (const auto &line : output->split('\0')) {
        const auto separator = line.indexOf(' ');
        const auto key = separator < 0 ? line : line.left(separator);
        const auto value = separator < 0 ? QString{} : QString::fromUtf8(line.mid(separator + 1));
        if (key == "worktree") {
            if (!row.isEmpty())
                list << row;
            row = {{"path", value}, {"current", QDir::cleanPath(value) == QDir::cleanPath(target.directory)},
                   {"primary", list.isEmpty()}, {"available", QFileInfo(value).isDir()}};
        } else if (key == "HEAD") {
            row["head"] = value;
        } else if (key == "branch") {
            row["branch"] = value.mid(11);
        } else if (key == "locked" || key == "detached" || key == "bare" || key == "prunable") {
            row[QString::fromLatin1(key)] = true;
        }
    }
    if (!row.isEmpty())
        list << row;
    return list;
}

QVariantList modules(git_repository *repo, const WriteTarget &target)
{
    QVariantList list;
    struct Data {
        git_repository *repo;
        const WriteTarget &target;
        QVariantList &list;
    } data{repo, target, list};
    git_submodule_foreach(repo, [](git_submodule *module, const char *name, void *payload) {
        const auto &data = *static_cast<Data *>(payload);
        const auto relative = QString::fromUtf8(git_submodule_path(module));
        const auto path = GitRecovery(data.target).worktreePath(relative);
        if (path.isEmpty())
            return 0;
        unsigned flags = 0;
        const bool available = git_submodule_status(&flags, data.repo, name, GIT_SUBMODULE_IGNORE_NONE) == 0;
        const auto commit = oid(git_submodule_index_id(module));
        data.list << QVariantMap{{"name", QString::fromUtf8(name)}, {"path", relative}, {"directory", path},
            {"recorded", commit}, {"head", oid(git_submodule_wd_id(module))},
            {"initialized", QFileInfo::exists(QDir(path).filePath(".git"))},
            {"dirty", bool(GIT_SUBMODULE_STATUS_IS_WD_DIRTY(flags))},
            {"available", available && !commit.isEmpty()}};
        return 0;
    }, &data);
    return list;
}

bool includePaths(const std::optional<QByteArray> &raw, QSet<QString> &paths)
{
    if (!raw)
        return false;
    for (const auto &bytes : raw->split('\0')) {
        if (bytes.isEmpty())
            continue;
        const auto path = QString::fromUtf8(bytes);
        if (path.toUtf8() != bytes)
            return false;
        paths.insert(path);
    }
    return true;
}

bool safePaths(const WriteTarget &target, const QSet<QString> &paths)
{
    QSet<QString> folded;
    for (const auto &path : paths) {
        const auto absolute = GitRecovery(target).worktreePath(path);
        if (absolute.isEmpty() || QFileInfo(absolute).isDir())
            return false;
        folded.insert(path.toCaseFolded());
    }
    if (folded.size() != paths.size())
        return false;
    for (const auto &path : folded)
        for (auto slash = path.lastIndexOf('/'); slash > 0; slash = path.lastIndexOf('/', slash - 1))
            if (folded.contains(path.left(slash)))
                return false;
    return true;
}

bool fitsObjects(git_repository *repo, const WriteTarget &target, const QString &git,
                 const QStringList &trees, const QSet<QString> &paths)
{
    if (paths.isEmpty())
        return true;
    git_odb *raw = nullptr;
    if (git_repository_odb(&raw, repo) != 0)
        return false;
    const std::unique_ptr<git_odb, decltype(&git_odb_free)> odb(raw, git_odb_free);
    qint64 budget = RecoverySnapshotLimit - QFileInfo(QDir(target.gitDirectory).filePath("index")).size();
    QSet<QByteArray> counted;
    for (const auto &tree : trees) {
        const auto entries = readGit(target, git, {"ls-tree", "-r", "-z", tree, "--"});
        if (!entries)
            return false;
        for (const auto &entry : entries->split('\0')) {
            const auto tab = entry.indexOf('\t');
            if (tab < 0 || !paths.contains(QString::fromUtf8(entry.mid(tab + 1))))
                continue;
            const auto columns = entry.left(tab).split(' ');
            if (columns.size() != 3 || (columns[0] != "100644" && columns[0] != "100755"))
                return false;
            const auto key = columns[2] + '\t' + entry.mid(tab + 1);
            if (counted.contains(key))
                continue;
            counted.insert(key);
            git_oid id{};
            size_t length = 0;
            git_object_t type = GIT_OBJECT_INVALID;
            if (git_oid_fromstr(&id, columns[2].constData()) != 0 || git_odb_read_header(&length, &type, odb.get(), &id) != 0
                || type != GIT_OBJECT_BLOB || budget <= 0 || length >= size_t(budget))
                return false;
            budget -= qint64(length);
        }
    }
    return true;
}

bool addCommitPaths(git_repository *repo, const WriteTarget &target, const QString &git,
                    const QString &id, QSet<QString> &paths)
{
    git_oid parsed{};
    git_commit *raw = nullptr;
    if (git_oid_fromstr(&parsed, id.toLatin1().constData()) != 0 || git_commit_lookup(&raw, repo, &parsed) != 0)
        return false;
    const std::unique_ptr<git_commit, decltype(&git_commit_free)> commit(raw, git_commit_free);
    for (const auto &side : {id, id + "^2"})
        if (!includePaths(readGit(target, git, {"diff-tree", "-r", "--no-commit-id", "--no-renames", "--name-only",
                                                "-z", id + "^1", side, "--"}), paths))
            return false;
    QStringList trees{"HEAD", id, id + "^2"};
    if (git_commit_parentcount(commit.get()) >= 3) {
        trees << id + "^3";
        if (!includePaths(readGit(target, git, {"ls-tree", "-r", "--name-only", "-z", id + "^3", "--"}), paths))
            return false;
    }
    return fitsObjects(repo, target, git, trees, paths);
}

bool stashPlan(const RepositoryAction &request, git_repository *repo, const WriteTarget &target,
               const QString &git, WritePlan &plan)
{
    if (git_repository_state(repo) != GIT_REPOSITORY_STATE_NONE)
        return false;
    const auto list = stashes(repo);
    const auto live = list.isEmpty() ? QString{} : list.first().id;
    const auto item = std::find_if(list.cbegin(), list.cend(), [&](const Stash &entry) {
        return entry.selector == request.value && entry.id == request.option;
    });
    QStringList arguments{"-c", "rerere.enabled=false", "-c", "merge.renames=false", "-c",
        "merge.directoryRenames=false", "-c", "submodule.recurse=false", "-c", "protocol.allow=never", "stash"};
    QSet<QString> paths;
    const auto option = request.action.mid(6);
    if (option == "push") {
        if (request.value.toUtf8().size() > 512 || request.value.contains(QChar::Null)
            || request.value.contains('\n') || request.value.contains('\r'))
            return false;
        if (!includePaths(readGit(target, git, {"diff", "--no-ext-diff", "--no-renames", "--name-only", "-z", "--"}), paths)
            || !includePaths(readGit(target, git, {"diff", "--no-ext-diff", "--cached", "--no-renames", "--name-only", "-z", "--"}), paths)
            || (request.flag && !includePaths(readGit(target, git,
                {"ls-files", "--others", "--exclude-standard", "-z", "--"}), paths)))
            return false;
        arguments << "push";
        if (request.flag)
            arguments << "--include-untracked";
        if (!request.value.trimmed().isEmpty())
            arguments << "--message" << request.value;
        arguments << "--";
    } else {
        if (item == list.cend() || (option != "apply" && option != "pop" && option != "drop"))
            return false;
        if (option != "drop" && !addCommitPaths(repo, target, git, item->id, paths))
            return false;
        arguments << option;
        if (option != "drop" && request.flag)
            arguments << "--index";
        arguments << "--" << (option == "apply" ? item->id : item->selector);
    }
    if (!safePaths(target, paths) || (option == "push" && !fitsObjects(repo, target, git, {"HEAD"}, paths)))
        return false;
    plan.recovery.refs = QStringList{"refs/stash"};
    plan.recovery.expectedRefs = {{"refs/stash", live.isEmpty() ? QStringLiteral("") : live}};
    plan.recovery.metadata = StashMetadata;
    plan.recovery.historyState = true;
    plan.recovery.paths = paths.values();
    plan.recovery.paths.sort(Qt::CaseSensitive);
    const auto scopes = Refs | (option == "drop" ? 0u : Index) | (paths.isEmpty() ? 0u : Worktree);
    plan.steps = {{arguments, scopes, {}}};
    return true;
}

bool sparsePlan(const RepositoryAction &request, git_repository *repo, const WriteTarget &target,
                const QString &git, WritePlan &plan)
{
    const auto status = readGit(target, git, {"status", "--porcelain=v1", "--untracked-files=no", "--ignore-submodules=none"});
    const auto index = readGit(target, git, {"ls-files", "--stage", "-z"});
    if (!status || !status->isEmpty() || !index || git_repository_state(repo) != GIT_REPOSITORY_STATE_NONE)
        return false;
    QSet<QString> paths;
    for (const auto &line : index->split('\0')) {
        if (line.isEmpty())
            continue;
        const auto tab = line.indexOf('\t');
        if (tab < 0 || (!line.startsWith("100644 ") && !line.startsWith("100755 ")))
            return false;
        const auto path = line.mid(tab + 1);
        if (!includePaths(path, paths))
            return false;
    }
    if (!safePaths(target, paths) || !fitsObjects(repo, target, git, {"HEAD"}, paths))
        return false;
    QByteArray input;
    QStringList arguments{"-c", "protocol.allow=never", "sparse-checkout"};
    if (request.action == "sparse-set") {
        const auto directories = request.value.split('\n', Qt::SkipEmptyParts);
        if (directories.isEmpty() || request.value.toUtf8().size() > 16 * 1024)
            return false;
        for (auto directory : directories) {
            if (directory.endsWith('\r'))
                directory.chop(1);
            const auto actual = GitRecovery(target).worktreePath(directory);
            if (actual.isEmpty() || !std::any_of(paths.cbegin(), paths.cend(), [&](const QString &file) {
                    return file.startsWith(directory + '/');
                }))
                return false;
            input += directory.toUtf8() + '\n';
        }
        arguments << "set" << "--cone" << "--no-sparse-index" << "--stdin";
    } else {
        arguments << "disable";
    }
    plan.recovery.historyState = true;
    plan.recovery.branchConfig = true;
    plan.recovery.metadata = SparseMetadata;
    plan.recovery.paths = paths.values();
    plan.recovery.paths.sort(Qt::CaseSensitive);
    plan.steps = {{arguments, Head | Index | (paths.isEmpty() ? 0u : Worktree), input}};
    return true;
}

bool worktreePlan(const RepositoryAction &request, git_repository *repo, const WriteTarget &target, const QString &git, WritePlan &plan)
{
    if (request.value.contains(QChar::Null) || !QDir::isAbsolutePath(request.value))
        return false;
    const auto path = QDir::cleanPath(request.value);
    const auto checkout = QFileInfo(target.directory).canonicalFilePath();
    QStringList arguments{"-c", "protocol.allow=never", "worktree"};
    if (request.action == "worktree-add") {
        const QFileInfo destination(path);
        const auto parent = QFileInfo(destination.absolutePath()).canonicalFilePath();
        if (destination.exists() || destination.isSymLink() || parent.isEmpty() || checkout.isEmpty()
            || parent == checkout || parent.startsWith(checkout + '/'))
            return false;
        arguments << "add";
        if (request.option.isEmpty())
            arguments << "--detach" << "--" << path << plan.expectedHead->id;
        else {
            git_oid id{};
            const auto branch = request.option.toUtf8();
            if (!core::validLocalRefName(branch.toStdString(), false)
                || git_reference_name_to_id(&id, repo, ("refs/heads/" + branch).constData()) != 0)
                return false;
            arguments << "--" << path << request.option;
        }
    } else {
        const auto known = worktrees(target, git);
        if (!std::any_of(known.cbegin(), known.cend(), [&](const QVariant &entry) {
                const auto row = entry.toMap();
                return QDir::cleanPath(row.value("path").toString()) == path && !row.value("primary").toBool()
                    && row.value("available").toBool() && !row.value("prunable").toBool();
            }))
            return false;
        arguments << request.action.mid(9) << "--" << path;
    }
    plan.steps = {{arguments, Head | Refs, {}}};
    return true;
}

} // namespace

QVariantMap readRepositoryTools(const WriteTarget &target, const QString &executable, bool worktree, bool sparse)
{
    core::detail::Libgit2Session lib;
    const auto repo = openRepository(target);
    if (!lib.initialized || !repo)
        return {};
    QVariantList stashRows;
    for (const auto &entry : stashes(repo.get()))
        stashRows << QVariantMap{{"selector", entry.selector}, {"id", entry.id}, {"message", entry.message}};
    const auto sparsePaths = sparse ? readGit(target, executable, {"sparse-checkout", "list"}) : std::nullopt;
    return {{"stashes", stashRows}, {"submodules", target.bare ? QVariantList{} : modules(repo.get(), target)},
        {"worktrees", worktree ? worktrees(target, executable) : QVariantList{}},
        {"sparseActive", sparsePaths.has_value()}, {"sparsePaths", sparsePaths ? QString::fromUtf8(*sparsePaths).trimmed() : QString{}}};
}

bool repositoryActionNeedsRecovery(const QString &action)
{
    return action.startsWith("stash-") || action.startsWith("sparse-") || action == "lfs-track" || action == "lfs-untrack";
}

bool prepareRepositoryAction(const WriteTarget &target, const QString &executable, WritePlan &plan)
{
    if (!plan.repositoryAction || !plan.expectedHead || target.bare)
        return false;
    core::detail::Libgit2Session lib;
    const auto repo = openRepository(target);
    if (!lib.initialized || !repo)
        return false;
    const auto &request = *plan.repositoryAction;
    const auto &action = request.action;
    if (action.startsWith("stash-"))
        return stashPlan(request, repo.get(), target, executable, plan);
    if (action == "sparse-set" || action == "sparse-disable")
        return sparsePlan(request, repo.get(), target, executable, plan);
    if (action == "worktree-add" || action == "worktree-lock" || action == "worktree-unlock")
        return worktreePlan(request, repo.get(), target, executable, plan);
    if (action == "submodule-update") {
        if (git_repository_state(repo.get()) != GIT_REPOSITORY_STATE_NONE)
            return false;
        const auto list = modules(repo.get(), target);
        const auto item = std::find_if(list.cbegin(), list.cend(), [&](const QVariant &row) {
            return row.toMap().value("path").toString() == request.value;
        });
        if (item == list.cend())
            return false;
        const auto module = item->toMap();
        if (!module.value("available").toBool() || module.value("dirty").toBool()
            || module.value("recorded").toString() != request.option)
            return false;
        const auto path = module.value("directory").toString();
        if (!module.value("initialized").toBool() && QFileInfo::exists(path)
            && !QDir(path).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).isEmpty())
            return false;
        if (module.value("initialized").toBool()) {
            const auto child = openRepository({path, {}, {}});
            if (!child || git_repository_state(child.get()) != GIT_REPOSITORY_STATE_NONE)
                return false;
            const auto nested = WriteTarget::fromPaths(path, QString::fromUtf8(git_repository_path(child.get())),
                                                      QString::fromUtf8(git_repository_commondir(child.get())));
            const auto status = readGit(nested, executable, {"status", "--porcelain=v1", "--ignored",
                                                            "--untracked-files=all", "--ignore-submodules=none"});
            if (!status || !status->isEmpty())
                return false;
        }
        plan.steps = {{{"--literal-pathspecs", "-c", "protocol.ext.allow=never", "-c", "submodule.recurse=false", "submodule",
            "update", "--init", "--checkout", "--", request.value}, Head | Worktree, {}, true}};
        return true;
    }
    if (action == "lfs-fetch") {
        if (!core::validLocalRefName(request.value.toUtf8().toStdString(), false)
            || !core::hasRemote(target.directory.toUtf8().toStdString(), request.value.toUtf8().toStdString()))
            return false;
        plan.steps = {{{"-c", "protocol.ext.allow=never", "lfs", "fetch", request.value, plan.expectedHead->id},
            Refs, {}, true}};
        return true;
    }
    if (action == "lfs-track" || action == "lfs-untrack") {
        const auto bytes = request.value.toUtf8();
        if (bytes.isEmpty() || bytes.size() > 512 || request.value.startsWith('-')
            || request.value.contains(QChar::Null) || request.value.contains('\n') || request.value.contains('\r'))
            return false;
        plan.recovery.paths = QStringList{".gitattributes"};
        plan.steps = {{{"lfs", action.mid(4), "--", request.value}, Worktree, {}}};
        return true;
    }
    return false;
}

} // namespace gitlane
