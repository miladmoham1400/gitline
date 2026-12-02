import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Rectangle {
    width: 720
    height: 480
    color: palette.canvas

    GitLane.Theme { id: palette }

    ListModel {
        id: fixture
        dynamicRoles: true
        property string path: "main.cpp"
        property string previousPath: "old.cpp"
        property string state: "text"
        property var before: ({})
        property var after: ({})
        property int columns: 40
        property int whitespace: 0
        property bool truncated: false
    }

    GitLane.DiffPane {
        id: pane
        anchors.fill: parent
        theme: palette
        diff: fixture
    }

    TestCase {
        name: "DiffView"
        when: windowShown

        function test_binaryImagePreviewLoads() {
            fixture.before = {id: "previous", size: 73, image: "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAMAAAADCAIAAADZSiLoAAAAEElEQVR4nGP8zwAFTAyYLAAdWwEFNX6VDAAAAABJRU5ErkJggg=="}
            fixture.state = "binary"
            var preview = findChild(pane, "diffPreviewImage")
            verify(preview !== null)
            tryCompare(preview, "status", Image.Ready)
            fixture.state = "text"
        }

        function test_inlineAndSplitUseTheSameComparisonRows() {
            fixture.append({diffRow: {header: "@@ -1 +1 @@"}})
            fixture.append({diffRow: {left: "old value", right: "new value", old: 1, next: 1, context: false}})
            var list = findChild(pane, "diffLines")
            compare(list.count, 2)
            list.positionViewAtIndex(1, ListView.Beginning)
            list.currentIndex = 1
            tryVerify(function() { return list.currentItem !== null })
            compare(list.currentItem.height, 46)
            pane.split = true
            compare(list.currentItem.height, 23)
            compare(list.count, 2)
        }
    }
}
