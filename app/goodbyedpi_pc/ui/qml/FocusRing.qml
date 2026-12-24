import QtQuick
import "."

// Only for people who use the keyboard.
Rectangle {
    anchors.fill: parent
    anchors.margins: -2
    color: "transparent"
    border { color: Theme.text; width: 2 }
    visible: parent?.parent?.visualFocus ?? false
}
