import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 380
    height: 330

    GitLane.Theme { id: palette }
    QtObject {
        id: client
        property var state: ({
            previewId: "review", destination: "http://127.0.0.1:8080/v1/chat/completions",
            payload: '{"message":"fixture diff"}'
        })
        property int sends: 0

        function confirm(id) {
            if (id !== "review") return
            sends++
            state = {completedReview: id, response: "Edited commit draft"}
        }
    }
    QtObject {
        id: fixture
        property var modelConnectivity: client
        property var modelWorkflow: ({action: "message", review: "review"})
        property int applications: 0
        function acceptModelWorkflow() {
            applications++
            return {text: client.state.response}
        }
    }

    GitLane.ModelSuggestion {
        id: panel
        anchors.fill: parent
        controller: fixture
        theme: palette
        onAccepted: visible = false
    }

    TestCase {
        name: "ReviewedModelSuggestion"
        when: windowShown
        function test_sendThenSeparatelyApply() {
            var send = findChild(panel, "sendModelWorkflow")
            var apply = findChild(panel, "acceptModelWorkflow")
            var body = findChild(panel, "modelWorkflowText")
            compare(body.text, client.state.payload)
            verify(!apply.visible)
            send.forceActiveFocus()
            keyClick(Qt.Key_Return)
            tryVerify(function() { return apply.visible })
            compare(client.sends, 1)
            compare(fixture.applications, 0)
            compare(body.text, "Edited commit draft")
            apply.forceActiveFocus()
            keyClick(Qt.Key_Return)
            compare(fixture.applications, 1)
            verify(!panel.visible)
        }
    }
}
