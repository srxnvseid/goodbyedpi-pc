pragma Singleton
import QtQuick

// The only place with colours. Same values as the Android app's DESIGN.md.
QtObject {
    readonly property color base: "#0D0D11"
    readonly property color surface: "#17171D"
    readonly property color raised: "#23232B"
    readonly property color hover: "#2C2C36"
    readonly property color text: "#F4F4F6"
    readonly property color secondary: "#A9A9B6"
    readonly property color muted: "#8A8A98"
    // on, ready, do this
    readonly property color accent: "#34D399"
    readonly property color accentHover: "#5EDDB0"
    readonly property color accentOn: "#04221A"
    readonly property color accentSurface: "#12271F"
    readonly property color warn: "#FDE68A"
    readonly property color warnSurface: "#221C10"

    readonly property string display: "Segoe UI Variable Display"
    readonly property string body: "Segoe UI Variable Text"

    function level(name) { return name === "good" ? accent : name === "warn" ? warn : secondary }
}
