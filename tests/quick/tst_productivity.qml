import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 690
    height: 585

    GitLane.Workspace {
        id: workspace
        anchors.fill: parent
    }

    TestCase {
        name: "ProductivityViews"
        when: windowShown

        function test_keyboardPaletteRunsAnEnabledCommand() {
            tryVerify(function() { return workspace.viewState === "repository" })
            tryVerify(function() { return workspace.historyController.changesWritable })
            workspace.forceActiveFocus()
            keyClick(Qt.Key_P, Qt.ControlModifier | Qt.ShiftModifier)
            tryVerify(function() { return workspace.paletteOpen })
            var query = findChild(workspace, "paletteSearch")
            verify(query.activeFocus)
            query.text = "wrk chng"
            var results = findChild(workspace, "paletteResults")
            verify(results.count > 0)
            compare(results.model[0].id, "changes")
            keyClick(Qt.Key_Return)
            tryVerify(function() { return !workspace.paletteOpen && workspace.showingChanges })
        }

        function test_paletteCanOpenPreferencesAndFileInvestigation() {
            var commands = findChild(workspace, "showCommandPalette")
            mouseClick(commands)
            tryVerify(function() { return workspace.paletteOpen })
            var query = findChild(workspace, "paletteSearch")
            compare(query.activeFocus, true)
            query.text = "prfrncs"
            keyClick(Qt.Key_Return)
            tryVerify(function() { return workspace.preferencesOpen })
            var settings = findChild(workspace, "productivityPreferences")
            tryVerify(function() { return settings.visible })
            verify(findChild(settings, "setTheme:high-contrast").visible)
            keyClick(Qt.Key_Escape)
            tryVerify(function() { return !workspace.preferencesOpen })

            mouseClick(commands)
            tryVerify(function() { return workspace.paletteOpen })
            query.text = "fl hstry"
            keyClick(Qt.Key_Return)
            tryVerify(function() { return workspace.showingInvestigation })
            var path = findChild(workspace, "investigationPath")
            verify(path.hasInputFocus)
        }
    }
}
