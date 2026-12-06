import QtQuick

// 7 Rupak tala pips grouped 3 + 2 + 2; khali (rest day) renders as a wave mark.
Row {
    id: root
    property int activeDays: 0
    property bool restToday: false
    spacing: 3

    Repeater {
        model: 7
        delegate: Item {
            readonly property bool isActive: index < root.activeDays
            readonly property bool isKhaliPip: root.restToday && index === 0
            readonly property int extraGap: (index === 2 || index === 4) ? 5 : 0
            width: 8 + extraGap
            height: 10

            // Standard beat pip (filled circle if active, hollow ring otherwise)
            Rectangle {
                visible: !isKhaliPip
                x: 0
                anchors.verticalCenter: parent.verticalCenter
                width: 7
                height: 7
                radius: 3.5
                color: isActive ? Tokens.accent : "transparent"
                border.width: 1.2
                border.color: isActive ? Tokens.accent : Tokens.textMuted
            }

            // Khali (empty beat / rest day) small wave mark
            Canvas {
                visible: isKhaliPip
                x: 0
                anchors.verticalCenter: parent.verticalCenter
                width: 8
                height: 8
                onPaint: {
                    const ctx = getContext("2d");
                    ctx.clearRect(0, 0, width, height);
                    ctx.strokeStyle = Tokens.tamas;
                    ctx.lineWidth = 1.5;
                    ctx.lineCap = "round";
                    ctx.beginPath();
                    ctx.moveTo(0.5, 4.5);
                    ctx.quadraticCurveTo(2.2, 1.5, 4.0, 4.5);
                    ctx.quadraticCurveTo(5.8, 7.5, 7.5, 4.5);
                    ctx.stroke();
                }
            }
        }
    }
}
