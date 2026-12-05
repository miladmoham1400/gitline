import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 680
    height: 580

    GitLane.Theme { id: theme }

    QtObject {
        id: fixture
        property int writes: 0
        property string clonePath
        property var state: ({
            account: "fixture",
            saved: true,
            repository: {name: "owner/repo", cloneUrl: "https://github.com/owner/repo.git", base: "main"},
            filter: "open",
            pulls: [{number: 1, title: "Test change"}],
            page: 1,
            next: 0
        })
        signal changed()

        function createPull(title, head, base, body, issues) {
            if (title === "Fix the graph" && head === "topic" && base === "main")
                writes += 1
        }
        function clone(path) { clonePath = path }
    }

    GitLane.HostingPanel {
        id: panel
        anchors.fill: parent
        theme: theme
        controller: fixture
        remote: ({git: true, busy: false})
    }

    TestCase {
        name: "GitHubPanel"
        when: windowShown

        function test_cloneDestinationForwarded() {
            var field = findChild(panel, "gitHubCloneDestination")
            field.text = "/workspace/new clone"
            var clone = findChild(panel, "gitHubClone")
            verify(clone.enabled)
            mouseClick(clone)
            compare(fixture.clonePath, "/workspace/new clone")
        }

        function test_publicationRequiresConfirmation() {
            mouseClick(findChild(panel, "newGitHubPull"))
            verify(panel.composing)
            findChild(panel, "gitHubPullTitle").text = "Fix the graph"
            findChild(panel, "gitHubPullHead").text = "topic"
            var publish = findChild(panel, "publishGitHubPull")
            verify(publish.enabled)
            verify(publish.x + publish.width <= panel.width)
            mouseClick(publish)
            compare(fixture.writes, 0)
            verify(panel.confirming)
            mouseClick(publish)
            compare(fixture.writes, 1)
        }
    }
}
