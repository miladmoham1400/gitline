import QtQuick 2.14
import QtTest 1.2
import "../../src/app" as GitLane

Item {
    width: 900
    height: 600

    GitLane.Theme { id: palette }

    GitLane.HistoryPage {
        id: history
        anchors.fill: parent
        theme: palette
        graphModel: fixtureGraph
        laneCount: 1
        firstRow: 1
        selectedCommit: selectedRow >= 0 ? String(selectedRow) : ""
        detailsPending: true
        onSelectRow: selectedRow = row
    }

    TestCase {
        name: "HistoryView"
        when: windowShown

        function test_virtualizesAndSelectsWithMouseAndKeyboard() {
            var list = findChild(history, "historyCommitList")
            verify(list !== null)
            compare(history.displayedRows, 2048)
            tryVerify(function() { return list.contentItem.children.length > 4 })
            verify(list.contentItem.children.length < 100)

            mouseClick(list, 150, 65)
            compare(history.selectedRow, 1)
            keyClick(Qt.Key_Down)
            compare(history.selectedRow, 2)
            keyClick(Qt.Key_End)
            compare(history.selectedRow, 2047)
            tryVerify(function() { return list.contentY > 80000 })
            verify(list.contentItem.children.length < 100)
            keyClick(Qt.Key_Home)
            compare(history.selectedRow, 0)
            tryVerify(function() { return list.contentY < 44 })
        }
    }
}
