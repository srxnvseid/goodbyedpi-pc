import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "."

// One scrolling column.
Flickable {
    id: root
    default property alias content: column.data
    property alias spacing: column.spacing
    contentWidth: width
    contentHeight: column.implicitHeight + 24
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    ScrollBar.vertical: ScrollBar {
        id: bar
        policy: root.contentHeight > root.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        padding: 2
        contentItem: Rectangle { implicitWidth: bar.hovered || bar.pressed ? 6 : 3; radius: 3; color: Theme.hover }
    }
    ColumnLayout {
        id: column
        x: 12
        width: root.width - 24
        spacing: 0
    }
}
