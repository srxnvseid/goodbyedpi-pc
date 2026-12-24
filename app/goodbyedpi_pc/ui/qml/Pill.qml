import QtQuick
import QtQuick.Controls.Basic
import "."

// A button. Primary: green, for the one thing to do.
AbstractButton {
    id: root
    property bool primary: false
    property bool quiet: false
    implicitHeight: 36
    implicitWidth: Math.max(72, label.implicitWidth + (quiet ? 20 : 28))
    hoverEnabled: true
    opacity: enabled ? 1 : .45
    Accessible.name: text
    contentItem: Words {
        id: label
        text: root.text
        font.weight: Font.DemiBold
        color: root.primary ? Theme.accentOn : root.quiet && !root.hovered ? Theme.secondary : Theme.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
        Accessible.ignored: true
    }
    background: Rectangle {
        radius: height / 2
        color: root.primary ? (root.hovered ? Theme.accentHover : Theme.accent)
             : root.quiet ? (root.hovered ? Theme.raised : "transparent") : (root.hovered ? Theme.hover : Theme.raised)
        FocusRing { radius: 20 }
    }
}
