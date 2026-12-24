import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes
import "."

// One switch, nothing around it.
Item {
    id: root
    required property var app
    signal openUpdates()
    readonly property bool on: app.state === "on"
    readonly property bool starting: app.state === "starting"
    readonly property var up: app.update

    Rectangle {
        id: notice
        readonly property bool update: root.up.banner
        readonly property bool shown: update || root.app.blocked
        anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 20; rightMargin: 20; topMargin: 4 }
        height: shown ? words.implicitHeight + 28 : 0
        radius: 16
        color: update ? Theme.accentSurface : Theme.warnSurface
        visible: opacity > 0
        opacity: shown ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: notice.shown ? 200 : 160 } }
        ColumnLayout {
            id: words
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
            spacing: 4
            Words { visible: notice.update; text: root.up.title; font.weight: Font.DemiBold; Layout.fillWidth: true }
            Words {
                text: notice.update ? root.up.text : root.app.t.blocked_warning
                font.pixelSize: 13
                color: notice.update ? Theme.secondary : Theme.warn
                maximumLineCount: notice.update ? 2 : 6
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            RowLayout {
                visible: notice.update
                Layout.topMargin: 6
                spacing: 8
                Pill { primary: true; text: root.up.action; onClicked: { root.openUpdates(); root.app.install(root.up.tag) } }
                Pill { quiet: true; text: root.app.t.update_later; onClicked: root.app.dismissUpdate() }
            }
        }
    }

    ColumnLayout {
        anchors { left: parent.left; right: parent.right; margins: 20; top: notice.bottom; bottom: shortcuts.top }
        spacing: 0
        Item { Layout.fillHeight: true }
        AbstractButton {
            id: disc
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: notice.shown ? 132 : 168
            implicitHeight: implicitWidth
            hoverEnabled: true
            focus: true
            scale: pressed ? .96 : 1
            Behavior on scale { NumberAnimation { duration: disc.pressed ? 80 : 140 } }
            Accessible.name: root.on || root.starting ? root.app.t.power_desc_on : root.app.t.power_desc
            onClicked: root.app.toggle()
            background: Rectangle {
                radius: width / 2
                color: root.on ? (disc.hovered ? Theme.accentHover : Theme.accent) : (disc.hovered ? Theme.hover : Theme.raised)
                Behavior on color { ColorAnimation { duration: 220 } }
                Rectangle { anchors.fill: parent; anchors.margins: -6; radius: width / 2; color: "transparent"; visible: disc.visualFocus; border { width: 2; color: Theme.text } }
            }
            contentItem: Icon {
                name: "power"
                size: disc.width * .3
                color: root.on ? Theme.accentOn : Theme.secondary
                Behavior on color { ColorAnimation { duration: 220 } }
            }
            Shape {
                anchors.centerIn: parent
                width: parent.width + 20; height: width
                visible: root.starting
                preferredRendererType: Shape.CurveRenderer
                RotationAnimation on rotation { running: root.starting; from: 0; to: 360; duration: 1100; loops: Animation.Infinite }
                ShapePath {
                    strokeColor: Theme.accent; strokeWidth: 2; fillColor: "transparent"; capStyle: ShapePath.RoundCap
                    PathAngleArc { centerX: disc.width / 2 + 10; centerY: centerX; radiusX: disc.width / 2 + 8; radiusY: radiusX; startAngle: 0; sweepAngle: 90 }
                }
            }
        }
        Words {
            text: root.app.t["status_" + root.app.state]
            large: true; font.pixelSize: 26
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
            Layout.topMargin: 28
            Accessible.role: Accessible.Heading
        }
        Words {
            text: root.app.detail
            font.features: ({ "tnum": 1 })
            color: Theme.secondary
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
            Layout.topMargin: 6
        }
        Item { Layout.fillHeight: true }
    }

    RowLayout {
        id: shortcuts
        anchors { bottom: languages.top; horizontalCenter: parent.horizontalCenter; bottomMargin: 6 }
        spacing: 4
        Pill { quiet: true; glyph: "report"; text: root.app.t.report_problem; onClicked: root.app.openLink("issues") }
        Pill { quiet: true; glyph: "share"; text: root.app.t.share_app; onClicked: root.app.share() }
    }

    // AZ / EN / RU, as on the phone
    Rectangle {
        id: languages
        anchors { bottom: footer.top; horizontalCenter: parent.horizontalCenter; bottomMargin: 2 }
        width: bar.implicitWidth + 8
        height: bar.implicitHeight + 8
        radius: height / 2
        color: Theme.surface
        Accessible.role: Accessible.Grouping
        Accessible.name: root.app.t.language_bar_desc
        RowLayout {
            id: bar
            anchors.centerIn: parent
            spacing: 0
            Repeater {
                model: root.app.languages
                AbstractButton {
                    id: tongue
                    required property var modelData
                    readonly property bool picked: modelData.value === root.app.language
                    implicitWidth: 48
                    implicitHeight: 30
                    hoverEnabled: true
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.text
                    Accessible.checked: picked
                    onClicked: root.app.setLanguage(modelData.value)
                    background: Rectangle { radius: 15; color: tongue.picked || tongue.hovered ? Theme.raised : "transparent"; FocusRing { radius: 17 } }
                    contentItem: Words {
                        text: tongue.modelData.value.toUpperCase()
                        font.pixelSize: 12
                        font.weight: tongue.picked ? Font.DemiBold : Font.Normal
                        color: tongue.picked ? Theme.text : Theme.muted
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        Accessible.ignored: true
                    }
                }
            }
        }
    }

    AbstractButton {
        id: footer
        readonly property bool ready: root.up.tag !== "" && !root.up.banner
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 10 }
        implicitHeight: 40
        implicitWidth: line.implicitWidth + 32
        hoverEnabled: true
        Accessible.name: line.text
        onClicked: root.openUpdates()
        background: Rectangle { radius: 20; color: footer.hovered ? Theme.surface : "transparent"; FocusRing { radius: 22 } }
        contentItem: Words {
            id: line
            text: footer.ready ? root.up.title : "GoodbyeDPI PC v" + root.app.version + " · @srxnvseid"
            font.pixelSize: 12
            color: footer.ready ? Theme.accent : Theme.muted
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.NoWrap
            Accessible.ignored: true
        }
    }
}
