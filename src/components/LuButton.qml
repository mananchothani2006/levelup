import QtQuick
import QtQuick.Controls

Button {
    id: control
    property bool primary: false

    implicitWidth: Math.max(implicitContentWidth + leftPadding + rightPadding, primary ? 64 : 44)
    implicitHeight: primary ? 32 : 28
    leftPadding: primary ? 14 : 12
    rightPadding: primary ? 14 : 12
    topPadding: 0
    bottomPadding: 0
    focusPolicy: Qt.TabFocus

    contentItem: Text {
        text: control.text
        font.pixelSize: 12
        font.weight: control.primary ? Font.DemiBold : Font.Medium
        color: control.primary
            ? (control.enabled ? Tokens.onAccent : Tokens.textMuted)
            : (control.enabled ? Tokens.text : Tokens.textMuted)
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: Tokens.r
        color: {
            if (control.primary) {
                if (!control.enabled) return Tokens.raised
                if (control.down) return Qt.darker(Tokens.accent, 1.15)
                if (control.hovered) return Qt.lighter(Tokens.accent, 1.08)
                return Tokens.accent
            }
            if (!control.enabled) return "transparent"
            if (control.down) return Tokens.highlight
            if (control.hovered) return Tokens.raised
            return "transparent"
        }
        border.width: control.primary ? 0 : 1
        border.color: control.enabled ? Tokens.border : theme.withAlpha(Tokens.border, 0.5)
        opacity: control.enabled ? 1.0 : 0.6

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
