# Getting Started with GitLane

Start here when taking a turn, whether you are a contributor or an AI assistant. The [project status](STATUS.md) shows the current owner, latest handoff, and next step. The [task plan](docs/tasks.md) defines the scope and acceptance criteria for each task. The [product spec](docs/product-spec.md) is the reference draft. Its proposals and open choices are tracked in the [decision log](docs/decisions.md).

## Setup

Git and a text editor are enough for the first turn. Run these commands from the repository root:

    git --version
    git status -sb
    git remote -v
    git log -5 --oneline

Before the first commit, the Git log command will report that there is no history. If the origin remote is configured, run git fetch origin to check the latest state of the shared branch. Make sure your checkout has the latest handoff before starting. Preserve any local changes from the previous contributor and coordinate with them.

The expected implementation tools are a C++20 compiler, CMake, Qt 6 with Qt Quick and test tools, the dependency manager, libgit2, and system Git. GL-001 confirms those choices. GL-002 records the tool versions and the installation, build, and test commands for each platform here. The relevant tasks add QtKeychain and packaging tools.

## Graphify (optional)

Graphify helps contributors and AI assistants explore code structure and dependencies. Install the tested CLI version once per workstation:

    pipx install graphifyy==0.9.72
    graphify --version

To install its Codex skill, run:

    graphify install --platform codex

From the repository root, ask the assistant to run the Graphify skill to generate the initial graph. Once code is present, refresh the code graph and query it with:

    graphify update .
    graphify query "Where is the Git write queue implemented?"

Use the skill for semantic updates to documents. Check graph findings against the current source, and use [STATUS.md](STATUS.md) for task ownership and progress. Generated files in graphify-out/ stay local. The tool is optional for contributors and is separate from application builds, CI, and installers.

## Taking a Turn and Resuming Work

1. Coordinate your turn with the team. Read the task ID, latest handoff, Git history, and relevant files. If you have an active task, resume from its recorded next step. Get an explicit handoff if someone else owns the task. If the current task is BLOCKED, address that task's blocker first.
2. When there is no active task, take the first TODO whose prerequisites are DONE. Before changing code, mark it IN_PROGRESS in STATUS.md and record the owner, branch, and next step. Announce ownership in the shared team channel. Coordinate ownership with the team because a status file in a local checkout cannot reserve the task across checkouts.
3. Before adding a file or feature, review the existing implementation, tests, and handoff. Work within the active task's scope. Record out-of-scope work under a new task ID with its dependencies.
4. When stopping, record the changed files, commands actually run and their results, remaining work, blockers, and the first step for the next turn. Commit work that is ready to hand off and make it available on the shared branch according to the team's workflow. Record an existing progress commit ID when available.
5. Before marking a task DONE, verify its acceptance criteria with evidence, update the status and handoff, and release the active task. Record why any check could not run and leave its criterion open. Hand off unfinished work under the same task ID with its next step.

## Implementation Rules

- QML accesses the application through ViewModels. Git and network work run off the UI thread.
- Mutations go through the repository's write queue. Verify recovery before enabling a destructive action. Backup refs preserve commit history. Verify index and working-tree preservation separately.
- Evaluate design, responsiveness, and package size from the first build. For visible UI changes, check small window sizes, keyboard focus, and empty, error, and loading states.
