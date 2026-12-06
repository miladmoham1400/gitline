import QtQuick 2.14
import QtQuick.Layouts 1.14

ColumnLayout {
    id: panel
    property var theme
    property var controller
    readonly property var report: controller && controller.repositoryHealth ? controller.repositoryHealth : ({})
    property int section: 0

    function sizeText(bytes) {
        return qsTr("%1 MiB").arg((Number(bytes) / 1048576).toFixed(1))
    }

    RowLayout {
        Layout.fillWidth: true
        Text {
            Layout.fillWidth: true
            color: theme.text
            text: qsTr("Local repository inspection")
            font.bold: true
        }
        ShellButton {
            objectName: "runRepositoryHealth"
            theme: panel.theme
            label: qsTr("Scan")
            enabled: !!panel.controller && panel.report.state !== "loading"
            onTriggered: panel.controller.scanRepositoryHealth()
        }
    }

    Text {
        Layout.fillWidth: true
        color: panel.report.state === "error" ? theme.danger : theme.muted
        wrapMode: Text.Wrap
        text: panel.report.state === "loading" ? qsTr("Scanning the local repository…")
            : panel.report.state === "error" ? qsTr("The repository could not be inspected.")
            : panel.report.state === "ready" ? qsTr("Scanned HEAD, staged files, and tracked working files.")
            : qsTr("Scan for large files, possible secrets, and stale branches.")
    }

    Text {
        Layout.fillWidth: true
        visible: panel.report.state === "ready" &&
                 (panel.report.limited || panel.report.unavailable > 0 || panel.report.skippedText > 0)
        color: theme.amber
        wrapMode: Text.Wrap
        text: (panel.report.limited ? qsTr("Scan or result limit reached. ") : "") +
              (panel.report.unavailable > 0 ? qsTr("%1 item(s) unavailable. ").arg(panel.report.unavailable) : "") +
              (panel.report.skippedText > 0 ? qsTr("%1 file version(s) exceeded the secret scan size limit.")
                                              .arg(panel.report.skippedText) : "")
    }

    Flow {
        Layout.fillWidth: true
        visible: panel.report.state === "ready"
        spacing: 4
        Repeater {
            model: [qsTr("Large files"), qsTr("Possible secrets"), qsTr("Stale branches"), qsTr("Maintenance")]
            ShellButton {
                objectName: "healthSection:" + index
                theme: panel.theme
                label: modelData
                selected: panel.section === index
                onTriggered: panel.section = index
            }
        }
    }

    ListView {
        id: results
        objectName: "healthResults"
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: panel.report.state === "ready" && panel.section < 3
        clip: true
        spacing: 4
        model: (panel.section === 0 ? panel.report.large
                  : panel.section === 1 ? panel.report.secrets : panel.report.branches) || []
        delegate: Rectangle {
            width: results.width
            height: 47
            color: activeFocus ? panel.theme.raised : panel.theme.surface
            border.color: activeFocus ? panel.theme.accent : panel.theme.line
            radius: panel.theme.radius
            activeFocusOnTab: true
            Accessible.role: Accessible.ListItem
            Accessible.name: title.text + ", " + detail.text
            Column {
                anchors.fill: parent
                anchors.margins: 6
                Text {
                    id: title
                    width: parent.width
                    color: panel.theme.text
                    text: modelData.path || modelData.name
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                }
                Text {
                    id: detail
                    width: parent.width
                    color: panel.theme.muted
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    text: modelData.bytes ? qsTr("%1 · %2").arg(modelData.source).arg(panel.sizeText(modelData.bytes))
                        : modelData.rule ? qsTr("%1 · Line %2 · %3").arg(modelData.source).arg(modelData.line).arg(
                            modelData.rule === "provider-token" ? qsTr("Provider token pattern")
                            : modelData.rule === "private-key" ? qsTr("Private key marker")
                            : qsTr("High-entropy assignment"))
                        : (modelData.atHead ? qsTr("%1 · Same commit as HEAD").arg(modelData.date) : modelData.date)
                }
            }
        }
        Text {
            anchors.centerIn: parent
            visible: results.count === 0
            color: theme.muted
            text: qsTr("No findings in this category.")
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: panel.report.state === "ready" && panel.section === 3
        readonly property var storage: panel.report.storage || ({})
        Text {
            Layout.fillWidth: true
            color: theme.text
            wrapMode: Text.Wrap
            text: qsTr("%1 loose objects · %2\n%3 pack files · %4").arg(parent.storage.loose || 0)
                  .arg(panel.sizeText(parent.storage.looseBytes || 0)).arg(parent.storage.packs || 0)
                  .arg(panel.sizeText(parent.storage.packBytes || 0))
        }
        Text {
            Layout.fillWidth: true
            color: theme.muted
            wrapMode: Text.Wrap
            text: (parent.storage.maintenanceSuggested ? qsTr("Review whether repacking would help. ")
                  : qsTr("Object counts are below the repack review threshold. ")) +
                  qsTr("Before planning pruning, verify backups, retention requirements, reflogs, and linked worktrees. This panel only inspects storage.")
        }
        Item { Layout.fillHeight: true }
    }

    Item { Layout.fillHeight: true; visible: panel.report.state !== "ready" }
}
