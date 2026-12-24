import QtQuick
import QtQuick.Controls.Basic
import "."

AbstractButton {
    id: root
    property string glyph
    property string hint
    property bool dot: false
    property color back: Theme.raised
    implicitWidth: 40
    implicitHeight: 40
    hoverEnabled: true
    Accessible.name: hint
    contentItem: Icon {
        name: root.glyph
        color: root.hovered ? Theme.text : Theme.secondary
        Rectangle {
            visible: root.dot
            x: parent.width / 2 + 4; y: parent.height / 2 - 10
            width: 7; height: 7; radius: 4
            color: Theme.accent
        }
    }
    background: Rectangle {
        radius: 8
        color: root.hovered ? root.back : "transparent"
        opacity: root.pressed ? .7 : 1
        FocusRing { radius: 10 }
    }
}
