import QtQuick
import QtQuick.Controls

TextField {
    id: control

    implicitHeight: 32
    leftPadding: 10
    rightPadding: 10
    topPadding: 4
    bottomPadding: 4
    color: Tokens.text
    placeholderTextColor: Tokens.textMuted
    selectionColor: Tokens.highlight
    selectedTextColor: Tokens.text
    font.pixelSize: 13
    verticalAlignment: TextInput.AlignVCenter

    background: Rectangle {
        radius: Tokens.r
        color: Tokens.canvas
        border.width: 1
        border.color: control.activeFocus ? Tokens.accent : Tokens.border

        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            color: "transparent"
            radius: Tokens.r + 2
            border.width: 2
            border.color: Tokens.accent
            visible: control.activeFocus && control.focusReason !== Qt.MouseFocusReason
        }
    }
}
