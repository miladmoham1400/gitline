import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 680
    height: 580

    GitLane.Theme { id: palette }

    GitLane.Shell {
        id: shell
        anchors.fill: parent
    }

    GitLane.ToolField {
        id: protectedField
        theme: palette
        hint: "Private token"
        echoMode: TextInput.Password
        visible: false
    }

    GitLane.ShellButton {
        id: action
        theme: palette
        label: "Confirm example"
        x: 25
        y: 180
        selected: true
    }

    SignalSpy { id: activated; target: action; signalName: "triggered" }

    TestCase {
        name: "WorkspaceAccessibility"
        when: windowShown

        function linear(channel) {
            return channel <= 0.04045 ? channel / 12.92 : Math.pow((channel + 0.055) / 1.055, 2.4)
        }

        function luminance(color) {
            return 0.2126 * linear(color.r) + 0.7152 * linear(color.g) + 0.0722 * linear(color.b)
        }

        function ratio(first, second) {
            var a = luminance(first), b = luminance(second)
            return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05)
        }

        function test_accessibleRolesAndKeyboard() {
            shell.viewState = "error"
            var retry = findChild(shell, "focusRepositoryPath")
            var path = findChild(shell, "repositoryPathInput")
            verify(retry.visible)
            retry.forceActiveFocus()
            keyClick(Qt.Key_Return)
            tryVerify(function() { return path.activeFocus })
            var accessiblePath = commitFixture.accessibleInfo(path)
            compare(accessiblePath.name, "Repository path")
            verify(accessiblePath.editable)
            var accessibleAction = commitFixture.accessibleInfo(action)
            compare(accessibleAction.name, "Confirm example")
            verify(accessibleAction.selected)
            verify(accessibleAction.hasPress)
            action.forceActiveFocus()
            keyClick(Qt.Key_Enter)
            compare(activated.count, 1)
            var token = protectedField.children[0]
            verify(commitFixture.accessibleInfo(token).protected)
        }

        function test_contrastAcrossThemes() {
            for (var mode = 0; mode < 3; ++mode) {
                palette.light = mode === 1
                palette.highContrast = mode === 2
                var backgrounds = [palette.canvas, palette.surface, palette.raised, palette.accentFill]
                for (var i = 0; i < backgrounds.length; ++i) {
                    verify(ratio(palette.text, backgrounds[i]) >= 4.5)
                    verify(ratio(palette.muted, backgrounds[i]) >= 4.5)
                    verify(ratio(palette.focus, backgrounds[i]) >= 3)
                }
                verify(ratio(palette.accent, palette.accentFill) >= 4.5)
            }
        }
    }
}
