#include "file_investigation.h"

#include "git_reader_private.h"
#include "git_write_queue.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QProcess>

namespace gitlane {
namespace {

constexpr int historyLimit = 200;
constexpr int lineLimit = 3000;
constexpr int byteLimit = 256 * 1024;

bool parseOid(git_oid *id, const QByteArray &text)
{
    return text.size() == GIT_OID_SHA1_HEXSIZE && git_oid_fromstr(id, text.constData()) == 0;
}

QString commitText(const git_oid *id)
{
    return QString::fromStdString(core::detail::oidText(id));
}

QVariantMap fileHistory(const WriteTarget &target, const QString &git, const QString &revision, const QString &path)
{
    if (git.isEmpty())
        return {{"state", "unavailable"}};
    const auto command = boundGitCommand(target, git,
        {"--no-optional-locks", "--no-replace-objects", "--literal-pathspecs", "-c", "protocol.allow=never",
         "log", "--no-show-signature", "--no-notes", "--no-ext-diff", "--no-color", "--follow", "-M", "-z", "--name-status",
         "--format=%H%x00%an%x00%at%x00%s", "-n", QString::number(historyLimit + 1), revision, "--", path});
    QProcess process;
    process.setWorkingDirectory(command.workingDirectory);
    process.setProcessEnvironment(command.environment);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(command.executable, command.arguments);
    process.closeWriteChannel();

    QByteArray output;
    QElapsedTimer clock;
    clock.start();
    do {
        process.waitForReadyRead(qMax(0, 6000 - int(clock.elapsed())));
        output += process.readAllStandardOutput();
        if (output.size() > 2 * 1024 * 1024 || (clock.elapsed() >= 6000 && process.state() != QProcess::NotRunning)) {
            process.kill();
            process.waitForFinished(1000);
            return {{"state", "large"}};
        }
    } while (process.state() != QProcess::NotRunning);

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return {{"state", "unavailable"}};
    QVariantList rows;
    auto currentPath = path;
    const auto tokens = output.split('\0');
    bool truncated = false;
    for (int i = 0; i + 3 < tokens.size();) {
        git_oid id{};
        if (!parseOid(&id, tokens.at(i)))
            return {{"state", "unavailable"}};
        if (rows.size() == historyLimit) {
            truncated = true;
            break;
        }
        bool timeOk = false;
        const auto timestamp = tokens.at(i + 2).toLongLong(&timeOk);
        if (!timeOk)
            return {{"state", "unavailable"}};
        const auto revisionPath = currentPath;
        QString status;
        const auto hash = QString::fromLatin1(tokens.at(i));
        const auto author = QString::fromUtf8(tokens.at(i + 1));
        const auto message = QString::fromUtf8(tokens.at(i + 3));
        i += 4;
        while (i + 1 < tokens.size()) {
            const auto code = tokens.at(i).trimmed();
            if (parseOid(&id, code) || code.isEmpty())
                break;
            const auto original = QString::fromUtf8(tokens.at(i + 1));
            const bool rename = code.startsWith('R') || code.startsWith('C');
            if (rename && i + 2 >= tokens.size())
                return {{"state", "unavailable"}};
            const auto destination = rename ? QString::fromUtf8(tokens.at(i + 2)) : original;
            if (revisionPath == destination) {
                status = QString::fromLatin1(code.left(1));
                if (rename)
                    currentPath = original;
            }
            i += rename ? 3 : 2;
        }
        rows << QVariantMap{{"id", hash}, {"author", author}, {"subject", message}, {"path", revisionPath},
                            {"previousPath", currentPath == revisionPath ? QString{} : currentPath},
                            {"deleted", status == "D"}, {"date", QDateTime::fromSecsSinceEpoch(timestamp, Qt::UTC).date().toString(Qt::ISODate)}};
    }
    return {{"state", rows.isEmpty() ? "empty" : "ready"}, {"rows", rows}, {"truncated", truncated}};
}

QVariantMap fileBlame(const WriteTarget &target, const git_oid &revision, const QString &path)
{
    core::detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (!lib.initialized || git_repository_open(&raw, target.directory.toUtf8().constData()) != 0)
        return {{"state", "unavailable"}};
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(raw, git_repository_free);
    git_commit *rawCommit = nullptr;
    if (git_commit_lookup(&rawCommit, repo.get(), &revision) != 0)
        return {{"state", "unavailable"}};
    const std::unique_ptr<git_commit, decltype(&git_commit_free)> commit(rawCommit, git_commit_free);
    git_tree *rawTree = nullptr;
    if (git_commit_tree(&rawTree, commit.get()) != 0)
        return {{"state", "unavailable"}};
    const std::unique_ptr<git_tree, decltype(&git_tree_free)> tree(rawTree, git_tree_free);
    git_tree_entry *rawEntry = nullptr;
    const auto encoded = path.toUtf8();
    if (git_tree_entry_bypath(&rawEntry, tree.get(), encoded.constData()) != 0)
        return {{"state", "missing"}};
    const std::unique_ptr<git_tree_entry, decltype(&git_tree_entry_free)> entry(rawEntry, git_tree_entry_free);
    const auto mode = git_tree_entry_filemode(entry.get());
    if (mode != GIT_FILEMODE_BLOB && mode != GIT_FILEMODE_BLOB_EXECUTABLE)
        return {{"state", "binary"}};
    git_odb *rawOdb = nullptr;
    if (git_repository_odb(&rawOdb, repo.get()) != 0)
        return {{"state", "unavailable"}};
    const std::unique_ptr<git_odb, decltype(&git_odb_free)> odb(rawOdb, git_odb_free);
    size_t size = 0;
    git_object_t type = GIT_OBJECT_INVALID;
    if (git_odb_read_header(&size, &type, odb.get(), git_tree_entry_id(entry.get())) != 0 || type != GIT_OBJECT_BLOB)
        return {{"state", "unavailable"}};
    if (size > byteLimit)
        return {{"state", "large"}};
    git_blob *rawBlob = nullptr;
    if (git_blob_lookup(&rawBlob, repo.get(), git_tree_entry_id(entry.get())) != 0)
        return {{"state", "unavailable"}};
    const std::unique_ptr<git_blob, decltype(&git_blob_free)> blob(rawBlob, git_blob_free);
    if (git_blob_is_binary(blob.get()))
        return {{"state", "binary"}};
    if (!size)
        return {{"state", "empty"}};

    auto lines = QByteArray(static_cast<const char *>(git_blob_rawcontent(blob.get())), int(size)).split('\n');
    if (lines.last().isEmpty())
        lines.removeLast();
    git_blame_options options{};
    if (git_blame_options_init(&options, GIT_BLAME_OPTIONS_VERSION) != 0)
        return {{"state", "unavailable"}};
    options.newest_commit = revision;
    options.max_line = size_t(qMin(lines.size(), lineLimit));
    git_blame *rawBlame = nullptr;
    if (git_blame_file(&rawBlame, repo.get(), encoded.constData(), &options) != 0)
        return {{"state", "unavailable"}};
    const std::unique_ptr<git_blame, decltype(&git_blame_free)> blame(rawBlame, git_blame_free);
    QVariantList rows;
    for (int i = 0; i < int(options.max_line); ++i) {
        const auto *hunk = git_blame_get_hunk_byline(blame.get(), size_t(i + 1));
        if (!hunk)
            return {{"state", "unavailable"}};
        const auto *author = hunk->orig_signature ? hunk->orig_signature : hunk->final_signature;
        auto line = lines.at(i);
        if (line.endsWith('\r'))
            line.chop(1);
        rows << QVariantMap{{"line", i + 1}, {"content", QString::fromUtf8(line)},
            {"path", QString::fromUtf8(hunk->orig_path)}, {"id", commitText(&hunk->orig_commit_id)},
            {"author", author ? QString::fromUtf8(author->name) : QString{}},
            {"date", author ? QDateTime::fromSecsSinceEpoch(author->when.time, Qt::UTC).date().toString(Qt::ISODate) : QString{}},
            {"boundary", bool(hunk->boundary)}};
    }
    return {{"state", "ready"}, {"rows", rows}, {"truncated", lines.size() > lineLimit}};
}

} // namespace

bool validInvestigationPath(const QString &path)
{
    if (path.isEmpty() || path.toUtf8().size() > 4096 || path.contains(QChar::Null) || QDir::isAbsolutePath(path))
        return false;
    for (const auto &part : path.split('/'))
        if (part.isEmpty() || part == "." || part == ".." || part.compare(".git", Qt::CaseInsensitive) == 0)
            return false;
    return true;
}

QVariantMap investigateFile(const WriteTarget &target, const QString &git, const QString &mode,
                            const QString &revision, const QString &path)
{
    git_oid id{};
    if (!validInvestigationPath(path) || !parseOid(&id, revision.toLatin1()))
        return {{"state", "unavailable"}};
    return mode == "blame" ? fileBlame(target, id, path) : fileHistory(target, git, revision, path);
}

} // namespace gitlane
