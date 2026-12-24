import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "."

// Terms and privacy. Shown before anything else until they are accepted, and from Settings.
ColumnLayout {
    id: root
    required property var app
    readonly property bool asking: !app.termsAccepted
    property string which: "privacy"
    spacing: 0

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        Layout.bottomMargin: 6
        spacing: 4
        Repeater {
            model: ["privacy", "terms"]
            Pill {
                required property string modelData
                implicitHeight: 32
                quiet: root.which !== modelData
                text: root.app.t[modelData]
                font.pixelSize: 13
                Layout.fillWidth: true
                onClicked: { root.which = modelData; text_.contentY = 0 }
            }
        }
    }
    Scroller {
        id: text_
        Layout.fillWidth: true
        Layout.fillHeight: true
        Repeater {
            model: root.app.legal(root.which, root.app.language)
            Words {
                required property string modelData
                readonly property bool heading: modelData.startsWith("#")
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                Layout.topMargin: modelData.startsWith("## ") ? 14 : 0
                Layout.bottomMargin: 8
                textFormat: heading ? Text.PlainText : Text.MarkdownText
                text: heading ? modelData.replace(/^#+ /, "") : modelData
                color: heading ? Theme.text : Theme.secondary
                font.pixelSize: modelData.startsWith("## ") ? 15 : heading ? 20 : 13
                font.weight: heading ? Font.DemiBold : Font.Normal
            }
        }
    }
    ColumnLayout {
        visible: root.asking
        Layout.fillWidth: true
        Layout.margins: 16
        Layout.topMargin: 10
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: root.app.languages
                Pill { required property var modelData; implicitHeight: 30; quiet: root.app.language !== modelData.value; text: modelData.text; Layout.fillWidth: true; onClicked: root.app.setLanguage(modelData.value) }
            }
        }
        AbstractButton {
            id: agree
            checkable: true
            Layout.fillWidth: true
            implicitWidth: 100
            implicitHeight: Math.max(32, label.implicitHeight + 8)
            Accessible.role: Accessible.CheckBox
            Accessible.name: label.text
            background: Rectangle { color: "transparent"; FocusRing { radius: 6 } }
            contentItem: Item {
                Rectangle {
                    id: box
                    width: 20; height: 20; radius: 5
                    anchors.verticalCenter: parent.verticalCenter
                    color: agree.checked ? Theme.accent : Theme.hover
                    Icon { anchors.centerIn: parent; visible: agree.checked; name: "check"; size: 13; color: Theme.accentOn }
                }
                Words { id: label; anchors { left: box.right; right: parent.right; leftMargin: 10; verticalCenter: parent.verticalCenter } text: root.app.t.legal_agree; font.pixelSize: 13; Accessible.ignored: true }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Pill { quiet: true; text: root.app.t.quit; onClicked: Qt.quit() }
            Pill { primary: true; enabled: agree.checked; text: root.app.t.legal_continue; Layout.fillWidth: true; onClicked: Qt.callLater(root.app.acceptTerms) }
        }
    }
}
