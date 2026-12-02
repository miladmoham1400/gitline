import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

TestCase {
    name: "GitLaneShell"

    GitLane.Shell {
        id: shell
        width: 900
        height: 600
        backendVersion: "1.9.7"
    }

    function test_displaysAndUpdatesBackendVersion() {
        var label = findChild(shell, "backendLabel")
        verify(label !== null)
        compare(label.text, "libgit2 1.9.7")
        shell.backendVersion = "1.9.8"
        compare(label.text, "libgit2 1.9.8")
    }
}
