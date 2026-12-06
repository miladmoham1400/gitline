#include "repository_health.h"

#include "git_reader_private.h"
#include "git_write_queue.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace gitlane {
namespace {

constexpr qint64 LargeBytes = 10 * 1024 * 1024;
constexpr qint64 TextBytes = 256 * 1024;
constexpr qint64 ScanBytes = 32 * 1024 * 1024;
constexpr int EntryLimit = 50000;
constexpr int ResultLimit = 200;

QString detector(const QString &line)
{
    static const QRegularExpression provider(QStringLiteral(
        "\\b(?:gh[pousr]_[A-Za-z0-9]{30,255}|github_pat_[A-Za-z0-9_]{30,255}|"
        "glpat-[A-Za-z0-9_-]{20,255}|(?:AKIA|ASIA)[A-Z0-9]{16})\\b"));
    static const QRegularExpression privateKey(QStringLiteral("-----BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-----"));
    static const QRegularExpression assignment(QStringLiteral(
        "(?:password|passwd|secret|token|api[_-]?key|client[_-]?secret)[\\\"']?\\s*[:=]\\s*[\\\"']?"
        "([A-Za-z0-9_+/=.-]{16,256})(?![A-Za-z0-9_+/=.-])"), QRegularExpression::CaseInsensitiveOption);
    if (provider.match(line).hasMatch())
        return QStringLiteral("provider-token");
    if (privateKey.match(line).hasMatch())
        return QStringLiteral("private-key");
    const auto match = assignment.match(line);
    if (!match.hasMatch())
        return {};
    const auto value = match.captured(1).toLatin1();
    int frequencies[256] = {};
    for (const unsigned char character : value)
        ++frequencies[character];
    double entropy = 0;
    for (int count : frequencies) {
        if (count) {
            const double probability = double(count) / value.size();
            entropy -= probability * std::log2(probability);
        }
    }
    return entropy >= 3.5 ? QStringLiteral("high-entropy-assignment") : QString{};
}

QString safeLabel(const QString &value)
{
    return detector(value).isEmpty() ? value : QStringLiteral("[redacted]");
}

struct Inspection
{
    explicit Inspection(const std::atomic_bool *flag) : cancelled(flag) {}

    bool stopped() const { return cancelled && cancelled->load(std::memory_order_relaxed); }

    void size(const QString &path, const QString &source, qint64 bytes)
    {
        if (bytes >= LargeBytes && large.size() < ResultLimit)
            large.append(QVariantMap{{"path", safeLabel(path)}, {"source", source}, {"bytes", bytes}});
        else if (bytes >= LargeBytes)
            limited = true;
    }

    bool canRead(qint64 bytes)
    {
        if (bytes > TextBytes) {
            ++skippedText;
            return false;
        }
        if (bytes > remaining) {
            limited = true;
            return false;
        }
        remaining -= bytes;
        return true;
    }

    void text(const QString &path, const QString &source, const QByteArray &bytes)
    {
        if (bytes.contains('\0'))
            return;
        const auto decoded = QString::fromUtf8(bytes);
        if (decoded.contains(QChar::ReplacementCharacter))
            return;
        const auto lines = decoded.split('\n');
        for (int i = 0; i < lines.size(); ++i) {
            if (stopped())
                break;
            const auto rule = detector(lines[i]);
            if (rule.isEmpty())
                continue;
            if (secrets.size() == ResultLimit) {
                limited = true;
                break;
            }
            secrets.append(QVariantMap{{"path", safeLabel(path)}, {"source", source}, {"line", i + 1}, {"rule", rule}});
        }
    }

    void blob(git_odb *odb, const git_oid *oid, const QString &path, const QString &source)
    {
        size_t count = 0;
        git_object_t type;
        if (git_odb_read_header(&count, &type, odb, oid) != 0 || type != GIT_OBJECT_BLOB) {
            ++unavailable;
            return;
        }
        size(path, source, qint64(count));
        if (!canRead(qint64(count)))
            return;
        git_odb_object *raw = nullptr;
        if (git_odb_read(&raw, odb, oid) != 0) {
            ++unavailable;
            return;
        }
        const std::unique_ptr<git_odb_object, decltype(&git_odb_object_free)> object(raw, git_odb_object_free);
        text(path, source, QByteArray::fromRawData(static_cast<const char *>(git_odb_object_data(object.get())), int(count)));
    }

