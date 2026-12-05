#include "file_diff.h"

#include "git_reader_private.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <string_view>

namespace gitlane::core {
namespace {

using Blob = std::unique_ptr<git_blob, decltype(&git_blob_free)>;
constexpr std::size_t textLimit = 512 * 1024;
constexpr std::size_t imageLimit = 4 * 1024 * 1024;
constexpr std::size_t lineLimit = 6000;
constexpr std::size_t lineBytes = 4096;

bool lookupBlob(Blob &blob, DiffSide &side, git_repository *repository,
                git_commit *commit, const std::string &path)
{
    if (path.empty())
        return true;
    if (!commit)
        return false;

    git_tree *rawTree = nullptr;
    if (git_commit_tree(&rawTree, commit) != 0)
        return false;
    const std::unique_ptr<git_tree, decltype(&git_tree_free)> tree(rawTree, git_tree_free);
    git_tree_entry *rawEntry = nullptr;
    if (git_tree_entry_bypath(&rawEntry, tree.get(), path.c_str()) != 0)
        return false;
    const std::unique_ptr<git_tree_entry, decltype(&git_tree_entry_free)> entry(rawEntry, git_tree_entry_free);
    const auto *oid = git_tree_entry_id(entry.get());
    side.id = detail::oidText(oid);
    if (git_tree_entry_type(entry.get()) == GIT_OBJECT_COMMIT)
        return true; // Gitlink: report the object identity without loading another repository.
    if (git_tree_entry_type(entry.get()) != GIT_OBJECT_BLOB)
        return false;

    git_odb *rawOdb = nullptr;
    if (git_repository_odb(&rawOdb, repository) != 0)
        return false;
    const std::unique_ptr<git_odb, decltype(&git_odb_free)> odb(rawOdb, git_odb_free);
    git_object_t type;
    if (git_odb_read_header(&side.size, &type, odb.get(), oid) != 0)
        return false;

    if (side.size > imageLimit)
        return true;

    git_blob *rawBlob = nullptr;
    if (git_blob_lookup(&rawBlob, repository, oid) != 0)
        return false;
    blob.reset(rawBlob);
    return true;
}

bool imageName(const std::string &path)
{
    const auto dot = path.rfind('.');
    if (dot == std::string::npos)
        return false;
    auto extension = path.substr(dot + 1);
    for (auto &character : extension) {
        if (character >= 'A' && character <= 'Z')
            character += 'a' - 'A';
    }
    return extension == "png" || extension == "jpg" || extension == "jpeg"
        || extension == "gif" || extension == "bmp";
}

void saveImage(DiffSide &side, git_blob *blob, const std::string &path)
{
    if (blob && side.size != 0 && imageName(path))
        side.imageBytes.assign(static_cast<const char *>(git_blob_rawcontent(blob)), side.size);
}

std::string lineText(const git_diff_line &line)
{
    std::string_view text(line.content, line.content_len);
    if (!text.empty() && text.back() == '\n')
        text.remove_suffix(1);
    if (!text.empty() && text.back() == '\r')
        text.remove_suffix(1);
    if (text.size() <= lineBytes)
        return std::string(text);
    std::size_t end = lineBytes;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
        --end;
    return std::string(text.substr(0, end)) + "...";
}

} // namespace

FileDiff readFileDiff(const std::string &directory, const std::string &commitId,
                      const std::string &oldPath, const std::string &newPath, Whitespace whitespace,
                      const std::string &baseId)
{
    detail::Libgit2Session library;
    git_oid oid{};
    if (!library.initialized || commitId.size() != GIT_OID_SHA1_HEXSIZE
        || git_oid_fromstr(&oid, commitId.c_str()) != 0 || (oldPath.empty() && newPath.empty()))
        return {};

    git_repository *rawRepository = nullptr;
    if (git_repository_open(&rawRepository, directory.c_str()) != 0)
        return {};
    const std::unique_ptr<git_repository, decltype(&git_repository_free)>
        repository(rawRepository, git_repository_free);
    git_commit *rawCommit = nullptr;
    if (git_commit_lookup(&rawCommit, repository.get(), &oid) != 0)
        return {};
    const std::unique_ptr<git_commit, decltype(&git_commit_free)> commit(rawCommit, git_commit_free);
    std::unique_ptr<git_commit, decltype(&git_commit_free)> parent(nullptr, git_commit_free);
    if (!oldPath.empty()) {
        git_commit *rawParent = nullptr;
        if (baseId.empty()) {
            if (git_commit_parent(&rawParent, commit.get(), 0) != 0)
                return {};
        } else if (baseId.size() != GIT_OID_SHA1_HEXSIZE || git_oid_fromstr(&oid, baseId.c_str()) != 0
                   || git_commit_lookup(&rawParent, repository.get(), &oid) != 0) {
            return {};
        }
        parent.reset(rawParent);
    }

    FileDiff result;
    Blob before(nullptr, git_blob_free);
    Blob after(nullptr, git_blob_free);
    if (!lookupBlob(before, result.before, repository.get(), parent.get(), oldPath)
        || !lookupBlob(after, result.after, repository.get(), commit.get(), newPath))
        return {};
    if (result.before.size > imageLimit || result.after.size > imageLimit) {
        result.state = DiffState::Large;
        return result;
    }
    if ((before && git_blob_is_binary(before.get())) || (after && git_blob_is_binary(after.get()))
        || (!before && !oldPath.empty()) || (!after && !newPath.empty())) {
        result.state = DiffState::Binary;
        saveImage(result.before, before.get(), oldPath);
        saveImage(result.after, after.get(), newPath);
        return result;
    }
    if (result.before.size > textLimit || result.after.size > textLimit) {
        result.state = DiffState::Large;
        return result;
    }

    git_diff_options options = GIT_DIFF_OPTIONS_INIT;
    options.context_lines = 3;
    if (whitespace == Whitespace::IgnoreAmount)
        options.flags |= GIT_DIFF_IGNORE_WHITESPACE_CHANGE;
    else if (whitespace == Whitespace::IgnoreAll)
        options.flags |= GIT_DIFF_IGNORE_WHITESPACE;
    git_patch *rawPatch = nullptr;
    if (git_patch_from_blobs(&rawPatch, before.get(), oldPath.c_str(), after.get(), newPath.c_str(), &options) != 0)
        return {};
    const std::unique_ptr<git_patch, decltype(&git_patch_free)> patch(rawPatch, git_patch_free);
    const auto *delta = git_patch_get_delta(patch.get());
    if (delta && (delta->flags & GIT_DIFF_FLAG_BINARY)) {
        result.state = DiffState::Binary;
        saveImage(result.before, before.get(), oldPath);
        saveImage(result.after, after.get(), newPath);
        return result;
    }
    result.state = DiffState::Text;

    std::size_t count = 0;
    for (std::size_t i = 0; i < git_patch_num_hunks(patch.get()); ++i) {
        const git_diff_hunk *header = nullptr;
        std::size_t lines = 0;
        if (git_patch_get_hunk(&header, &lines, patch.get(), i) != 0)
            return {};
        DiffHunk hunk{std::string(header->header, header->header_len), {}};
        for (std::size_t j = 0; j < lines; ++j) {
            if (count == lineLimit) {
                result.truncated = true;
                break;
            }
            const git_diff_line *line = nullptr;
            if (git_patch_get_line_in_hunk(&line, patch.get(), i, j) != 0)
                return {};
            hunk.lines.push_back({line->origin, line->old_lineno, line->new_lineno, lineText(*line)});
            ++count;
        }
        if (!hunk.lines.empty())
            result.hunks.push_back(std::move(hunk));
        if (result.truncated)
            break;
    }
    return result;
}

} // namespace gitlane::core
