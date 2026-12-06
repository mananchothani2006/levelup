import QtQuick
import QtQuick.Controls

Slider {
    id: control
    implicitWidth: 120
    implicitHeight: 20
    focusPolicy: Qt.TabFocus

    background: Rectangle {
        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.availableWidth
        height: 4
        radius: 2
        color: Tokens.highlight

        Rectangle {
            width: control.visualPosition * parent.width
            height: parent.height
            radius: 2
            color: Tokens.accent
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: 12
        height: 12
        radius: 6
        color: control.pressed ? Tokens.text : Tokens.accent
        border.width: control.visualFocus ? 2 : 0
        border.color: Tokens.text
    }
}
