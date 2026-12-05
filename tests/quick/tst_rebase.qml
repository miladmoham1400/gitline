import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 690
    height: 490

    GitLane.Theme { id: palette }

    QtObject {
        id: fixture
        property bool historyWritable: true
        property var historyHead: ({id: "topic-commit", branch: "topic"})
        property var rebasePreview: ({
            branch: "topic", head: "topic-commit", upstream: "main", onto: "main-commit",
            prediction: {state: "conflict", commit: "id-first", paths: ["tracked.txt"]},
            commits: [{id:"id-first", subject:"First", message:"First"},
                      {id:"id-second", subject:"Second", message:"Second"}]
        })
        property var rebasePrediction: ({})
        signal requested(bool interactive, var items)
        function previewRebaseOrder(order) {
            rebasePrediction = {state: "clean", order: order.join(" ")}
        }
        function runRebase(interactive, items) { requested(interactive, items) }
    }

    GitLane.RepositorySidebar {
        id: sidebar
        width: 212
        height: parent.height
        theme: palette
        historyWritable: true
        rebaseWritable: true
        historyHead: fixture.historyHead
        rows: [
            {label: "Local branches", heading: true},
            {name: "topic", label: "HEAD topic", head: true, local: true, commit: "topic-commit"},
            {name: "main", label: "main", local: true, commit: "main-commit"}
        ]
        onRebaseRequested: planner.visible = true
    }

    GitLane.RebasePlanner {
        id: planner
        anchors.left: sidebar.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        theme: palette
        controller: fixture
        visible: false
    }

    SignalSpy { id: opened; target: sidebar; signalName: "rebaseRequested" }
    SignalSpy { id: submitted; target: fixture; signalName: "requested" }

    TestCase {
        name: "RebasePlannerView"
        when: windowShown

        function drag(source, target) {
            var landing = source.mapFromItem(target, 10, target.height / 2)
            mousePress(source, 10, source.height / 2, Qt.LeftButton)
            mouseMove(source, landing.x, landing.y, 20, Qt.LeftButton)
            mouseMove(source, landing.x + 1, landing.y, 20, Qt.LeftButton)
            mouseRelease(source, landing.x + 1, landing.y, Qt.LeftButton)
        }

        function test_autosquashShowsSuggestedOrder() {
            var original = fixture.rebasePreview
            var preview = Object.assign({}, original)
            preview.autosquash = [{id: "id-second", action: "pick"}, {id: "id-first", action: "fixup"}]
            fixture.rebasePreview = preview
            planner.visible = true
            mouseClick(findChild(planner, "suggestAutosquash"))
            compare(planner.currentOrder, "id-second id-first")
            verify(planner.interactive)
            compare(submitted.count, 0)
            planner.visible = false
            fixture.rebasePreview = original
        }

        function test_sidebarPreviewAndCommitReorder() {
            drag(findChild(sidebar, "historyBranch:topic"), findChild(sidebar, "historyBranch:main"))
            tryCompare(opened, "count", 1)
            compare(opened.signalArguments[0][0], "refs/heads/main")
            verify(planner.visible)
            verify(findChild(planner, "rebaseRefPreview").text.indexOf("topic") >= 0)
            compare(submitted.count, 0)
            var prediction = findChild(planner, "rebaseConflictPrediction")
            verify(prediction.text.indexOf("First predicted conflict") === 0)
            mouseClick(findChild(planner, "toggleInteractiveRebase"))
            drag(findChild(planner, "rebaseDrag:id-second"), findChild(planner, "rebaseRow:id-first"))
            tryCompare(planner, "selectedId", "id-second")
            compare(planner.selectedRow, 0)
            compare(prediction.text, "The replay order changed.")
            mouseClick(findChild(planner, "recheckRebaseConflicts"))
            compare(prediction.text, "No conflicts detected in the isolated preview.")
            mouseClick(findChild(planner, "rebaseAction:reword"))
            var editor = findChild(planner, "rebaseMessage")
            tryVerify(function() { return editor.visible && editor.activeFocus })
            editor.text = "Updated message"
            var confirm = findChild(planner, "confirmRebase")
            fixture.historyHead = {id: "changed", branch: "topic"}
            compare(confirm.enabled, false)
            fixture.historyHead = {id: "topic-commit", branch: "topic"}
            mouseClick(confirm)
            compare(submitted.count, 1)
            var submittedPlan = submitted.signalArguments[0][1]
            compare(submitted.signalArguments[0][0], true)
            compare(submittedPlan[0].id, "id-second")
            compare(submittedPlan[0].action, "reword")
            compare(submittedPlan[0].message, "Updated message")
            compare(submittedPlan[1].id, "id-first")
        }
    }
}
