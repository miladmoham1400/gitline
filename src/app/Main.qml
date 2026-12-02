import QtQuick.Window 2.14

Window {
    width: 1280
    height: 800
    minimumWidth: 680
    minimumHeight: 580
    visible: true
    title: qsTr("GitLane")

    readonly property alias backendVersion: shell.backendVersion
    readonly property alias displayedHead: shell.displayedHead
    readonly property alias gitUnavailableShown: shell.gitUnavailableShown
    property alias designPreview: shell.designPreview
    property alias lightTheme: shell.light
    property alias activeTab: shell.activeTab

    Shell {
        id: shell
        anchors.fill: parent
        backendVersion: appViewModel.backendVersion
        viewState: designPreview ? "ready" : appViewModel.repositoryState
        headSummary: appViewModel.headSummary
        headName: appViewModel.headName
        gitUnavailable: appViewModel.gitUnavailable
    }
}
