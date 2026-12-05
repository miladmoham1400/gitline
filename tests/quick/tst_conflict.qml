import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 440
    height: 490

    GitLane.Theme { id: palette }

    QtObject {
        id: fixture
        property var conflictPaths: ["src/item.cpp"]
        property var conflictDetails: ({
            path: "src/item.cpp", paths: ["src/item.cpp"], text: true,
            sides: [{path:"src/item.cpp", present:true}, {path:"src/item.cpp", present:true}, {path:"src/item.cpp", present:true}],
            hunks: [{base:"old", ours:"one", theirs:"two"}]
        })
        property bool conflictPending: false
        property string conflictOperation: "merge"
        property bool changesWritable: true
        property bool writeError: false
        property string writeFeedback: ""
        signal submitted(int side, var choices, string edited, bool manual, string destination)
        signal finishing(bool abort)
        function conflictDraft(choices) { return choices[0] === 3 ? "one\ntwo" : "one" }
        function openConflict(path) {}
        function resolveConflict(side, choices, edited, manual, destination) {
            submitted(side, choices, edited, manual, destination)
        }
        function finishConflictOperation(abort) { finishing(abort) }
    }

    GitLane.ConflictEditor {
        id: editor
        anchors.fill: parent
        theme: palette
        controller: fixture
    }

    SignalSpy { id: submissions; target: fixture; signalName: "submitted" }
    SignalSpy { id: finish; target: fixture; signalName: "finishing" }

    TestCase {
        name: "ConflictEditorView"
        when: windowShown

        function test_acceptBothAndGateContinue() {
            var stage = findChild(editor, "stageConflictResult")
            var next = findChild(editor, "continueConflictOperation")
            var abort = findChild(editor, "abortConflictOperation")
            compare(stage.enabled, false)
            compare(next.enabled, false)
            mouseClick(findChild(editor, "acceptConflict3"))
            compare(stage.enabled, true)
            mouseClick(stage)
            compare(submissions.count, 1)
            compare(submissions.signalArguments[0][0], -1)
            compare(submissions.signalArguments[0][1][0], 3)
            compare(submissions.signalArguments[0][4], "src/item.cpp")
            mouseClick(abort)
            compare(finish.count, 0)
            mouseClick(abort)
            compare(finish.count, 1)
            compare(finish.signalArguments[0][0], true)
            fixture.conflictPaths = []
            compare(next.enabled, true)
            mouseClick(next)
            compare(finish.count, 2)
            compare(finish.signalArguments[1][0], false)
        }
    }
}
