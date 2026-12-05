#include "git_conflict.h"

#include "git_reader_private.h"
#include "git_write_queue.h"
#include "repository_scope.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>

namespace gitlane {
namespace {

constexpr int previewLimit = 512 * 1024;
constexpr int mergeFileLimit = 4 * previewLimit;

using Repository = std::unique_ptr<git_repository, decltype(&git_repository_free)>;
using Tree = std::unique_ptr<git_tree, decltype(&git_tree_free)>;
using Entry = std::unique_ptr<git_tree_entry, decltype(&git_tree_entry_free)>;
using Group = std::array<ConflictSide, 3>;

bool isText(const QByteArray &bytes)
{
    return !bytes.contains('\0') && QString::fromUtf8(bytes).toUtf8() == bytes;
}

QByteArray invoke(const GitCommand &command, int &exit)
{
    QProcess process;
    process.setWorkingDirectory(command.workingDirectory);
    process.setProcessEnvironment(command.environment);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(command.executable, command.arguments);
    process.closeWriteChannel();
    if (!process.waitForFinished(5000)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    const auto bytes = process.readAllStandardOutput();
    if (process.exitStatus() == QProcess::NormalExit && bytes.size() <= mergeFileLimit)
        exit = process.exitCode();
    return bytes;
}

bool textMerge(ConflictPreview &preview, const WriteTarget &target, const QString &git)
{
    QTemporaryDir directory;
    if (!directory.isValid())
        return false;
    const QStringList names{"base", "ours", "theirs"};
    for (int i = 0; i < 3; ++i) {
        QFile file(directory.filePath(names.at(i)));
        const auto &bytes = preview.sides.at(i).bytes;
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.flush())
            return false;
    }
    const auto label = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto command = boundGitCommand(target, git, {"merge-file", "-p", "--diff3", "--marker-size=32",
        "-L", label, "-L", label, "-L", label, "--", directory.filePath("ours"),
        directory.filePath("base"), directory.filePath("theirs")});
    int exit = -1;
    const auto output = invoke(command, exit);
    if (exit < 0 || exit > 127)
        return false;

    const auto marker = [&](char ch) { return QByteArray(32, ch) + ' ' + label.toLatin1(); };
    const auto findLine = [&](const QByteArray &signature, int from) -> QPair<int, int> {
        auto at = output.indexOf(signature, from);
        while (at >= 0) {
            const auto end = at + signature.size();
            if (at == 0 || output.at(at - 1) == '\n') {
                if (output.mid(end, 2) == "\r\n")
                    return {at, end + 2};
                if (output.mid(end, 1) == "\n")
                    return {at, end + 1};
            }
            at = output.indexOf(signature, at + 1);
        }
        return {-1, -1};
    };
    auto offset = 0;
    while (offset < output.size()) {
        const auto start = findLine(marker('<'), offset);
        if (start.first < 0)
            break;
        const auto base = findLine(marker('|'), start.second);
        const auto middle = base.first < 0 ? QPair<int, int>{-1, -1}
                                          : findLine(QByteArray(32, '='), base.second);
        const auto end = middle.first < 0 ? QPair<int, int>{-1, -1} : findLine(marker('>'), middle.second);
        if (end.first < 0 || preview.hunks.size() >= 128)
            return false;
        preview.hunks.append(ConflictHunk{output.mid(offset, start.first - offset),
            {output.mid(base.second, middle.first - base.second),
             output.mid(start.second, base.first - start.second),
             output.mid(middle.second, end.first - middle.second)}});
        offset = end.second;
    }
    preview.suffix = output.mid(offset);
    if (preview.suffix.isEmpty() && !preview.hunks.isEmpty()) {
        auto &alternatives = preview.hunks.last().alternatives;
        for (size_t side = 0; side < alternatives.size(); ++side) {
            auto &chunk = alternatives[side];
            const auto &original = preview.sides[side].bytes;
            const auto lineEnding = chunk.endsWith("\r\n") ? 2 : chunk.endsWith('\n') ? 1 : 0;
            if (lineEnding && !original.endsWith('\n') && original.endsWith(chunk.chopped(lineEnding)))
                chunk.chop(lineEnding);
        }
    }
    return exit == qMin(127, preview.hunks.size());
}

Tree treeFor(git_repository *repo, const char *revision)
{
    git_object *object = nullptr;
    git_object *tree = nullptr;
    if (git_revparse_single(&object, repo, revision) == 0) {
        git_object_peel(&tree, object, GIT_OBJECT_TREE);
        git_object_free(object);
    }
    return {reinterpret_cast<git_tree *>(tree), git_tree_free};
}

QMap<QString, QString> renameSources(git_repository *repo, git_tree *base, git_tree *side)
{
    QMap<QString, QString> sources;
    git_diff *raw = nullptr;
    if (!base || !side || git_diff_tree_to_tree(&raw, repo, base, side, nullptr) != 0)
        return sources;
    const std::unique_ptr<git_diff, decltype(&git_diff_free)> diff(raw, git_diff_free);
    git_diff_find_options similarity{};
    git_diff_find_options_init(&similarity, GIT_DIFF_FIND_OPTIONS_VERSION);
    similarity.flags = GIT_DIFF_FIND_RENAMES;
    if (git_diff_find_similar(diff.get(), &similarity) == 0)
        for (size_t i = 0; i < git_diff_num_deltas(diff.get()); ++i) {
            const auto *delta = git_diff_get_delta(diff.get(), i);
            if (delta->status == GIT_DELTA_RENAMED)
                sources.insert(QString::fromUtf8(delta->new_file.path), QString::fromUtf8(delta->old_file.path));
        }
    return sources;
}

QStringList linkedPaths(git_repository *repo, const QMap<QString, Group> &entries, const QString &path)
{
    // One ordinary three-stage row is already self-contained.
    const auto &row = entries[path];
    if (row[0].mode && row[1].mode && row[2].mode)
        return {path};
    git_object *head = nullptr;
    git_object *other = nullptr;
    if (git_revparse_single(&head, repo, "HEAD") != 0)
        return {path};
    const std::unique_ptr<git_object, decltype(&git_object_free)> ours(head, git_object_free);
    if (git_revparse_single(&other, repo, "MERGE_HEAD") != 0)
        return {path};
    const std::unique_ptr<git_object, decltype(&git_object_free)> theirs(other, git_object_free);
    git_oid common{};
    if (git_merge_base(&common, repo, git_object_id(ours.get()), git_object_id(theirs.get())) != 0)
        return {path};
    const auto baseTree = treeFor(repo, core::detail::oidText(&common).c_str());
    const auto oursTree = treeFor(repo, "HEAD");
    const auto theirsTree = treeFor(repo, "MERGE_HEAD");
    const auto fromOurs = renameSources(repo, baseTree.get(), oursTree.get());
    const auto fromTheirs = renameSources(repo, baseTree.get(), theirsTree.get());
    const auto canonical = [&](const QString &name) {
        const auto &sides = entries[name];
        const auto left = sides[1].mode ? fromOurs.value(name) : QString{};
        const auto right = sides[2].mode ? fromTheirs.value(name) : QString{};
        if ((!left.isEmpty() && !right.isEmpty() && left != right) || (sides[0].mode && (!left.isEmpty() || !right.isEmpty())))
            return name;
        return !left.isEmpty() ? left : !right.isEmpty() ? right : name;
    };
    const auto source = canonical(path);
    QStringList result;
    for (auto it = entries.cbegin(); it != entries.cend(); ++it)
        if (canonical(it.key()) == source)
            result << it.key();
    return result;
}

bool loadBlob(git_repository *repo, ConflictSide &side)
{
    if (!side.mode)
        return true;
    if (side.mode != GIT_FILEMODE_BLOB && side.mode != GIT_FILEMODE_BLOB_EXECUTABLE)
        return false;
    git_oid oid{};
    if (git_oid_fromstr(&oid, side.oid.constData()) != 0)
        return false;
    git_odb *rawOdb = nullptr;
    if (git_repository_odb(&rawOdb, repo) != 0)
        return false;
    const std::unique_ptr<git_odb, decltype(&git_odb_free)> odb(rawOdb, git_odb_free);
    size_t length = 0;
    git_object_t type = GIT_OBJECT_INVALID;
    if (git_odb_read_header(&length, &type, odb.get(), &oid) != 0
        || type != GIT_OBJECT_BLOB || length > mergeFileLimit)
        return false;
    git_blob *raw = nullptr;
    if (git_blob_lookup(&raw, repo, &oid) != 0)
        return false;
    const std::unique_ptr<git_blob, decltype(&git_blob_free)> blob(raw, git_blob_free);
    side.bytes = QByteArray(static_cast<const char *>(git_blob_rawcontent(blob.get())), int(length));
    return true;
}

} // namespace

QVariantMap ConflictPreview::view() const
{
    QVariantList columns;
    QVariantList regions;
    for (const auto &side : sides)
        columns << QVariantMap{{"path", side.path}, {"present", bool(side.mode)},
                               {"text", text ? QString::fromUtf8(side.bytes) : QString{}}};
    for (const auto &hunk : hunks)
        regions << QVariantMap{{"prefix", QString::fromUtf8(hunk.prefix)},
            {"base", QString::fromUtf8(hunk.alternatives[0])}, {"ours", QString::fromUtf8(hunk.alternatives[1])},
            {"theirs", QString::fromUtf8(hunk.alternatives[2])}};
    return {{"path", path}, {"paths", paths}, {"sides", columns}, {"hunks", regions},
            {"text", text}, {"largeText", largeText}, {"rename", rename},
            {"working", QString::fromUtf8(working)}, {"error", error}};
}

ConflictPreview readConflict(const WriteTarget &target, const QString &path, const QString &git)
{
    ConflictPreview result;
    result.path = path;
    result.error = QObject::tr("The conflict is unavailable or uses an unsupported file layout.");
    core::detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (target.bare || !lib.initialized || git_repository_open(&raw, target.directory.toUtf8().constData()) != 0)
        return result;
    const Repository repo(raw, git_repository_free);
    git_index *rawIndex = nullptr;
    if (git_repository_index(&rawIndex, repo.get()) != 0)
        return result;
    const std::unique_ptr<git_index, decltype(&git_index_free)> index(rawIndex, git_index_free);
    git_index_conflict_iterator *rawIterator = nullptr;
    if (git_index_read(index.get(), 1) != 0 || git_index_conflict_iterator_new(&rawIterator, index.get()) != 0)
        return result;
    const std::unique_ptr<git_index_conflict_iterator, decltype(&git_index_conflict_iterator_free)>
        iterator(rawIterator, git_index_conflict_iterator_free);
    QMap<QString, Group> entries;
    std::array<const git_index_entry *, 3> stages{};
    int next = 0;
    while ((next = git_index_conflict_next(&stages[0], &stages[1], &stages[2], iterator.get())) == 0)
        for (int i = 0; i < 3; ++i)
            if (const auto *stage = stages[i]) {
                const auto name = QString::fromUtf8(stage->path);
                if (name.toUtf8() != stage->path)
                    return result;
                entries[name][i] = {name, QByteArray::fromStdString(core::detail::oidText(&stage->id)), {}, stage->mode};
            }
    if (next != GIT_ITEROVER || !entries.contains(path))
        return result;

    result.paths = linkedPaths(repo.get(), entries, path);
    result.rename = result.paths.size() > 1;
    QCryptographicHash guard(QCryptographicHash::Sha256);
    git_oid head{};
    if (git_reference_name_to_id(&head, repo.get(), "HEAD") == 0)
        guard.addData(QByteArray::fromStdString(core::detail::oidText(&head)));
    guard.addData(QByteArray::number(git_repository_state(repo.get())) + '\0');
    for (const auto &name : result.paths) {
        const auto safePath = GitRecovery(target).worktreePath(name);
        if (safePath.isEmpty())
            return result;
        guard.addData(name.toUtf8());
        guard.addData("\0", 1);
        for (int i = 0; i < 3; ++i) {
            const auto &side = entries[name][i];
            guard.addData(side.oid);
            guard.addData(QByteArray::number(side.mode) + '\0');
            if (side.mode) {
                if (result.sides[i].mode)
                    return result; // Ambiguous rename with several files on one side.
                result.sides[i] = side;
            }
        }
        const QFileInfo info(safePath);
        guard.addData(info.exists() ? "present" : "absent");
        guard.addData(QByteArray::number(int(info.permissions())) + '\0');
        if (info.exists()) {
            QFile file(safePath);
            if (!info.isFile() || info.size() > mergeFileLimit || !file.open(QIODevice::ReadOnly))
                return result;
            const auto bytes = file.read(mergeFileLimit + 1);
            if (bytes.size() != info.size() || bytes.size() > mergeFileLimit)
                return result;
            guard.addData(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256));
            if (name == path && bytes.size() <= previewLimit && isText(bytes))
                result.working = bytes;
        }
    }
    for (auto &side : result.sides)
        if (!loadBlob(repo.get(), side)) {
            result.error = QObject::tr("The conflict contains a large file, symbolic link, submodule, or unavailable object.");
            return result;
        }
    result.fingerprint = guard.result();
    result.error.clear();
    const bool utf8 = std::all_of(result.sides.begin(), result.sides.end(), [](const auto &side) {
        return isText(side.bytes);
    });
    result.largeText = utf8 && std::any_of(result.sides.begin(), result.sides.end(), [](const auto &side) {
        return side.bytes.size() > previewLimit;
    });
    result.text = utf8 && !result.largeText;
    if (result.text && (result.rename || !result.sides[1].mode || !result.sides[2].mode
        || git.isEmpty() || !textMerge(result, target, git))) {
        result.hunks.clear();
        result.suffix.clear();
        result.hunks.append(ConflictHunk{{}, {result.sides[0].bytes, result.sides[1].bytes, result.sides[2].bytes}});
    }
    return result;
}

