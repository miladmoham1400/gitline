import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

GitLane.Workspace {
    id: app
    width: 680
    height: 580

    TestCase {
        name: "WorkingChangesCommit"
        when: windowShown

        function click(name) {
            var control = null
            tryVerify(function() {
                control = findChild(app, name)
                return control && control.visible && control.enabled
            }, 10000, name)
            control.forceActiveFocus()
            verify(control.activeFocus)
            keyClick(Qt.Key_Return)
        }

        function staged(count) {
            tryVerify(function() {
                return !appViewModel.changesBusy && appViewModel.stagedFiles.length === count
            }, 10000)
        }

        function test_createsBranchThroughSidebar() {
            click("newBranchButton")
            var name = findChild(app, "refNameInput")
            verify(name && name.activeFocus)
            name.text = "quick-sidebar"
            click("saveRefButton")
            tryVerify(function() {
                if (appViewModel.changesBusy)
                    return false
                var rows = appViewModel.sidebarRows
                for (var i = 0; i < rows.length; ++i)
                    if (rows[i].name === "quick-sidebar")
                        return true
                return false
            }, 10000)
        }

        function test_remotePanelOffersKeyboardCloneFields() {
            click("showRemoteButton")
            click("remoteCloneTab")
            var source = findChild(app, "cloneSource")
            var destination = findChild(app, "cloneDestination")
            verify(source.visible && destination.visible)
            source.forceActiveFocus()
            verify(source.activeFocus)
            var cloneButton = findChild(app, "cloneRepositoryButton")
            verify(!cloneButton.enabled)
            app.forceActiveFocus()
            app.remotePanelOpen = false
        }

        function test_stageToCommitAndAmend() {
            click("showWorkingChanges")
            var message = findChild(app, "commitMessageInput")
            verify(message !== null)
            tryCompare(message, "text", "Template subject\n# template comment\n", 10000)
            click("stageFileButton")
            staged(1)
            compare(commitFixture.indexText(), "first edit\n")

            verify(commitFixture.writeWorking("second edit\n"))
            tryVerify(function() { return appViewModel.unstagedFiles.length === 1 }, 10000)
            click("unstageFileButton")
            staged(0)
            compare(commitFixture.indexText(), "base\n")
            compare(commitFixture.workingText(), "second edit\n")

            click("stageFileButton")
            staged(1)
            verify(commitFixture.writeWorking("uncommitted edit\n"))
            tryVerify(function() { return appViewModel.unstagedFiles.length === 1 }, 10000)
            click("commitChangesButton")
            tryCompare(appViewModel, "writeError", true, 10000)
            staged(1)
            verify(commitFixture.hookRan())
            compare(commitFixture.commitCount(), 1)
            compare(commitFixture.indexText(), "second edit\n")
            compare(commitFixture.workingText(), "uncommitted edit\n")
            compare(message.text, "Template subject\n# template comment\n")

            verify(commitFixture.allowCommit())
            click("commitChangesButton")
            staged(0)
            compare(commitFixture.headMessage(), "Template subject")
            compare(commitFixture.committedText(), "second edit\n")
            compare(commitFixture.workingText(), "uncommitted edit\n")
            tryCompare(message, "text", "Template subject\n# template comment\n", 10000)
            compare(commitFixture.commitCount(), 2)

            click("amendCommitButton")
            tryVerify(function() { return message.text.trim() === "Template subject" }, 10000)
            message.forceActiveFocus()
            message.selectAll()
            keyClick(Qt.Key_Backspace)
            message.insert(0, "Amended message")
            click("commitChangesButton")
            tryVerify(function() { return !appViewModel.changesBusy && !appViewModel.amending }, 10000)
            compare(commitFixture.headMessage(), "Amended message")
            compare(commitFixture.committedText(), "second edit\n")
            compare(commitFixture.workingText(), "uncommitted edit\n")
            compare(commitFixture.commitCount(), 2)

            click("reviewUnstagedButton")
            tryVerify(function() { return appViewModel.patchDetails.state === "text" }, 10000)
            click("switchPatchDirection")
            tryVerify(function() {
                return appViewModel.patchDetails.action === 2 && appViewModel.patchDetails.state === "text"
            }, 10000)
            click("patchHunkRow")
            click("applyPatchHunk")
            tryVerify(function() {
                return !appViewModel.changesBusy && appViewModel.unstagedFiles.length === 0
            }, 10000)
            compare(commitFixture.workingText(), "second edit\n")
            click("undoDiscardButton")
            tryVerify(function() {
                return !appViewModel.changesBusy && appViewModel.unstagedFiles.length === 1
            }, 10000)
            compare(commitFixture.workingText(), "uncommitted edit\n")
        }
    }
}
