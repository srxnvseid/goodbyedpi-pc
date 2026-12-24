import QtQuick
import "."

// A glyph from the icon font that Windows itself uses.
Text {
    property string name
    property int size: 16
    readonly property var glyphs: ({
        power: "\uE7E8", settings: "\uE713", bell: "\uEA8F", minimise: "\uE921", close: "\uE8BB", back: "\uE72B",
        refresh: "\uE72C", next: "\uE76C", check: "\uE73E", add: "\uE710",
        report: "\uED15", share: "\uE72D"
    })
    text: glyphs[name] ?? ""
    font.family: Qt.fontFamilies().includes("Segoe Fluent Icons") ? "Segoe Fluent Icons" : "Segoe MDL2 Assets"
    font.pixelSize: size
    color: Theme.secondary
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    Accessible.ignored: true
}
