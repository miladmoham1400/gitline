import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 450
    height: 490
    GitLane.Theme { id: palette }

    QtObject {
        id: fixture
        property bool changesWritable: true
        property bool writeError: false
        property string writeFeedback: ""
        property var repositoryTools: ({
            git: true, sparseCapability: false, worktreeCapability: false, lfsCapability: false,
            stashes: [{selector:"stash@{0}", id:"1234567890", message:"Fixture stash"}]
        })
        signal requested(string action, string value, string option, bool flag)
        function refreshRepositoryTools() {}
        function runRepositoryAction(action, value, option, flag) {
            requested(action, value, option, flag)
        }
    }

    GitLane.RepositoryTools {
        id: tools
        anchors.fill: parent
        controller: fixture
        theme: palette
    }

    SignalSpy { id: actions; target: fixture; signalName: "requested" }

    TestCase {
        name: "RepositoryToolsView"
        when: windowShown
        function test_stashConfirmationAndCapabilities() {
            var apply = findChild(tools, "applyStash")
            var drop = findChild(tools, "dropStash")
            verify(!apply.enabled)
            mouseClick(findChild(tools, "toolRow:stash@{0}"))
            compare(apply.enabled, true)
            mouseClick(drop)
            compare(actions.count, 0)
            tryCompare(drop, "label", "Confirm drop")
            waitForRendering(tools)
            mouseClick(drop)
            compare(actions.count, 1)
            compare(actions.signalArguments[0][0], "stash-drop")
            compare(actions.signalArguments[0][1], "stash@{0}")
            compare(actions.signalArguments[0][2], "1234567890")

            mouseClick(findChild(tools, "repositoryToolPage:3"))
            compare(findChild(tools, "setSparseDirectories").enabled, false)
            mouseClick(findChild(tools, "repositoryToolPage:4"))
            compare(findChild(tools, "trackLfsPattern").enabled, false)
        }
    }
}
