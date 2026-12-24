import QtQuick
import QtQuick.Layouts
import "."

// New versions and messages from the developer.
Scroller {
    id: root
    required property var app
    signal openUpdates()
    Component.onCompleted: Qt.callLater(app.markRead)

    Repeater {
        model: root.app.notices
        ColumnLayout {
            id: item
            required property var modelData
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 8
            Layout.bottomMargin: 16
            spacing: 4
            Words { text: item.modelData.title; font.pixelSize: 16; font.weight: Font.DemiBold; color: item.modelData.kind === "update" ? Theme.accent : Theme.text; Layout.fillWidth: true }
            Words { visible: text; text: item.modelData.text; color: Theme.secondary; Layout.fillWidth: true }
            Pill { visible: item.modelData.action !== ""; primary: item.modelData.kind === "update"; text: item.modelData.action; Layout.topMargin: 6; onClicked: item.modelData.kind === "update" ? root.openUpdates() : root.app.openUrl(item.modelData.url) }
        }
    }
    Words { visible: !root.app.notices.length; text: root.app.t.notifications_empty; font.pixelSize: 16; horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true; Layout.topMargin: 140 }
    Words { visible: !root.app.notices.length; text: root.app.t.notifications_hint; color: Theme.secondary; horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true; Layout.margins: 12; Layout.topMargin: 6 }
}
