import QtQuick

Rectangle {
    id: chip
    property alias text: label.text
    property color textColor: Tokens.textSecondary
    property bool mono: false

    implicitWidth: label.implicitWidth + 16
    implicitHeight: 20
    radius: Math.max(0, Tokens.r - 2)
    color: Tokens.raised
    border.width: 0

    Text {
        id: label
        anchors.centerIn: parent
        font.pixelSize: 11
        font.family: chip.mono ? Tokens.monoFont : ""
        color: chip.textColor
        textFormat: Text.PlainText
    }
}