    const std::atomic_bool *cancelled;
    QVariantList large;
    QVariantList secrets;
    qint64 remaining = ScanBytes;
    int skippedText = 0;
    int unavailable = 0;
    bool limited = false;
};

struct HeadWalk
{
    Inspection &inspection;
    git_odb *odb;
    QHash<QString, QString> files;
    int visited = 0;
};

int inspectHead(const char *parent, const git_tree_entry *entry, void *payload)
{
    auto &walk = *static_cast<HeadWalk *>(payload);
    if (walk.inspection.stopped() || ++walk.visited > EntryLimit) {
        walk.inspection.limited = true;
        return GIT_EUSER;
    }
    const auto mode = git_tree_entry_filemode(entry);
    if (mode != GIT_FILEMODE_BLOB && mode != GIT_FILEMODE_BLOB_EXECUTABLE)
        return 0;
    const auto path = QString::fromUtf8(QByteArray(parent) + git_tree_entry_name(entry));
    const auto *oid = git_tree_entry_id(entry);
    walk.files.insert(path, QString::fromStdString(core::detail::oidText(oid)));
    walk.inspection.blob(walk.odb, oid, path, QStringLiteral("HEAD"));
    return 0;
}

void inspectWorktreeFile(const QString &root, const QString &path, const git_oid &indexed, git_odb *odb, Inspection &inspection)
{
    if (root.isEmpty() || path.contains(QChar::ReplacementCharacter) || path.contains('\\'))
        return;
    const auto parts = path.split('/');
    if (parts.contains(QString{}) || parts.contains(".") || parts.contains("..") ||
        std::any_of(parts.cbegin(), parts.cend(), [](const QString &part) { return part.compare(".git", Qt::CaseInsensitive) == 0; }))
        return;
    const auto absolute = QDir(root).filePath(path);
    const QFileInfo info(absolute);
    if (!info.isFile() || info.isSymLink() || info.canonicalFilePath() != absolute)
        return;

    if (info.size() > TextBytes) {
        size_t indexedBytes = 0;
        git_object_t type;
        if (git_odb_read_header(&indexedBytes, &type, odb, &indexed) == 0 &&
            qint64(indexedBytes) == info.size())
            return;
        // A checkout can have a different size from its blob, such as a smudged LFS object.
        inspection.size(path, QStringLiteral("Worktree"), info.size());
        inspection.canRead(info.size());
        return;
    }
    if (!inspection.canRead(info.size()))
        return;
    QFile file(absolute);
    if (!file.open(QIODevice::ReadOnly)) {
        ++inspection.unavailable;
        return;
    }
    const auto contents = file.read(info.size() + 1);
    if (contents.size() != info.size() || file.error() != QFileDevice::NoError) {
        ++inspection.unavailable;
        return;
    }
    git_oid observed{};
    if (git_odb_hash(&observed, contents.constData(), size_t(contents.size()), GIT_OBJECT_BLOB) == 0 &&
        !git_oid_equal(&observed, &indexed))
        inspection.text(path, QStringLiteral("Worktree"), contents);
}

void inspectIndex(git_repository *repo, Inspection &inspection, const HeadWalk &head)
{
    git_index *raw = nullptr;
    if (git_repository_index(&raw, repo) != 0) {
        ++inspection.unavailable;
        return;
    }
    const std::unique_ptr<git_index, decltype(&git_index_free)> index(raw, git_index_free);
    const auto total = git_index_entrycount(index.get());
    const auto root = QFileInfo(QString::fromUtf8(git_repository_workdir(repo))).canonicalFilePath();
    inspection.limited |= total > EntryLimit;
    for (size_t i = 0; i < std::min<size_t>(total, EntryLimit) && !inspection.stopped(); ++i) {
        const auto *entry = git_index_get_byindex(index.get(), i);
        if (git_index_entry_stage(entry) || (entry->mode != GIT_FILEMODE_BLOB && entry->mode != GIT_FILEMODE_BLOB_EXECUTABLE))
            continue;
        const auto path = QString::fromUtf8(entry->path);
        if (head.files.value(path) != QString::fromStdString(core::detail::oidText(&entry->id)))
            inspection.blob(head.odb, &entry->id, path, QStringLiteral("Index"));
        inspectWorktreeFile(root, path, entry->id, head.odb, inspection);
    }
}

QVariantList inspectBranches(git_repository *repo, const git_oid *head, Inspection &inspection)
{
    QVariantList rows;
    git_branch_iterator *raw = nullptr;
    if (git_branch_iterator_new(&raw, repo, GIT_BRANCH_LOCAL) != 0) {
        ++inspection.unavailable;
        return rows;
    }
    const std::unique_ptr<git_branch_iterator, decltype(&git_branch_iterator_free)> iterator(raw, git_branch_iterator_free);
    const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-90).toSecsSinceEpoch();
    int count = 0;
    git_reference *reference = nullptr;
    git_branch_t kind;
    int status = GIT_ITEROVER;
    while (!inspection.stopped() && (status = git_branch_next(&reference, &kind, iterator.get())) == 0) {
        const std::unique_ptr<git_reference, decltype(&git_reference_free)> branch(reference, git_reference_free);
        if (++count > EntryLimit || rows.size() >= ResultLimit) {
            inspection.limited = true;
            return rows;
        }
        if (git_branch_is_checked_out(branch.get()))
            continue;
        const auto *oid = git_reference_target(branch.get());
        git_commit *rawCommit = nullptr;
        if (!oid || git_commit_lookup(&rawCommit, repo, oid) != 0) {
            ++inspection.unavailable;
            continue;
        }
        const std::unique_ptr<git_commit, decltype(&git_commit_free)> commit(rawCommit, git_commit_free);
        const auto seconds = git_commit_time(commit.get());
        if (seconds >= cutoff)
            continue;
        rows.append(QVariantMap{{"name", safeLabel(QString::fromUtf8(git_reference_shorthand(branch.get())))},
            {"date", QDateTime::fromSecsSinceEpoch(seconds, Qt::UTC).date().toString(Qt::ISODate)},
            {"atHead", head && git_oid_equal(head, oid)}});
    }
    if (!inspection.stopped() && status != GIT_ITEROVER)
        ++inspection.unavailable;
    return rows;
}

