import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "."

// A button. Primary: green, for the one thing to do.
AbstractButton {
    id: root
    property bool primary: false
    property bool quiet: false
    property string glyph
    readonly property color ink: primary ? Theme.accentOn : quiet && !hovered ? Theme.secondary : Theme.text
    implicitHeight: 36
    implicitWidth: Math.max(72, line.implicitWidth + (quiet ? 20 : 28))
    hoverEnabled: true
    opacity: enabled ? 1 : .45
    Accessible.name: text
    contentItem: Item {
        RowLayout {
            id: line
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width)
            spacing: 6
            Icon { visible: root.glyph !== ""; name: root.glyph; size: 14; color: root.ink }
            Words {
                text: root.text
                font.weight: Font.DemiBold
                color: root.ink
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                Layout.fillWidth: true
                Accessible.ignored: true
            }
        }
    }
    background: Rectangle {
        radius: height / 2
        color: root.primary ? (root.hovered ? Theme.accentHover : Theme.accent)
             : root.quiet ? (root.hovered ? Theme.raised : "transparent") : (root.hovered ? Theme.hover : Theme.raised)
        FocusRing { radius: 20 }
    }
}
