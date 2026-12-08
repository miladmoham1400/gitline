import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 680
    height: 580

    GitLane.Theme { id: palette }

    QtObject {
        id: fixture
        property bool historyWritable: true
        property var historyHead: ({id: "tip", branch: "topic"})
        property var splitPreview: ({
            head: "tip", branch: "topic", commit: "original", subject: "Combined",
            paths: ["file-a.txt", "file-b.txt"], descendants: [{id: "later", subject: "Later change"}]
        })
        signal requested(var paths, string first, string second)
        function runSplit(paths, first, second) { requested(paths, first, second) }
    }

    GitLane.SplitPlanner {
        id: planner
        anchors.fill: parent
        controller: fixture
        theme: palette
    }

    SignalSpy { id: writes; target: fixture; signalName: "requested" }
    SignalSpy { id: closes; target: planner; signalName: "closed" }

    TestCase {
        name: "SplitCommitView"
        when: windowShown

        function test_previewConfirmationAndCancel() {
            var confirm = findChild(planner, "confirmSplit")
            var path = findChild(planner, "splitPath:file-a.txt")
            tryVerify(function() { return !!path })
            findChild(planner, "splitSecondMessage").text = "Remaining change"
            verify(!confirm.enabled)
            mouseClick(path)
            compare(planner.firstPaths.length, 1)
            verify(confirm.enabled)
            fixture.historyHead = {id: "new-tip", branch: "topic"}
            verify(!confirm.enabled)
            fixture.historyHead = {id: "tip", branch: "topic"}
            planner.openPlanner()
            keyClick(Qt.Key_Escape)
            compare(closes.count, 1)
            compare(writes.count, 0)
            planner.applyModelSplit({firstPaths: ["file-a.txt"], firstMessage: "Suggested first",
                                     secondMessage: "Suggested second"})
            compare(writes.count, 0)
            compare(findChild(planner, "splitFirstMessage").text, "Suggested first")
            compare(findChild(planner, "splitSecondMessage").text, "Suggested second")
            mouseClick(confirm)
            compare(writes.count, 1)
            compare(writes.signalArguments[0][0][0], "file-a.txt")
            compare(writes.signalArguments[0][1], "Suggested first")
            compare(writes.signalArguments[0][2], "Suggested second")
        }
    }
}
