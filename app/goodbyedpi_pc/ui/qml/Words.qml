import QtQuick
import "."

// All text. Sizes: headline 26, title 20, row 16, body 14, meta 12.
Text {
    property bool large: false
    color: Theme.text
    font.family: large ? Theme.display : Theme.body
    font.pixelSize: 14
    wrapMode: Text.WordWrap
    textFormat: Text.PlainText
    Accessible.role: Accessible.StaticText
    Accessible.name: text
}
