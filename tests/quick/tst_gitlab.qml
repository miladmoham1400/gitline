import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 680
    height: 580

    GitLane.Theme { id: theme }

    QtObject {
        id: gitlabFixture
        property int writes: 0
        property string clonePath
        property string instance
        property var state: ({
            account: "fixture",
            saved: true,
            repository: {name: "group/sub/repo", cloneUrl: "https://git.example.test/group/sub/repo.git", base: "main"},
            filter: "open",
            pulls: [{number: 7, title: "Test change"}],
            pull: {number: 7, title: "Test change", pipeline: "success"},
            page: 1,
            next: 0,
            attentionKind: "review",
            attentionPage: 1,
            attention: [{number: 7, title: "GitLab request", repository: "group/sub/repo", updated: "2026-01-03T00:00:00Z"}]
        })
        signal changed()

        function configureInstance(url) { instance = url; return true }
        function createPull(title, head, base, body, issues) {
            if (title === "Fix the graph" && head === "topic" && base === "main")
                writes += 1
        }
        function clone(path) { clonePath = path }
    }

    QtObject {
        id: githubFixture
        property var state: ({
            account: "fixture", attentionKind: "review", attentionPage: 1,
            attention: [{number: 2, title: "GitHub request", repository: "owner/repo", updated: "2026-01-02T00:00:00Z"}]
        })
        signal changed()
    }

    GitLane.HostingPanel {
        id: hosting
        anchors.fill: parent
        theme: theme
        visible: !attention.visible
        gitLab: true
        controller: gitlabFixture
        remote: ({git: true, busy: false})
    }

    GitLane.AttentionPanel {
        id: attention
        anchors.fill: parent
        theme: theme
        github: githubFixture
        gitlab: gitlabFixture
        visible: false
        property string selected
        onItemRequested: selected = (gitLab ? "GitLab:" : "GitHub:") + repository + ":" + number
    }

    TestCase {
        name: "GitLabHosting"
        when: windowShown

        function test_attentionMergesAndRoutesProviderItems() {
            attention.visible = true
            var list = findChild(attention, "attentionItems")
            tryCompare(list, "count", 2)
            compare(list.model[0].repository, "group/sub/repo")
            compare(list.model[1].repository, "owner/repo")
            mouseClick(list.itemAtIndex(0))
            compare(attention.selected, "GitLab:group/sub/repo:7")
            mouseClick(list.itemAtIndex(1))
            compare(attention.selected, "GitHub:owner/repo:2")
            attention.visible = false
        }

        function test_gitLabPublicationRequiresConfirmation() {
            mouseClick(findChild(hosting, "newGitHubPull"))
            verify(hosting.composing)
            findChild(hosting, "gitHubPullTitle").text = "Fix the graph"
            findChild(hosting, "gitHubPullHead").text = "topic"
            var publish = findChild(hosting, "publishGitHubPull")
            mouseClick(publish)
            compare(publish.label, "Publish merge request")
            compare(gitlabFixture.writes, 0)
            mouseClick(publish)
            compare(gitlabFixture.writes, 1)
        }
    }
}
