import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "."

Scroller {
    id: root
    required property var app
    readonly property var t: app.t
    readonly property var v: app.versions
    readonly property var up: app.update
    readonly property bool downloading: v.download.title !== undefined

    ColumnLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        spacing: 2
        Words { text: root.t.updates_installed; font.pixelSize: 12; color: Theme.muted }
        RowLayout {
            spacing: 10
            Words { text: "v" + root.app.version; large: true; font.pixelSize: 26; font.weight: Font.DemiBold }
            Words { text: root.v.status; font.weight: Font.DemiBold; color: Theme.level(root.v.level); Layout.fillWidth: true }
        }
        Words { text: root.v.checked; font.pixelSize: 12; color: Theme.muted; Layout.fillWidth: true }
    }

    Rectangle {
        visible: root.up.tag !== "" || root.downloading
        Layout.fillWidth: true
        Layout.topMargin: 14
        implicitHeight: callout.implicitHeight + 28
        radius: 16
        color: Theme.accentSurface
        ColumnLayout {
            id: callout
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
            spacing: 6
            Words { text: root.downloading ? root.v.download.title : root.t.update_ready_format.replace("{0}", root.up.tag); font.weight: Font.DemiBold; Layout.fillWidth: true }
            Words { visible: !root.downloading; text: root.up.text; font.pixelSize: 13; color: Theme.secondary; maximumLineCount: 3; elide: Text.ElideRight; Layout.fillWidth: true }
            Rectangle {
                visible: root.downloading
                Layout.fillWidth: true
                Layout.topMargin: 4
                implicitHeight: 4
                radius: 2
                color: Theme.raised
                Rectangle { height: 4; radius: 2; width: parent.width * (root.v.download.share ?? 0); color: Theme.accent }
            }
            Words { visible: root.downloading; text: root.v.download.text ?? ""; font.pixelSize: 12; font.features: ({ "tnum": 1 }); color: Theme.secondary; Layout.fillWidth: true }
            Pill { visible: !root.downloading; primary: true; text: root.t.update_download_install; Layout.topMargin: 4; onClicked: root.app.install(root.up.tag) }
            Pill { visible: root.downloading; text: root.t.cancel; Layout.topMargin: 4; onClicked: root.app.cancelDownload() }
        }
    }
    Words { visible: text; text: root.v.hint; color: Theme.warn; Layout.fillWidth: true; Layout.margins: 12; Layout.bottomMargin: 0 }

    Section { text: root.t.updates_all_versions }
    ColumnLayout {
        visible: !root.v.list.length
        Layout.fillWidth: true
        Layout.leftMargin: 12
        spacing: 10
        Words { text: root.v.empty; color: Theme.secondary; Layout.fillWidth: true }
        RowLayout {
            visible: !root.v.loading
            spacing: 8
            Pill { text: root.t.retry; onClicked: root.app.checkNow() }
            Pill { quiet: true; text: root.t.open_github_releases; onClicked: root.app.openLink("releases") }
        }
    }
    Repeater {
        model: root.v.list
        ColumnLayout {
            id: item
            required property var modelData
            property bool all: false
            readonly property bool large: modelData.notes.length > 160 || modelData.notes.split("\n").length > 3
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 18
            spacing: 4
            RowLayout {
                spacing: 8
                Words { text: item.modelData.tag; font.pixelSize: 16; font.weight: Font.DemiBold }
                Words { text: item.modelData.label; font.pixelSize: 12; font.weight: Font.DemiBold; color: Theme.level(item.modelData.level); Layout.fillWidth: true }
            }
            Words { visible: text; text: item.modelData.meta; font.pixelSize: 12; color: Theme.muted; Layout.fillWidth: true }
            Words { visible: text; text: item.all ? item.modelData.notes : item.modelData.preview; font.pixelSize: 13; color: Theme.secondary; maximumLineCount: item.all ? 1000 : 3; elide: Text.ElideRight; Layout.fillWidth: true }
            RowLayout {
                Layout.topMargin: 4
                spacing: 4
                Pill { primary: item.modelData.newer; text: item.modelData.action; enabled: !root.downloading; onClicked: root.app.install(item.modelData.tag) }
                Pill { visible: item.large; quiet: true; text: item.all ? root.t.show_less : root.t.show_more; onClicked: item.all = !item.all }
            }
        }
    }
}
