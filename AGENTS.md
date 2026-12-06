# Getting Started with GitLane

Start here when taking a turn, whether you are a contributor or an AI assistant. The [project status](STATUS.md) shows the current owner, latest handoff, and next step. The [task plan](docs/tasks.md) defines the scope and acceptance criteria for each task. The [product spec](docs/product-spec.md) is the reference draft. Its proposals and open choices are tracked in the [decision log](docs/decisions.md).

## Setup

Git and a text editor are enough for the first turn. Run these commands from the repository root:

    git --version
    git status -sb
    git remote -v
    git log -5 --oneline

Before the first commit, the Git log command will report that there is no history. If the origin remote is configured, run git fetch origin to check the latest state of the shared branch. Make sure your checkout has the latest handoff before starting. Preserve any local changes from the previous contributor and coordinate with them.

### Build and test GitLane

Use Qt **5.14.2** with its bundled qmake and Qt Quick Test, a C++17 compiler, libgit2 **1.9.7**, Python **3.12** for setup, and Git. The app builds with qmake. CMake **3.31.6** builds the pinned libgit2 and QtKeychain SDKs. Git CLI features require system Git 2.43 or newer.

Install the setup tools into an activated Python virtual environment:

    python -m pip install aqtinstall==3.3.0 cmake==3.31.6

Choose the SDK and compiler for the host:

| Host | SDK command after activating the environment | Build tools |
| --- | --- | --- |
| Linux x86_64 | `aqt install-qt linux desktop 5.14.2 gcc_64 -O ~/Qt` | GCC, GNU Make, OpenGL headers, and Qt platform runtime libraries |
| Windows x64 | `aqt install-qt windows desktop 5.14.2 win64_msvc2017_64 -O C:/Qt` | Visual Studio 2022 Desktop development with C++, use the x64 Native Tools Command Prompt |
| macOS Apple Silicon | `aqt install-qt mac desktop 5.14.2 clang_64 -O ~/Qt` | Xcode command-line tools and Rosetta 2. The archived Qt SDK and executable are x86_64. Build an x86_64 executable and run it under Rosetta 2 on Apple Silicon. This is the approved macOS configuration for GL-002. |

On Ubuntu 24.04, install the same libraries as the Linux CI job:

    sudo apt-get install build-essential libgl-dev libxkbcommon-x11-0 libxcb-xinerama0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0 libsecret-1-dev

On Linux or macOS, run these commands from the repository root. Set `qt_arch` to `gcc_64` on Linux or `clang_64` on macOS:

    qt_arch=gcc_64
    export PATH="$HOME/Qt/5.14.2/$qt_arch/bin:$PATH"
    export GITLANE_LIBGIT2_PREFIX="$PWD/build/deps/libgit2"
    python tools/build-libgit2.py "$GITLANE_LIBGIT2_PREFIX"
    export GITLANE_QTKEYCHAIN_PREFIX="$PWD/build/deps/qtkeychain"
    python tools/build-qtkeychain.py "$GITLANE_QTKEYCHAIN_PREFIX"
    mkdir -p build
    cd build
    qmake ../gitlane.pro CONFIG+=release CONFIG-=debug
    make -j2
    export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
    bin/gitlane-core-test
    bin/gitlane-quick-test -input ../tests/quick
    bin/gitlane --smoke
    unset QT_QPA_PLATFORM QT_QUICK_BACKEND
    bin/gitlane

On Windows, start in the repository root in an x64 Native Tools Command Prompt with the setup environment activated:

    set "PATH=C:\Qt\5.14.2\msvc2017_64\bin;%PATH%"
    set "GITLANE_LIBGIT2_PREFIX=%CD%\build\deps\libgit2"
    python tools\build-libgit2.py "%GITLANE_LIBGIT2_PREFIX%"
    set "GITLANE_QTKEYCHAIN_PREFIX=%CD%\build\deps\qtkeychain"
    python tools\build-qtkeychain.py "%GITLANE_QTKEYCHAIN_PREFIX%"
    set "PATH=%GITLANE_LIBGIT2_PREFIX%\bin;%PATH%"
    cd build
    qmake ..\gitlane.pro CONFIG+=release CONFIG-=debug
    nmake
    set QT_QPA_PLATFORM=offscreen
    set QT_QUICK_BACKEND=software
    bin\gitlane-core-test.exe
    bin\gitlane-quick-test.exe -input ..\tests\quick
    bin\gitlane.exe --smoke
    set QT_QPA_PLATFORM=
    set QT_QUICK_BACKEND=
    bin\gitlane.exe

