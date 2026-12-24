import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "."

// One flat line of the settings: a title, a detail, and a switch or an arrow.
AbstractButton {
    id: root
    property string title
    property string detail
    property bool toggle: false
    property bool on: false
    property bool arrow: false
    property string picked
    signal switched(bool on)
    Layout.fillWidth: true
    implicitWidth: 100
    implicitHeight: Math.max(48, line.implicitHeight + 20)
    hoverEnabled: true
    activeFocusOnTab: true
    onClicked: if (toggle) switched(!on)
    Accessible.role: toggle ? Accessible.CheckBox : Accessible.Button
    Accessible.name: title
    Accessible.description: detail
    Accessible.checkable: toggle
    Accessible.checked: on
    background: Rectangle {
        radius: 10
        color: root.hovered ? Theme.surface : "transparent"
        FocusRing { anchors.margins: 0; radius: 10 }
    }
    contentItem: Item {
        RowLayout {
            id: line
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 12 }
            spacing: 14
            ColumnLayout {
                spacing: 2
                Words { text: root.title; font.pixelSize: 15; Layout.fillWidth: true; Accessible.ignored: true }
                Words { visible: text; text: root.detail; font.pixelSize: 13; color: Theme.secondary; Layout.fillWidth: true; Accessible.ignored: true }
            }
            Words { visible: text; text: root.picked; font.pixelSize: 13; color: Theme.secondary; Layout.maximumWidth: 110; wrapMode: Text.NoWrap; elide: Text.ElideRight }
            Icon { visible: root.arrow; name: "next"; size: 12 }
            Rectangle {
                visible: root.toggle
                implicitWidth: 40
                implicitHeight: 20
                radius: 10
                color: root.on ? Theme.accent : Theme.hover
                Behavior on color { ColorAnimation { duration: 160 } }
                Rectangle {
                    width: 12; height: 12; radius: 6
                    y: 4
                    x: root.on ? 24 : 4
                    color: root.on ? Theme.accentOn : Theme.secondary
                    Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                }
            }
        }
    }
}
