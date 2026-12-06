import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 460
    height: 390

    GitLane.Theme { id: palette }

    QtObject {
        id: fixture
        property var repositoryHealth: ({})
        property int runs: 0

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
