import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "."

// A question or a list, over the page.
Popup {
    id: root
    property string title
    default property alias content: column.data
    anchors.centerIn: Overlay.overlay
    width: (Overlay.overlay?.width ?? 360) - 32
    height: Math.min(implicitHeight, (Overlay.overlay?.height ?? 560) - 48)
    modal: true
    focus: true
    padding: 20
    background: Rectangle { radius: 28; color: Theme.surface }
    Overlay.modal: Rectangle { color: "#A6000000" }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 140 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    contentItem: ColumnLayout {
        id: column
        spacing: 12
        Words { text: root.title; large: true; font.pixelSize: 20; font.weight: Font.DemiBold; Layout.fillWidth: true; Accessible.role: Accessible.Heading }
    }
}