The SDK helper builds libgit2 for local reads. Open existing repositories from the path field, or launch GitLane with `--repository "/path/to/repository"`. Repeat the option to open several tabs. Each tab owns the HEAD, refs, stash, and operation snapshot for its worktree. The refs sidebar preference is stored independently per canonical worktree under the application's `repositories` config directory. History uses cached windows of up to 2,048 rows. Use Older or Newer to navigate. Graph ordering runs on the repository worker. When a Git commit-graph index is available, system Git supplies bounded child-before-parent pages and libgit2 reads the commit data. The native fallback streams a single-tip linear prefix and uses libgit2 topological ordering for the remaining history. One older page is prefetched for the active tab. The history list reads the current page through a QAbstractListModel and renders visible lanes in a QQuickItem. Select a row by clicking it or use the arrow keys, Page Up, Page Down, Home, and End. The detail pane compares a merge with its first parent and a root commit with an empty tree. Click a changed file to open its diff and select Inline or Side by side. Whitespace options keep exact changes, ignore changes in spacing amount, or ignore all whitespace. The preview limits text to 512 KiB per side and 6,000 changed/context lines. Binary comparisons show blob IDs and sizes. PNG, JPEG, GIF, and BMP previews are bounded to 4 MiB and 16 megapixels per side. An oversized file still shows its metadata. GL-010 populates working-tree status. Run `python tests/smoke_repository.py build/bin/gitlane` (use `build/bin/gitlane.exe` on Windows) to verify HEAD rendering against temporary repositories.

GitLane looks up Git on PATH unless an executable is provided with `--git-executable` or the `gitExecutable` string in `settings.json` in Qt's application config directory. On Linux this is normally `~/.config/GitLane/settings.json` or the equivalent under `XDG_CONFIG_HOME`. Use a full path to the executable. CLI actions require Git 2.43 or later. Repository reads remain available through libgit2.

Keep Git and network work off the UI thread. Startup reads and Git capability probes run on a worker, with queued delivery to the ViewModel. The Git CLI service emits raw output for consumers. Its diagnostics use fixed messages that exclude paths, arguments, credentials, settings, and subprocess output. The write queue runs Git mutations on a worker. Product write actions and hosting features belong to later tasks.

Use the [history benchmark instructions](docs/history-benchmark.md) to reproduce GL-009 performance measurements.
Use the [working tree refresh benchmark](docs/refresh-benchmark.md) for the GL-010 timing and race tests.
Use the [write operation contract](docs/write-queue.md) and [recovery requirements](docs/recovery.md) when adding a Git mutation.
Use the [staging workflow](docs/staging.md) to verify whole-file staging, templates, hooks, and commits.
Use the [GitHub hosting guide](docs/github-hosting.md) and [GitLab hosting guide](docs/gitlab-hosting.md) for credential, network, and provider verification.
Use the [patch review workflow](docs/patches.md) for whole-file and partial changes.
Use the [history operations workflow](docs/history-operations.md) for protected merge, cherry-pick, revert, reset, and range comparisons.
Use the [conflict editor workflow](docs/conflict-editor.md) for staging resolutions and continuing or aborting operations.
Use the [rebase workflow](docs/rebase.md) for standard and interactive rebase, conflict continuation, and recovery.
Use the [Recovery workflow and action coverage](docs/recovery.md) when recovering an interrupted operation or adding a destructive action.
Use the [repository tools workflow](docs/repository-tools.md) for stash, worktrees, submodules, sparse checkout, and Git LFS.
Use the [repository health workflow](docs/repository-health.md) for local scans and maintenance planning.
Use the [productivity workflow](docs/productivity.md) for the command palette, profiles, Git Flow, and file inspection.
Use the [v0.5 Linux release notes](docs/release-v0.5.md) for the tested source revision, checksum, release gate, and package measurements.
Use the [branch and tag workflow](docs/refs.md) to verify ref management and recovery.
Use the [remote workflow](docs/remotes.md) to verify remote operations and force-push leases.
Use the [v0.1 packaging workflow](docs/release-v0.1.md) to build and verify releases.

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
2. When there is no active task, take the first TODO whose prerequisites are DONE. Fetch origin, switch to main, and fast-forward it to origin/main. Create the new task branch from that updated main. For example, use `git switch -c codex/gl-003` when starting GL-003. Before changing code, mark the task IN_PROGRESS in STATUS.md and record the owner, branch, and next step. Announce ownership in the shared team channel.
3. Before adding a file or feature, review the existing implementation, tests, and handoff. Work within the active task's scope. Record out-of-scope work under a new task ID with its dependencies.
4. When stopping with work unfinished, record the changed files, commands actually run and their results, remaining work, blockers, and the first step for the next turn. Commit and share the progress on the existing task branch. The next contributor resumes that branch under the same task ID.
5. At completion, verify the task's acceptance criteria, mark it DONE in STATUS.md, record the handoff, and commit the final changes on the task branch. Merge that branch into main, push main, and verify that origin/main contains the completed task. Follow the repository's merge requirements if main is protected. Start the next task only after the merge, on a fresh branch created from the updated main.

## Implementation Rules

- QML accesses the application through ViewModels. Git and network work run off the UI thread.
- Mutations go through the repository's write queue. Verify recovery before enabling a destructive action. Backup refs preserve commit history. Verify index and working-tree preservation separately.
- Evaluate design, responsiveness, and package size from the first build. For visible UI changes, check small window sizes, keyboard focus, and empty, error, and loading states.
