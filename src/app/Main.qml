import QtQuick.Window 2.14

Window {
    width: 1280
    height: 800
    minimumWidth: 680
    minimumHeight: 580
    visible: true
    title: qsTr("localgit")

    readonly property alias backendVersion: shell.backendVersion
    function benchmarkScroll(offset) { shell.benchmarkScroll(offset) }

    readonly property alias displayedGraphRows: shell.displayedGraphRows
    readonly property alias displayedHead: shell.displayedHead
    readonly property alias gitUnavailableShown: shell.gitUnavailableShown
    property alias designPreview: shell.designPreview
    property alias lightTheme: shell.forceLight
    property alias activeTab: shell.activeTab

    Workspace {
        id: shell
        anchors.fill: parent
    }
}
