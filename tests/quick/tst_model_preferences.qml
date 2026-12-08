import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 360
    height: 360

    GitLane.Theme { id: palette }
    QtObject {
        id: fixture
        property var state: ({
            enabled: true, model: "fixture", baseUrl: "http://127.0.0.1:11434/v1",
            repository: true, neverSend: true
        })
        property int sent: 0

        function setNeverSend(denied) {
            state = Object.assign({}, state, {neverSend: denied, previewId: ""})
        }
        function previewConnection() {
            state = Object.assign({}, state, {
                previewId: "review", destination: state.baseUrl + "/chat/completions",
                payload: '{"model":"fixture"}'
            })
        }
        function confirm(id) {
            if (id === "review") sent++
            cancel()
        }
        function cancel() {
            state = Object.assign({}, state, {previewId: ""})
        }
    }

    GitLane.ModelPreferences {
        id: panel
        anchors.fill: parent
        controller: fixture
        theme: palette
        onClosed: visible = false
    }

    TestCase {
        name: "ModelPrivacyPreferences"
        when: windowShown
        function test_reviewThenConfirmByKeyboard() {
            var preview = findChild(panel, "previewModelRequest")
            var send = findChild(panel, "confirmModelRequest")
            verify(!preview.enabled)
            verify(!send.visible)
            mouseClick(findChild(panel, "modelNeverSend"))
            verify(preview.enabled)
            preview.forceActiveFocus()
            keyClick(Qt.Key_Return)
            tryVerify(function() { return send.visible })
            compare(fixture.sent, 0)
            send.forceActiveFocus()
            keyClick(Qt.Key_Return)
            compare(fixture.sent, 1)
            verify(!send.visible)
            keyClick(Qt.Key_Escape)
            verify(!panel.visible)
        }
    }
}
