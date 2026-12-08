import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    id: view
    width: 460
    height: 390

    GitLane.Theme { id: palette }

    QtObject {
        id: fixture
        property var repositoryHealth: ({})
        property int runs: 0
        property int confirmations: 0

        function reviewRepositoryMaintenance(action) {
            repositoryHealth = {state: "ready", maintenance: {state: "ready", action: action,
                                       objects: ["aabbcc"], cutoff: "2026-11-08"}}
        }

        function cancelRepositoryMaintenance() {
            repositoryHealth = {state: "ready"}
        }

        function confirmRepositoryMaintenance() {
            confirmations++
            repositoryHealth = {state: "ready", maintenance: {state: "running"}}
        }

        function scanRepositoryHealth() {
            runs++
            repositoryHealth = {state: "loading"}
        }
    }

    GitLane.RepositoryHealth {
        id: health
        anchors.fill: parent
        controller: fixture
        theme: palette
    }

    TestCase {
        name: "RepositoryHealthView"
        when: windowShown

        function init() {
            view.width = 460
            view.height = 390
            health.section = 0
            fixture.runs = 0
            fixture.confirmations = 0
            fixture.repositoryHealth = {}
        }

        function test_maintenanceRequiresSeparateConfirmation() {
            view.width = 360
            view.height = 320
            fixture.repositoryHealth = {state: "ready"}
            mouseClick(findChild(health, "healthSection:3"))
            mouseClick(findChild(health, "reviewMaintenance:prune"))
            compare(fixture.confirmations, 0)
            var confirm = findChild(health, "confirmMaintenance")
            verify(confirm.visible && confirm.enabled)
            mouseClick(findChild(health, "cancelMaintenance"))
            verify(!confirm.visible)
            compare(fixture.confirmations, 0)
            mouseClick(findChild(health, "reviewMaintenance:prune"))
            confirm.forceActiveFocus()
            keyClick(Qt.Key_Return)
            compare(fixture.confirmations, 1)
            verify(!confirm.visible)
        }

        function test_scanAndBrowseResults() {
            var scan = findChild(health, "runRepositoryHealth")
            mouseClick(scan)
            compare(fixture.runs, 1)
            verify(!scan.enabled)
            fixture.repositoryHealth = {state: "error"}
            verify(scan.enabled)
            fixture.repositoryHealth = {
                state: "ready",
                large: [{path:"archive.bin", source:"HEAD", bytes:10485760}],
                secrets: [{path:"settings.env", line:8, source:"Index", rule:"provider-token"}],
                branches: [],
                storage: {loose:12, packBytes:1024}
            }
            var list = findChild(health, "healthResults")
            compare(list.count, 1)
            mouseClick(findChild(health, "healthSection:1"))
            compare(list.model[0].path, "settings.env")
            mouseClick(findChild(health, "healthSection:2"))
            compare(list.count, 0)
            mouseClick(findChild(health, "healthSection:3"))
            verify(!list.visible)
        }
    }
}
