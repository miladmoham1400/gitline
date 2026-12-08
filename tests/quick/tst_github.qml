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
        property var applyModelDraft: null
        property string publishedBody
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
            if (title === "Fix the graph" && head === "topic" && base === "main") {
                writes += 1
                publishedBody = body
            }
        }
        function clone(path) { clonePath = path }
    }

    GitLane.HostingPanel {
        id: panel
        anchors.fill: parent
        theme: theme
        controller: fixture
        remote: ({git: true, busy: false})
        modelSuggestions: true
        onModelPullRequested: fixture.applyModelDraft = acceptDraft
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
            var model = findChild(panel, "modelPullDescription")
            verify(model.enabled)
            mouseClick(model)
            verify(!!fixture.applyModelDraft)
            compare(fixture.writes, 0)
            fixture.applyModelDraft({text: "Drafted description"})
            compare(findChild(panel, "hostingPullDescription").text, "Drafted description")
            compare(fixture.writes, 0)
            var publish = findChild(panel, "publishGitHubPull")
            verify(publish.enabled)
            verify(publish.x + publish.width <= panel.width)
            mouseClick(publish)
            compare(fixture.writes, 0)
            verify(panel.confirming)
            mouseClick(publish)
            compare(fixture.writes, 1)
            compare(fixture.publishedBody, "Drafted description")
        }
    }
}
