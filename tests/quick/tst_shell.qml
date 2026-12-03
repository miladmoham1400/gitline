import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 1280
    height: 800

    GitLane.Shell {
        id: shell
        width: 900
        height: 600
        backendVersion: "1.9.7"
    }

    TestCase {
        name: "GitLaneShell"

        function test_displaysAndUpdatesBackendVersion() {
            var label = findChild(shell, "backendLabel")
            verify(label !== null)
            compare(label.text, "libgit2 1.9.7")
            shell.backendVersion = "1.9.8"
            compare(label.text, "libgit2 1.9.8")
        }

        function test_workspaceStates() {
            var heading = findChild(shell, "workspaceStateHeading")
            compare(heading.text, "No repository open")
            shell.viewState = "loading"
            compare(heading.text, "Opening repository…")
            shell.viewState = "error"
            compare(heading.text, "Repository unavailable")
            shell.viewState = Qt.binding(function() { return shell.designPreview ? "ready" : "empty" })
        }

        function test_openPathIsForwarded() {
            var input = findChild(shell, "repositoryPathInput")
            verify(input !== null)
            var requestedPath = ""
            function receive(path) { requestedPath = path }
            shell.repositoryOpenRequested.connect(receive)
            input.text = "/workspace/repo with spaces"
            input.accepted()
            compare(requestedPath, "/workspace/repo with spaces")
            compare(input.text, "")
            shell.repositoryOpenRequested.disconnect(receive)
        }

        function test_liveWorkingChangesStates() {
            shell.repositoryPath = "/workspace/repository"
            shell.viewState = "repository"
            shell.width = 680
            shell.workingStatusState = "loading"
            var button = findChild(shell, "showWorkingChanges")
            button.triggered()
            var changes = findChild(shell, "workingChanges")
            verify(changes.visible)
            var status = findChild(changes, "workingChangesState")
            compare(status.text, "Reading working tree…")
            shell.workingStatusState = "ready"
            compare(status.text, "No working changes.")
            shell.stagedFiles = [{path: "docs/changed.md", kind: "M"}]
            shell.unstagedFiles = [{path: "src/added.cpp", kind: "A"}]
            tryVerify(function() { return !status.visible })
            tryCompare(findChild(changes, "StagedStatusHeading"), "text", "Staged · 1")
            tryCompare(findChild(changes, "UnstagedStatusHeading"), "text", "Unstaged · 1")
            shell.workingStatusState = "error"
            compare(status.text, "Could not read working tree status.")
            shell.showingChanges = false
            shell.repositoryPath = ""
            shell.viewState = Qt.binding(function() { return shell.designPreview ? "ready" : "empty" })
            shell.width = 900
        }

        function test_sidebarAdaptsToNarrowWorkspace() {
            var sidebar = findChild(shell, "repositorySidebar")
            shell.designPreview = true
            shell.width = 1280
            compare(sidebar.visible, true)
            shell.width = 760
            compare(sidebar.visible, false)
            shell.width = 900
            shell.designPreview = false
        }
    }
}
