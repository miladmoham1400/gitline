#pragma once

#include <memory>
#include <string>
#include <vector>

namespace gitlane::core {

enum class HeadState { Branch, Detached, Unborn, Unavailable };

struct RepositoryHead
{
    HeadState state = HeadState::Unavailable;
    std::string name;
    std::string id;
    std::string upstreamRemote;
    std::string upstreamBranch;
};

enum class RefKind { Local, Remote, Tag, Stash };
enum class RepositoryOperation { None, Merge, Rebase, CherryPick, Revert, Other };

struct RepositoryRef
{
    RefKind kind;
    std::string name;
    std::string id;
    std::string directId;
};

struct WorkingTreeStatus;
struct GraphWindow;

struct RepositorySnapshot
{
    std::string directory;
    std::string gitDirectory;
    std::string commonDirectory;
    bool bare = false;
    RepositoryHead head;
    std::vector<RepositoryRef> refs;
    std::vector<std::string> remotes;
    RepositoryOperation operation = RepositoryOperation::None;
    // Unavailable until the status and graph producers fill these cache entries.
    std::shared_ptr<const WorkingTreeStatus> status;
    std::shared_ptr<const GraphWindow> graph;
};

// Each call owns its repository and references on the calling thread.
// A missing snapshot means the directory could not be opened or read.
std::shared_ptr<const RepositorySnapshot> readRepository(
    const std::string &utf8Path, const RepositorySnapshot *previous = nullptr,
    bool refreshHead = true, bool refreshRefs = true);

bool hasRemote(const std::string &directory, const std::string &name);
bool validLocalRefName(const std::string &name, bool tag);
std::string readCommitTemplatePath(const std::string &directory);
std::string readCommitMessage(const std::string &directory, const std::string &id);

} // namespace gitlane::core