bool prepareConflictWrite(const WriteTarget &target, WritePlan &plan)
{
    auto &resolution = *plan.conflict;
    const auto preview = readConflict(target, resolution.path);
    if (preview.fingerprint.isEmpty() || preview.fingerprint != resolution.fingerprint)
        return false;
    if (resolution.side == 1 || resolution.side == 2) {
        const auto &side = preview.sides[resolution.side];
        resolution.destination = side.path;
        resolution.bytes = side.bytes;
        resolution.executable = side.mode == GIT_FILEMODE_BLOB_EXECUTABLE;
    } else {
        if (resolution.side != -1 || !preview.paths.contains(resolution.destination)
            || resolution.bytes.size() > mergeFileLimit || !isText(resolution.bytes) || !preview.text)
            return false;
        const auto &modeSide = preview.sides[1].mode ? preview.sides[1] : preview.sides[2];
        resolution.executable = modeSide.mode == GIT_FILEMODE_BLOB_EXECUTABLE;
    }
    plan.recovery.paths = preview.paths;
    plan.recovery.historyState = true;
    if (resolution.side == -1) {
        QStringList arguments{"--literal-pathspecs", "add", "-A", "--"};
        arguments += preview.paths;
        plan.steps = {{arguments, Index | Worktree, {}}};
    } else {
        const auto &chosen = preview.sides[resolution.side];
        const QByteArray zero(GIT_OID_SHA1_HEXSIZE, '0');
        QByteArray input;
        for (const auto &name : preview.paths)
            input += "0 " + zero + '\t' + name.toUtf8() + '\0';
        if (chosen.mode)
            input += QByteArray::number(chosen.mode, 8) + ' ' + chosen.oid + '\t' + chosen.path.toUtf8() + '\0';
        plan.steps = {{{"update-index", "-z", "--index-info"}, Index | Worktree, input}};
    }
    return true;
}

bool writeConflictFiles(const WriteTarget &target, const WritePlan &plan)
{
    const auto &resolution = *plan.conflict;
    const GitRecovery recovery(target);
    if (!resolution.destination.isEmpty()) {
        const auto path = recovery.worktreePath(resolution.destination);
        if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath()))
            return false;
        QSaveFile file(path);
        auto permissions = QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther;
        if (resolution.executable)
            permissions |= QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther;
        if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(permissions)
            || file.write(resolution.bytes) != resolution.bytes.size() || !file.commit())
            return false;
    }
    for (const auto &relative : plan.recovery.paths) {
        if (relative == resolution.destination)
            continue;
        const auto path = recovery.worktreePath(relative);
        if (path.isEmpty() || (QFileInfo::exists(path) && !QFile::remove(path)))
            return false;
    }
    return true;
}

} // namespace gitlane
