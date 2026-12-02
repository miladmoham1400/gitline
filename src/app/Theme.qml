import QtQuick 2.14

QtObject {
    property bool light: false

    readonly property color canvas: light ? "#f5f6fa" : "#10121a"
    readonly property color surface: light ? "#ffffff" : "#181b26"
    readonly property color raised: light ? "#f0f0f8" : "#222638"
    readonly property color line: light ? "#d9dce8" : "#30364a"
    readonly property color text: light ? "#202437" : "#f0f1f8"
    readonly property color muted: light ? "#515c72" : "#a8b1c9"
    readonly property color accent: light ? "#5544bd" : "#b2a1ff"
    readonly property color accentFill: light ? "#eeeaff" : "#30264d"
    readonly property color green: light ? "#137053" : "#6ce0ad"
    readonly property color amber: light ? "#875007" : "#f2bc71"
    readonly property color danger: light ? "#a1324a" : "#ff9aae"
    readonly property string mono: Qt.platform.os === "windows" ? "Consolas" : "monospace"
    readonly property int small: 12
    readonly property int body: 14
    readonly property int heading: 21
    readonly property int gutter: 20
    readonly property int gap: 12
    readonly property int radius: 8
}
