import QtQuick 2.14
import QtQuick.Layouts 1.14

Rectangle {
    id: changes
    function focusCommit() { input.forceActiveFocus() }
    property var theme
    property var staged: []
    property var unstaged: []
    property string stateName
    property int repositoryId
    property bool writable: false
    property bool busy: false
    property bool amendAvailable: false
    property bool amending: false
    property string draft
    property string feedback
    property bool writeError: false
    property bool modelSuggestions: false
    signal modelMessageRequested()
    signal draftRequested()
    signal draftEdited(string text)
    signal amendRequested(bool enabled)
    signal stageRequested(string path)
    signal unstageRequested(string path)
    signal commitRequested()
    property var patchDetails: ({})
    property bool discardCanUndo: false
    signal conflictRequested(string path)
    property bool operationInProgress: false
    signal patchRequested(string path, bool staged, bool discard)
    signal patchClosed()
    signal patchApplied(int level, int hunk, var lines)
    signal discardUndoRequested()

    onVisibleChanged: if (visible && stateName === "ready") draftRequested()
    onRepositoryIdChanged: if (visible && stateName === "ready") draftRequested()
    onStateNameChanged: if (visible && stateName === "ready") draftRequested()
    color: theme.surface

    ColumnLayout {
        enabled: !changes.patchDetails.path
        anchors.fill: parent
        anchors.margins: changes.theme.gutter
        spacing: changes.theme.gap

        Text {
            text: qsTr("Working changes")
            color: changes.theme.text
            font.pixelSize: changes.theme.heading
            font.bold: true
        }

        Text {
            Layout.fillWidth: true
            objectName: "workingChangesState"
            visible: changes.stateName !== "ready" || !changes.staged.length && !changes.unstaged.length
            text: changes.stateName === "error" ? qsTr("Could not read working tree status.")
                : changes.stateName === "loading" ? qsTr("Reading working tree…")
                : changes.stateName === "bare" ? qsTr("This repository has no working tree.")
                : qsTr("No working changes.")
            wrapMode: Text.Wrap
            color: changes.stateName === "error" ? changes.theme.danger : changes.theme.muted
        }

        Repeater {
            model: [
                { label: qsTr("Unstaged"), files: changes.unstaged, staged: false },
                { label: qsTr("Staged"), files: changes.staged, staged: true }
            ]

            delegate: ColumnLayout {
                id: section
                property bool stagingArea: modelData.staged
                Layout.fillWidth: true
                Layout.fillHeight: modelData.files.length > 0
                visible: changes.stateName === "ready" && modelData.files.length > 0

                Text {
                    objectName: modelData.label + "StatusHeading"
                    text: qsTr("%1 · %2").arg(modelData.label).arg(modelData.files.length)
                    color: changes.theme.muted
                    font.bold: true
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: modelData.files
                    spacing: 3
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 38
                        radius: 5
                        color: changes.theme.raised

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            Text {
                                text: modelData.kind
                                color: modelData.kind === "D" || modelData.kind === "!" ? changes.theme.danger
                                    : modelData.kind === "A" ? changes.theme.green : changes.theme.amber
                                font.family: changes.theme.mono
                                font.bold: true
                            }
                            Text {
                                Layout.fillWidth: true
                                text: modelData.path
                                textFormat: Text.PlainText
                                elide: Text.ElideMiddle
                                color: changes.theme.text
                            }
                            ShellButton {
                                theme: changes.theme
                                objectName: section.stagingArea ? "reviewStagedButton" : "reviewUnstagedButton"
                                label: modelData.kind === "!" ? qsTr("Resolve") : qsTr("Review")
                                enabled: changes.writable
                                Accessible.name: qsTr("Review %1").arg(modelData.path)
                                onTriggered: {
                                    changes.forceActiveFocus()
                                    if (modelData.kind === "!") changes.conflictRequested(modelData.path)
                                    else changes.patchRequested(modelData.path, section.stagingArea, false)
                                }
                            }
                            ShellButton {
                                theme: changes.theme
                                objectName: section.stagingArea ? "unstageFileButton" : "stageFileButton"
                                visible: modelData.kind !== "!"
                                label: section.stagingArea ? qsTr("Unstage") : qsTr("Stage")
                                enabled: changes.writable
                                Accessible.name: section.stagingArea ? qsTr("Unstage %1").arg(modelData.path)
                                                                    : qsTr("Stage %1").arg(modelData.path)
                                onTriggered: {
                                    if (section.stagingArea)
                                        changes.unstageRequested(modelData.path)
                                    else
                                        changes.stageRequested(modelData.path)
                                }
                            }
                        }
                    }
                }
            }
        }

        Item { Layout.fillHeight: !changes.staged.length && !changes.unstaged.length }

        ColumnLayout {
            visible: changes.stateName === "ready"
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Commit message")
                    color: changes.theme.text
                    font.bold: true
                    font.pixelSize: changes.theme.body
                }
                ShellButton {
                    theme: changes.theme
                    objectName: "amendCommitButton"
                    enabled: changes.writable && (changes.amendAvailable || changes.amending)
                    selected: changes.amending
                    label: qsTr("Amend")
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: selected
                    onTriggered: changes.amendRequested(!changes.amending)
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 82
                color: changes.theme.canvas
                radius: changes.theme.radius
                border.color: input.activeFocus ? changes.theme.accent : changes.theme.line

                Flickable {
                    id: draftScroll
                    anchors.fill: parent
                    anchors.margins: 9
                    clip: true
                    contentHeight: Math.max(height, input.implicitHeight)

                    TextEdit {
                        id: input
                        objectName: "commitMessageInput"
                        width: draftScroll.width
                        height: draftScroll.contentHeight
                        color: changes.theme.text
                        selectionColor: changes.theme.accentFill
                        selectedTextColor: changes.theme.text
                        font.pixelSize: changes.theme.body
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        activeFocusOnTab: true
                        readOnly: changes.busy
                        Accessible.name: qsTr("Commit message")
                        text: changes.draft
                        onTextChanged: if (text !== changes.draft) changes.draftEdited(text)
                        onCursorRectangleChanged: {
                            if (cursorRectangle.y < draftScroll.contentY)
                                draftScroll.contentY = cursorRectangle.y
                            else if (cursorRectangle.y + cursorRectangle.height > draftScroll.contentY + draftScroll.height)
                                draftScroll.contentY = cursorRectangle.y + cursorRectangle.height - draftScroll.height
                        }
                    }

                    Text {
                        visible: !input.text.length && !input.activeFocus
                        text: qsTr("Describe the staged changes")
                        color: changes.theme.muted
                        font.pixelSize: changes.theme.body
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    visible: changes.feedback !== ""
                    text: changes.feedback
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    color: changes.writeError ? changes.theme.danger : changes.theme.muted
                    font.pixelSize: changes.theme.small
                }
                ShellButton {
                    theme: changes.theme
                    objectName: "modelCommitMessage"
                    label: qsTr("Draft with model")
                    visible: changes.modelSuggestions && changes.staged.length > 0
                    enabled: !changes.busy
                    onTriggered: changes.modelMessageRequested()
                }
                ShellButton {
                    objectName: "undoDiscardButton"
                    theme: changes.theme
                    visible: changes.discardCanUndo
                    enabled: changes.writable
                    label: qsTr("Undo discard")
                    onTriggered: { changes.forceActiveFocus(); changes.discardUndoRequested() }
                }
                ShellButton {
                    objectName: "commitChangesButton"
                    theme: changes.theme
                    label: changes.amending ? qsTr("Amend commit") : qsTr("Commit staged files")
                    enabled: changes.writable && !changes.operationInProgress && changes.draft.trim().length > 0
                        && (changes.amending ? changes.amendAvailable : changes.staged.length > 0)
                    onTriggered: changes.commitRequested()
                }
            }
        }
    }

    PatchReview {
        anchors.fill: parent
        visible: !!changes.patchDetails.path
        theme: changes.theme
        details: changes.patchDetails
        writable: changes.writable
        onClosed: changes.patchClosed()
        onDirectionRequested: changes.patchRequested(changes.patchDetails.path, false, discard)
        onApplied: changes.patchApplied(level, hunk, lines)
    }
}
