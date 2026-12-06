import QtQuick

// Non-color-only Guna indicator:
// Tamas = hollow circle, Sattva = filled circle, Rajas = ring with center dot.
Item {
    id: root
    property string guna: "Sattva"
    implicitWidth: 10
    implicitHeight: 10

    readonly property string norm: (guna || "").toLowerCase()
    readonly property bool isTamas: norm.indexOf("tamas") >= 0
    readonly property bool isRajas: norm.indexOf("rajas") >= 0

    Rectangle {
        anchors.fill: parent
        radius: 5
        color: (!root.isTamas && !root.isRajas) ? Tokens.sattva : "transparent"
        border.width: root.isTamas || root.isRajas ? 1.5 : 0
        border.color: root.isTamas ? Tokens.tamas : Tokens.rajas
    }

    Rectangle {
        visible: root.isRajas
        width: 4
        height: 4
        radius: 2
        anchors.centerIn: parent
        color: Tokens.rajas
    }
}
