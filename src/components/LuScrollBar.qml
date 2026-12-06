import QtQuick
import QtQuick.Controls

ScrollBar {
    id: control
    implicitWidth: orientation === Qt.Vertical ? 4 : 0
    implicitHeight: orientation === Qt.Horizontal ? 4 : 0
    padding: 0
    visible: size < 1.0

    contentItem: Rectangle {
        implicitWidth: 4
        implicitHeight: 4
        radius: 2
        color: control.pressed ? Tokens.textMuted : Tokens.highlight
        opacity: (control.hovered || control.pressed || control.active) ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 150 } }
    }

    background: Item {}
}
