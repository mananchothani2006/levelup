import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Rectangle {
    property alias pustakaSceneTimer: pustakaSceneTimer

    id: pustakaSceneOverlay
    property int volume: 0
    visible: volume > 0
    anchors.fill: parent
    color: Qt.rgba(0, 0, 0, 0.78)
    z: 220

    Timer {
        id: pustakaSceneTimer
        interval: 30000
        onTriggered: pustakaSceneOverlay.volume = 0
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            pustakaSceneTimer.stop();
            pustakaSceneOverlay.volume = 0;
        }
    }

    Keys.onEscapePressed: {
        pustakaSceneTimer.stop();
        pustakaSceneOverlay.volume = 0;
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 520)
        spacing: 14

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            text: qsTr("You have walked to the end of the ladder. This is what you made.")
            color: Tokens.text
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: qsTr("Pustaka I is now open in Lekha. (Esc or click to continue)")
            color: Tokens.textMuted
            font.pixelSize: 12
        }
    }
}
