import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "."

// Pick one of a few.
Sheet {
    id: root
    property var options: []
    property string current
    signal chosen(string value)
    Flickable {
        Layout.fillWidth: true
        Layout.fillHeight: true
        implicitHeight: list.implicitHeight
        contentHeight: list.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ColumnLayout {
            id: list
            width: parent.width
            spacing: 0
            Repeater {
                model: root.options
                AbstractButton {
                    id: option
                    required property var modelData
                    readonly property bool picked: modelData.value === root.current
                    Layout.fillWidth: true
                    implicitWidth: 100
                    implicitHeight: Math.max(44, words.implicitHeight + 16)
                    hoverEnabled: true
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.text
                    Accessible.description: modelData.detail ?? ""
                    Accessible.checked: picked
                    onClicked: { root.close(); root.chosen(modelData.value) }
                    background: Rectangle { radius: 10; color: option.hovered ? Theme.raised : "transparent"; FocusRing { anchors.margins: 0; radius: 10 } }
                    contentItem: Item {
                        RowLayout {
                            id: words
                            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: 8; rightMargin: 8 }
                            spacing: 10
                            ColumnLayout {
                                spacing: 1
                                Words { text: option.modelData.text; font.pixelSize: 15; color: option.picked ? Theme.accent : Theme.text; Layout.fillWidth: true; Accessible.ignored: true }
                                Words { visible: text; text: option.modelData.detail ?? ""; font.pixelSize: 12; color: Theme.secondary; Layout.fillWidth: true; Accessible.ignored: true }
                            }
                            Icon { name: "check"; opacity: option.picked ? 1 : 0; color: Theme.accent }
                        }
                    }
                }
            }
        }
    }
}
