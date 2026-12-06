import QtQuick

Rectangle {
    id: bar
    property real value: 0.0 // 0..1
    property color fillColor: Tokens.accent

    implicitWidth: 120
    implicitHeight: 4
    radius: 2
    color: Tokens.highlight
    clip: true

    Rectangle {
        width: Math.max(0, Math.min(1, bar.value)) * parent.width
        height: parent.height
        radius: 2
        color: bar.fillColor
        Behavior on width {
            enabled: !backend.reduceMotion
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
    }
}
