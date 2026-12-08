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
        id: maintenance
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: panel.report.state === "ready" && panel.section === 3
        readonly property var storage: panel.report.storage || ({})
        readonly property var review: panel.report.maintenance || ({})
        readonly property var objects: review.objects || []
        readonly property bool busy: review.state === "running" || review.state === "cancelling"

        Text {
            Layout.fillWidth: true
            color: theme.text
            wrapMode: Text.Wrap
            text: qsTr("%1 loose objects · %2   |   %3 packs · %4").arg(maintenance.storage.loose || 0)
                  .arg(panel.sizeText(maintenance.storage.looseBytes || 0)).arg(maintenance.storage.packs || 0)
                  .arg(panel.sizeText(maintenance.storage.packBytes || 0))
        }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: ["repack", "gc", "prune"]
                ShellButton {
                    theme: panel.theme
                    objectName: "reviewMaintenance:" + modelData
                    label: index === 0 ? qsTr("Review repack") : index === 1 ? qsTr("Review garbage collection") : qsTr("Review prune")
                    enabled: !!panel.controller && !maintenance.busy
                    onTriggered: panel.controller.reviewRepositoryMaintenance(modelData)
                }
            }
        }
        Text {
            Layout.fillWidth: true
            color: theme.muted
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: {
                var state = maintenance.review.state
                if (state === "reviewing") return qsTr("Checking repository and worktrees…")
                if (state === "running") return qsTr("Maintenance is queued or running…")
                if (state === "cancelling") return qsTr("Waiting for the current step to finish…")
                if (state === "ready") {
                    if (maintenance.review.action === "prune")
                        return qsTr("%1 unreachable loose object(s) older than %2. A verified backup is created before removal.")
                            .arg(maintenance.objects.length).arg(maintenance.review.cutoff)
                    if (maintenance.review.action === "gc")
                        return qsTr("Consolidate packs and rebuild the commit graph. Keep unreachable objects and reflogs.")
                    return qsTr("Pack loose objects and remove redundant copies. Keep object history and reflogs.")
                }
                if (state === "blocked") {
                    if (maintenance.review.error === "worktrees") return qsTr("Maintenance requires a single worktree.")
                    if (maintenance.review.error === "busy") return qsTr("An active operation, writer lock, or unsupported object store prevents maintenance.")
                    return qsTr("A safe maintenance inventory could not be completed.")
                }
                if (state === "stale") return qsTr("Repository state or the prune inventory changed. Review again.")
                if (state === "succeeded") return qsTr("Maintenance completed. Run Scan to update storage counts.")
                if (state === "cancelled") return qsTr("Maintenance cancelled. A step that finished may have updated storage.")
                if (state === "partial") return qsTr("Maintenance stopped after a possible storage change. Keep any backup shown below.")
                if (state === "recovery") return qsTr("Automatic recovery could not be verified. Keep the backup and consult the recovery instructions.")
                if (state === "failed") return qsTr("Maintenance stopped before a verified operation could complete.")
                return qsTr("Choose an operation to review its effects.")
            }
        }
        Text {
            Layout.fillWidth: true
            visible: maintenance.review.state === "ready"
            color: theme.amber
            wrapMode: Text.Wrap
            text: qsTr("Stop Git tools and background jobs using this repository. Confirm only if no other repository borrows its objects.")
        }
        Text {
            Layout.fillWidth: true
            visible: !!maintenance.review.backup
            color: theme.muted
            wrapMode: Text.WrapAnywhere
            textFormat: Text.PlainText
            text: qsTr("Backup in Git directory: localgit-maintenance/%1").arg(maintenance.review.backup || "")
        }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: count > 0
            clip: true
            model: maintenance.objects
            delegate: Text {
                width: ListView.view.width
                color: panel.theme.text
                text: modelData
                elide: Text.ElideMiddle
                activeFocusOnTab: true
                Accessible.name: modelData
            }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            ShellButton {
                theme: panel.theme
                objectName: "confirmMaintenance"
                visible: maintenance.review.state === "ready"
                enabled: maintenance.review.action !== "prune" || maintenance.objects.length > 0
                label: maintenance.review.action === "prune" ? qsTr("Back up and prune")
                    : maintenance.review.action === "gc" ? qsTr("Run garbage collection") : qsTr("Run repack")
                onTriggered: panel.controller.confirmRepositoryMaintenance()
            }
            ShellButton {
                theme: panel.theme
                objectName: "cancelMaintenance"
                visible: maintenance.review.state === "ready" || maintenance.review.state === "reviewing" || maintenance.busy
                enabled: maintenance.review.state !== "cancelling"
                label: qsTr("Cancel")
                onTriggered: panel.controller.cancelRepositoryMaintenance()
            }
        }
        Item { Layout.fillHeight: true; visible: maintenance.objects.length === 0 }
    }

    Item { Layout.fillHeight: true; visible: panel.report.state !== "ready" }
}
