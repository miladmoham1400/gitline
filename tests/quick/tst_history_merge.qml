import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 440
    height: 480

    GitLane.Theme { id: palette }

    GitLane.RepositorySidebar {
        id: sidebar
        width: 215
        height: parent.height
        theme: palette
        repositoryId: 7
        writable: true
        historyWritable: true
        historyHead: ({id: "main-commit", branch: "main"})
        rows: [
            {label: "Local branches", heading: true},
            {name: "topic", label: "topic", local: true, commit: "topic-commit"},
            {name: "main", label: "HEAD main", local: true, head: true, commit: "main-commit"}
        ]
    }

    SignalSpy {
        id: requests
        target: sidebar
        signalName: "historyRequested"
    }

    TestCase {
        name: "HistoryMergePreview"
        when: windowShown

        function test_dragRequiresExplicitConfirmation() {
            var source = findChild(sidebar, "historyBranch:topic")
            var target = findChild(sidebar, "historyBranch:main")
            verify(source && target)
            var landing = source.mapFromItem(target, 70, target.height / 2)
            mousePress(source, 70, source.height / 2, Qt.LeftButton)
            mouseMove(source, landing.x, landing.y, 20, Qt.LeftButton)
            mouseMove(source, landing.x + 1, landing.y, 20, Qt.LeftButton)
            mouseRelease(source, landing.x + 1, landing.y, Qt.LeftButton)
            var preview = findChild(sidebar, "mergePreview")
            tryVerify(function() { return preview.visible })
            compare(preview.text, "Merge topic into main")
            compare(requests.count, 0)
            var confirm = findChild(sidebar, "confirmMerge")
            sidebar.historyHead = {id: "new-main", branch: "main"}
            compare(confirm.enabled, false)
            sidebar.historyHead = {id: "main-commit", branch: "main"}
            mouseClick(confirm)
            compare(requests.count, 1)
            var received = Array.prototype.slice.call(requests.signalArguments[0])
            compare(received, ["merge", "topic-commit", "topic", "main-commit", "main", 7])
            verify(!preview.visible)
        }
    }
}
