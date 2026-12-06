import QtQuick
import QtQuick.Controls

Button {
    id: control

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: 28
    leftPadding: 8
    rightPadding: 8
    topPadding: 0
    bottomPadding: 0
    focusPolicy: Qt.TabFocus

    contentItem: Text {
        text: control.text
        font.pixelSize: 12
        font.weight: Font.Medium
        color: !control.enabled
            ? theme.withAlpha(Tokens.textMuted, 0.5)
            : (control.hovered ? Tokens.text : Tokens.textMuted)
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: Tokens.r
        color: {
            if (!control.enabled) return "transparent"
            if (control.down) return Tokens.highlight
            if (control.hovered) return Tokens.raised
            return "transparent"
        }
        border.width: 0

        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            color: "transparent"
            radius: Tokens.r + 2
            border.width: 2
            border.color: Tokens.accent
            visible: control.visualFocus
        }
    }
}
