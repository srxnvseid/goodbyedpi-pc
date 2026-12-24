import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import "."

// A small window at the bottom right. No title bar of Windows, so there is no maximise button.
ApplicationWindow {
    id: root
    required property var app
    property var trail: []  // pages opened from Home
    readonly property string page: !app.termsAccepted ? "legal" : trail.length ? trail[trail.length - 1] : "home"
    readonly property var titles: ({ settings: app.t.settings_title, updates: app.t.pref_updates, notices: app.t.notifications, apps: app.t.pref_excluded_apps, legal: app.t.pref_legal })
    signal hiddenToTray()

    function openPage(name) { if (page !== name) trail = [...trail, name] }
    function back() { if (trail.length) trail = trail.slice(0, -1); else toTray() }
    function toTray() { hide(); hiddenToTray() }

    title: "GoodbyeDPI PC"
    width: 360
    height: 580
    minimumWidth: width; maximumWidth: width
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowSystemMenuHint | Qt.WindowMinimizeButtonHint | Qt.WindowCloseButtonHint
    color: Theme.base
    onClosing: close => { close.accepted = false; toTray() }
    onPageChanged: if (page === "updates" && !app.versions.list.length) Qt.callLater(app.checkNow)

    Shortcut { sequence: "Esc"; onActivated: root.back() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Item {
            Layout.fillWidth: true
            implicitHeight: 56
            DragHandler { target: null; onActiveChanged: if (active) root.startSystemMove() }
            RowLayout {
                anchors { fill: parent; leftMargin: root.trail.length ? 8 : 20; rightMargin: 8 }
                spacing: 0
                IconButton { visible: root.trail.length > 0; glyph: "back"; hint: root.app.t.back; onClicked: root.back() }
                Image { visible: !root.trail.length; source: "icons/app.svg"; sourceSize: Qt.size(48, 48); Layout.preferredWidth: 24; Layout.preferredHeight: 24 }
                Words {
                    text: root.page === "home" ? "GoodbyeDPI PC" : root.titles[root.page]
                    font.pixelSize: root.trail.length ? 18 : 15
                    font.weight: Font.DemiBold
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    Layout.leftMargin: root.trail.length ? 4 : 10
                    Layout.fillWidth: true
                    Accessible.role: Accessible.Heading
                }
                IconButton { visible: root.page === "home"; glyph: "bell"; hint: root.app.t.notifications; dot: root.app.unread; onClicked: root.openPage("notices") }
                IconButton { visible: root.page === "home"; glyph: "settings"; hint: root.app.t.settings_title; onClicked: root.openPage("settings") }
                IconButton { visible: root.page === "updates"; enabled: !root.app.versions.loading; glyph: "refresh"; hint: root.app.t.check_now; onClicked: root.app.checkNow() }
                IconButton { glyph: "minimise"; hint: root.app.t.minimise; onClicked: root.showMinimized(); contentItem.scale: .75 }
                IconButton { glyph: "close"; hint: root.app.t.close; back: "#C42B1C"; onClicked: root.toTray(); contentItem.scale: .75 }
            }
        }
        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            focus: true
            sourceComponent: ({ home, settings, updates, notices, apps, legal })[root.page]
        }
    }

    Component { id: home; Home { app: root.app; onOpenUpdates: root.openPage("updates") } }
    Component { id: settings; Settings { app: root.app; onOpen: page => root.openPage(page) } }
    Component { id: updates; Updates { app: root.app } }
    Component { id: notices; Notices { app: root.app; onOpenUpdates: root.openPage("updates") } }
    Component { id: apps; Apps { app: root.app } }
    Component { id: legal; Legal { app: root.app } }

    Sheet {
        id: question
        property var asked: ({})
        readonly property var now: root.app.dialog
        onNowChanged: if (now.title) { asked = now; open() } else close()
        onClosed: if (now.title) root.app.answer(false)
        title: asked.title ?? ""
        Words { text: question.asked.text ?? ""; color: Theme.secondary; Layout.fillWidth: true }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8
            Item { Layout.fillWidth: true }
            Pill { quiet: true; text: question.asked.no ?? ""; onClicked: root.app.answer(false) }
            Pill { visible: (question.asked.yes ?? "") !== ""; primary: true; Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; text: question.asked.yes ?? ""; onClicked: root.app.answer(true) }
        }
    }

    Rectangle {
        id: line
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 24 }
        width: said.implicitWidth + 32; height: 36; radius: 18
        color: Theme.raised
        opacity: 0
        visible: opacity > 0
        Words { id: said; anchors.centerIn: parent }
        SequentialAnimation { id: say; NumberAnimation { target: line; property: "opacity"; to: 1; duration: 140 } PauseAnimation { duration: 1600 } NumberAnimation { target: line; property: "opacity"; to: 0; duration: 160 } }
        Connections { target: root.app; function onSaid(text) { said.text = text; say.restart() } }
    }
}
