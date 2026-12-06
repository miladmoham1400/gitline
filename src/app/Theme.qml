import QtQuick 2.14

QtObject {
    property bool light: false
    property bool highContrast: false

    readonly property color canvas: highContrast ? "#080a0f" : light ? "#f5f6fa" : "#10121a"
    readonly property color surface: highContrast ? "#111620" : light ? "#ffffff" : "#181b26"
    readonly property color raised: highContrast ? "#1b2434" : light ? "#f0f0f8" : "#222638"
    readonly property color line: highContrast ? "#8c9cb5" : light ? "#d9dce8" : "#30364a"
    readonly property color text: highContrast ? "#ffffff" : light ? "#202437" : "#f0f1f8"
    readonly property color muted: highContrast ? "#d0def5" : light ? "#515c72" : "#a8b1c9"
    readonly property color accent: highContrast ? "#d2c2ff" : light ? "#5544bd" : "#b2a1ff"
    readonly property color focus: highContrast ? "#f5d276" : light ? "#4c37ab" : "#c5b6ff"
    readonly property color accentFill: highContrast ? "#423365" : light ? "#eeeaff" : "#30264d"
    readonly property color green: highContrast ? "#85f0b5" : light ? "#137053" : "#6ce0ad"
    readonly property color amber: highContrast ? "#ffd481" : light ? "#875007" : "#f2bc71"
    readonly property color danger: highContrast ? "#ffaebc" : light ? "#a1324a" : "#ff9aae"
    readonly property string mono: Qt.platform.os === "windows" ? "Consolas" : "monospace"
    readonly property int small: 12
    readonly property int body: 14
    readonly property int heading: 21
    readonly property int gutter: 20
    readonly property int gap: 12
    readonly property int radius: 8
}
