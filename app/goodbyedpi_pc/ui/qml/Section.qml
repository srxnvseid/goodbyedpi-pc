import QtQuick
import QtQuick.Layouts
import "."

Words {
    font.pixelSize: 12
    font.weight: Font.DemiBold
    color: Theme.muted
    Layout.fillWidth: true
    Layout.leftMargin: 12
    Layout.topMargin: 18
    Layout.bottomMargin: 4
    Accessible.role: Accessible.Heading
}
