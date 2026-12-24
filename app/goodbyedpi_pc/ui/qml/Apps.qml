import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import "."

// Programs that connect directly.
Scroller {
    id: root
    required property var app
    readonly property var chosen: app.values.excluded_apps
    property var running: []
    function refresh() { running = app.openPrograms() }
    Component.onCompleted: refresh()
    onChosenChanged: refresh()

    component Program: RowLayout {
        id: program
        property string name
        property string action
        signal picked()
        spacing: 8
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.minimumHeight: 44
        Words { text: program.name; font.pixelSize: 15; elide: Text.ElideMiddle; wrapMode: Text.NoWrap; Layout.fillWidth: true }
        Pill { quiet: true; text: program.action; Accessible.name: program.action + " " + program.name; onClicked: program.picked() }
    }

    Words { text: root.app.t.pref_excluded_apps_summary; color: Theme.secondary; Layout.fillWidth: true; Layout.margins: 12; Layout.topMargin: 4; Layout.bottomMargin: 0 }
    Section { text: root.app.t.apps_chosen }
    Words { visible: !root.chosen.length; text: root.app.t.apps_none; color: Theme.muted; Layout.leftMargin: 12; Layout.fillWidth: true }
    Repeater {
        model: root.chosen
        Program { required property string modelData; name: modelData; action: root.app.t.apps_remove; onPicked: root.app.includeProgram(modelData) }
    }
    Section { text: root.app.t.apps_running }
    Repeater {
        model: root.running
        Program { required property string modelData; name: modelData; action: root.app.t.apps_add_one; onPicked: root.app.excludeProgram(modelData) }
    }
    Pill { text: root.app.t.apps_add; Layout.leftMargin: 12; Layout.topMargin: 12; onClicked: file.open() }
    FileDialog { id: file; nameFilters: ["*.exe"]; onAccepted: root.app.excludeProgram(selectedFile) }
}
