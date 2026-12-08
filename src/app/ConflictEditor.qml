import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: editor
    property var theme
    property var controller
    property var details: controller ? controller.conflictDetails : ({})
    property var choices: []
    property int hunk: 0
    property int destination: 0
    property bool manual: false
    property bool confirmAbort: false
    readonly property var paths: controller ? controller.conflictPaths : []
    readonly property var sides: details.sides || []
    readonly property var hunks: details.hunks || []
    readonly property bool ready: !!details.path && !details.error && paths.indexOf(details.path) >= 0
    readonly property bool resolved: choices.length === hunks.length && choices.every(function(choice) { return choice > 0 })
    readonly property bool writable: !!controller && controller.changesWritable
    property string modelGuidance: ""
    signal closed()
    signal modelConflictRequested()

    color: theme.canvas
    clip: true
    onDetailsChanged: {
        modelGuidance = ""
        choices = (details.hunks || []).map(function() { return 0 })
        hunk = 0
        destination = 0
        manual = false
        result.text = choices.length === 0 && details.text ? controller.conflictDraft(choices) : ""
    }
    onVisibleChanged: if (!visible) confirmAbort = false
    Keys.onEscapePressed: closed()

    function choose(choice) {
        var next = choices.slice()
        next[hunk] = choice
        choices = next
        if (!manual && resolved)
            result.text = controller.conflictDraft(choices)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: editor.theme.gutter
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                color: editor.theme.text
                font.bold: true
                font.pixelSize: editor.theme.body
                text: qsTr("Resolve conflicts")
            }
            ShellButton {
                theme: editor.theme
                objectName: "modelConflictGuidance"
                visible: !!editor.controller && !!editor.controller.modelConnectivity
                enabled: editor.ready && !!editor.details.text
                label: qsTr("Ask model")
                onTriggered: editor.modelConflictRequested()
            }
            ShellButton {
                theme: editor.theme
                label: qsTr("Close")
                onTriggered: { editor.forceActiveFocus(); editor.closed() }
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: editor.paths.length ? 35 : 0
            visible: editor.paths.length > 0
            orientation: ListView.Horizontal
            spacing: 4
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: editor.paths
            delegate: ShellButton {
                theme: editor.theme
                width: implicitWidth
                height: implicitHeight
                label: modelData.length > 30 ? "…" + modelData.slice(-29) : modelData
                Accessible.name: modelData
                selected: editor.details.path === modelData
                onActiveFocusChanged: if (activeFocus) ListView.view.positionViewAtIndex(index, ListView.Contain)
                onTriggered: editor.controller.openConflict(modelData)
            }
        }

        Text {
            Layout.fillWidth: true
            visible: !editor.ready
            color: editor.details.error ? editor.theme.danger : editor.theme.muted
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: editor.controller && editor.controller.conflictPending ? qsTr("Reading conflict…")
                : editor.details.error || (editor.paths.length ? qsTr("Select a conflicted file.") : qsTr("No unresolved files."))
        }

        Flickable {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(70, guidance.implicitHeight)
            visible: editor.modelGuidance.length > 0
            contentWidth: width
            contentHeight: guidance.implicitHeight
            clip: true
            TextEdit {
                id: guidance
                width: parent.width
                text: editor.modelGuidance
                color: editor.theme.muted
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                readOnly: true
                selectByMouse: true
                activeFocusOnTab: true
                Accessible.name: qsTr("Accepted model conflict guidance")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: editor.ready && editor.hunks.length > 0
            ShellButton {
                theme: editor.theme
                label: qsTr("Previous")
                enabled: editor.hunk > 0
                onTriggered: editor.hunk--
            }
            Text {
                Layout.fillWidth: true
                color: editor.theme.text
                text: qsTr("Hunk %1 of %2").arg(editor.hunk + 1).arg(editor.hunks.length)
            }
            ShellButton {
                theme: editor.theme
                label: qsTr("Next")
                enabled: editor.hunk + 1 < editor.hunks.length
                onTriggered: editor.hunk++
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: editor.ready
            Layout.minimumHeight: editor.ready ? 54 : 0
            visible: editor.ready
            spacing: 6
            Repeater {
                model: [qsTr("Base"), qsTr("Ours"), qsTr("Theirs")]
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    color: editor.theme.surface
                    border.color: editor.theme.line
                    radius: editor.theme.radius
                    clip: true
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 6
                        Text {
                            Layout.fillWidth: true
                            color: editor.theme.text
                            font.bold: true
                            text: modelData
                        }
                        Text {
                            Layout.fillWidth: true
                            color: editor.theme.muted
                            font.pixelSize: editor.theme.small
                            elide: Text.ElideMiddle
                            textFormat: Text.PlainText
                            text: editor.sides[index] && editor.sides[index].present
                                ? editor.sides[index].path : qsTr("File absent")
                        }
                        Flickable {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentHeight: sideText.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            TextEdit {
                                id: sideText
                                width: parent.width
                                color: editor.theme.text
                                font.family: editor.theme.mono
                                font.pixelSize: editor.theme.small
                                readOnly: true
                                selectByMouse: true
                                activeFocusOnTab: true
                                Accessible.name: modelData
                                wrapMode: TextEdit.WrapAnywhere
                                textFormat: TextEdit.PlainText
                                text: !editor.sides[index] || !editor.sides[index].present ? ""
                                    : editor.details.largeText ? qsTr("Text preview limit reached")
                                    : !editor.details.text ? qsTr("Binary file")
                                    : editor.hunks.length ? editor.hunks[editor.hunk][["base", "ours", "theirs"][index]]
                                    : editor.sides[index].text
                            }
                        }
                    }
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: editor.ready && editor.hunks.length > 0
            spacing: 4
            Repeater {
                model: [qsTr("Accept ours"), qsTr("Accept theirs"), qsTr("Accept both")]
                ShellButton {
                    objectName: "acceptConflict" + (index + 1)
                    theme: editor.theme
                    label: modelData
                    selected: editor.choices[editor.hunk] === index + 1
                    enabled: !editor.manual
                    onTriggered: editor.choose(index + 1)
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: editor.ready
            spacing: 4
            Repeater {
                model: [qsTr("Stage ours"), qsTr("Stage theirs")]
                ShellButton {
                    theme: editor.theme
                    label: editor.sides[index + 1] && !editor.sides[index + 1].present
                        ? (index === 0 ? qsTr("Stage ours · delete") : qsTr("Stage theirs · delete")) : modelData
                    enabled: editor.writable
                    onTriggered: editor.controller.resolveConflict(index + 1, [], "", false, "")
                }
            }
            ShellButton {
                theme: editor.theme
                label: editor.manual ? qsTr("Use hunk choices") : qsTr("Edit result")
                visible: !!editor.details.text
                onTriggered: {
                    editor.manual = !editor.manual
                    result.text = editor.resolved ? editor.controller.conflictDraft(editor.choices) : (editor.details.working || "")
                    if (editor.manual) result.forceActiveFocus()
                }
            }
            ShellButton {
                objectName: "stageConflictResult"
                theme: editor.theme
                visible: !!editor.details.text
                label: qsTr("Stage result")
                enabled: editor.writable && (editor.manual || editor.resolved)
                onTriggered: editor.controller.resolveConflict(-1, editor.choices, result.text, editor.manual,
                            (editor.details.paths || [])[editor.destination] || "")
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: editor.ready && !!editor.details.rename && !!editor.details.text
            spacing: 4
            Repeater {
                model: editor.details.paths || []
                ShellButton {
                    theme: editor.theme
                    label: qsTr("Save as %1").arg(modelData.length > 23 ? "…" + modelData.slice(-22) : modelData)
                    Accessible.name: qsTr("Save as %1").arg(modelData)
                    selected: editor.destination === index
                    onTriggered: editor.destination = index
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: editor.ready && editor.manual
            Layout.minimumHeight: editor.ready && editor.manual ? 44 : 0
            visible: editor.ready && editor.manual
            clip: true
            color: editor.theme.surface
            border.color: result.activeFocus ? editor.theme.accent : editor.theme.line
            Flickable {
                anchors.fill: parent
                anchors.margins: 6
                contentHeight: result.implicitHeight
                clip: true
                TextEdit {
                    id: result
                    objectName: "conflictManualResult"
                    width: parent.width
                    color: editor.theme.text
                    font.family: editor.theme.mono
                    font.pixelSize: editor.theme.small
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    textFormat: TextEdit.PlainText
                    activeFocusOnTab: true
                    Accessible.name: qsTr("Merged result")
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            color: editor.controller && editor.controller.writeError ? editor.theme.danger : editor.theme.muted
            font.pixelSize: editor.theme.small
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: editor.controller ? editor.controller.writeFeedback : ""
        }

        Item { Layout.fillHeight: !editor.ready }

        Flow {
            Layout.fillWidth: true
            spacing: 4
            visible: !!editor.controller && !!editor.controller.conflictOperation
            ShellButton {
                theme: editor.theme
                objectName: "continueConflictOperation"
                label: qsTr("Continue")
                enabled: editor.writable && editor.paths.length === 0 && !editor.confirmAbort
                onTriggered: editor.controller.finishConflictOperation(false)
            }
            ShellButton {
                theme: editor.theme
                objectName: "abortConflictOperation"
                label: editor.confirmAbort ? qsTr("Confirm abort") : qsTr("Abort operation")
                enabled: editor.writable
                onTriggered: {
                    if (editor.confirmAbort) editor.controller.finishConflictOperation(true)
                    editor.confirmAbort = !editor.confirmAbort
                }
            }
            ShellButton {
                theme: editor.theme
                visible: editor.confirmAbort
                label: qsTr("Cancel")
                onTriggered: { editor.forceActiveFocus(); editor.confirmAbort = false }
            }
        }
    }
}