QVariantMap objectStorage(const QString &commonDirectory, Inspection &inspection)
{
    const auto objects = QDir(commonDirectory).filePath("objects");
    static const QRegularExpression bucket(QStringLiteral("\\A[0-9a-f]{2}\\z"));
    static const QRegularExpression looseFile(QStringLiteral("\\A[0-9a-f]{38}\\z"));
    qint64 looseBytes = 0;
    qint64 packBytes = 0;
    int loose = 0;
    int packs = 0;
    int visited = 0;
    const auto directories = QDir(objects).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const auto &name : directories) {
        if (inspection.stopped() || visited >= EntryLimit)
            break;
        if (name != "pack" && !bucket.match(name).hasMatch())
            continue;
        QDirIterator files(QDir(objects).filePath(name), QDir::Files | QDir::NoSymLinks);
        while (files.hasNext() && !inspection.stopped() && visited < EntryLimit) {
            files.next();
            ++visited;
            if (name == "pack" && files.fileName().endsWith(".pack")) {
                ++packs;
                packBytes += files.fileInfo().size();
            } else if (name != "pack" && looseFile.match(files.fileName()).hasMatch()) {
                ++loose;
                looseBytes += files.fileInfo().size();
            }
        }
    }
    if (visited >= EntryLimit)
        inspection.limited = true;
    return {{"loose", loose}, {"looseBytes", looseBytes}, {"packs", packs}, {"packBytes", packBytes},
            {"maintenanceSuggested", loose >= 1000 || packs >= 20}};
}
}

QVariantMap readRepositoryHealth(const WriteTarget &target, const std::atomic_bool *cancelled)
{
    core::detail::Libgit2Session lib;
    git_repository *raw = nullptr;
    if (!lib.initialized || git_repository_open(&raw, target.directory.toUtf8().constData()) != 0)
        return {{"state", "error"}};
    const std::unique_ptr<git_repository, decltype(&git_repository_free)> repo(raw, git_repository_free);
    git_odb *rawOdb = nullptr;
    if (git_repository_odb(&rawOdb, repo.get()) != 0)
        return {{"state", "error"}};
    const std::unique_ptr<git_odb, decltype(&git_odb_free)> odb(rawOdb, git_odb_free);
    Inspection inspection(cancelled);
    HeadWalk walk{inspection, odb.get(), {}};
    git_oid head{};
    const int resolved = git_reference_name_to_id(&head, repo.get(), "HEAD");
    if (resolved == 0) {
        git_commit *rawCommit = nullptr;
        git_tree *rawTree = nullptr;
        if (git_commit_lookup(&rawCommit, repo.get(), &head) != 0 || git_commit_tree(&rawTree, rawCommit) != 0) {
            ++inspection.unavailable;
        } else {
            const std::unique_ptr<git_tree, decltype(&git_tree_free)> tree(rawTree, git_tree_free);
            if (git_tree_walk(tree.get(), GIT_TREEWALK_PRE, inspectHead, &walk) != 0 && !inspection.limited)
                ++inspection.unavailable;
        }
        git_commit_free(rawCommit);
    } else if (resolved != GIT_ENOTFOUND && resolved != GIT_EUNBORNBRANCH) {
        ++inspection.unavailable;
    }
    if (!target.bare && !inspection.stopped())
        inspectIndex(repo.get(), inspection, walk);
    auto branches = inspectBranches(repo.get(), resolved == 0 ? &head : nullptr, inspection);
    std::stable_sort(branches.begin(), branches.end(), [](const QVariant &left, const QVariant &right) {
        return left.toMap().value("date").toString() < right.toMap().value("date").toString();
    });
    std::stable_sort(inspection.large.begin(), inspection.large.end(), [](const QVariant &left, const QVariant &right) {
        return left.toMap().value("bytes").toLongLong() > right.toMap().value("bytes").toLongLong();
    });
    const auto storage = objectStorage(target.commonDirectory, inspection);
    return {{"state", "ready"}, {"large", inspection.large}, {"secrets", inspection.secrets}, {"branches", branches},
            {"storage", storage}, {"limited", inspection.limited}, {"unavailable", inspection.unavailable},
            {"skippedText", inspection.skippedText}};
}

}
