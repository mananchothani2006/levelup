import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

FocusScope {
    required property var win
    property alias checkinIntentionInput: checkinIntentionInput

    id: checkinOverlay
    objectName: "checkinOverlay"
    anchors.fill: parent
    visible: win.checkinVisible
    focus: visible
    onVisibleChanged: if (visible) forceActiveFocus()

    Keys.onReturnPressed: {
        if (backend.submitMorningCheckin(win.checkinSleep, win.checkinEnergy, checkinIntentionInput.text))
            win.checkinVisible = false;
    }
    Keys.onEnterPressed: {
        if (backend.submitMorningCheckin(win.checkinSleep, win.checkinEnergy, checkinIntentionInput.text))
            win.checkinVisible = false;
    }

    Rectangle {
        anchors.fill: parent
        color: Tokens.backdrop
    }

    MouseArea {
        anchors.fill: parent
        onClicked: win.checkinVisible = false
    }

    Rectangle {
        width: Math.min(500, parent.width - 32)
        height: Math.min(checkinOverlayLayout.implicitHeight + 44, parent.height - 28)
        anchors.centerIn: parent
        color: Tokens.raised
        radius: Tokens.r
        border.color: Tokens.border
        border.width: 1
        clip: true

        MouseArea {
            anchors.fill: parent
        }

        ColumnLayout {
            id: checkinOverlayLayout
            anchors.fill: parent
            anchors.margins: 22
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: qsTr("Morning Check-in (G)")
                    color: "#f4f4f6"
                    font.pixelSize: 18
                    font.bold: true
                }

                LuGhostButton {
                    text: qsTr("Skip [Esc]")
                    onClicked: win.checkinVisible = false
                }
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                text: qsTr("Calibrates today's Gunas, capacity hint, and System Director offers.")
                color: Tokens.textMuted
                font.pixelSize: 12
            }

            // Sleep 1-5
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: qsTr("Sleep Quality")
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    font.bold: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: [
                            { score: 1, label: qsTr("1 · Rough") },
                            { score: 2, label: qsTr("2 · Low") },
                            { score: 3, label: qsTr("3 · Okay") },
                            { score: 4, label: qsTr("4 · Good") },
                            { score: 5, label: qsTr("5 · Deep") }
                        ]
                        delegate: LuButton {
                            Layout.fillWidth: true
                            text: modelData.label
                            primary: win.checkinSleep === modelData.score
                            onClicked: win.checkinSleep = modelData.score
                        }
                    }
                }
            }

            // Energy 1-5
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: qsTr("Current Energy")
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    font.bold: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: [
                            { score: 1, label: qsTr("1 · Drained") },
                            { score: 2, label: qsTr("2 · Tired") },
                            { score: 3, label: qsTr("3 · Steady") },
                            { score: 4, label: qsTr("4 · Sharp") },
                            { score: 5, label: qsTr("5 · Peak") }
                        ]
                        delegate: LuButton {
                            Layout.fillWidth: true
                            text: modelData.label
                            primary: win.checkinEnergy === modelData.score
                            onClicked: win.checkinEnergy = modelData.score
                        }
                    }
                }
            }

            // Optional Intention
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: qsTr("One-line Intention (optional)")
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    font.bold: true
                }

                LuField {
                    id: checkinIntentionInput
                    Layout.fillWidth: true
                    placeholderText: qsTr("What matters most today?")
                    onAccepted: {
                        if (backend.submitMorningCheckin(win.checkinSleep, win.checkinEnergy, checkinIntentionInput.text))
                            win.checkinVisible = false;
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: backend.todayCheckedIn
                        ? qsTr("Saved today: %1").arg(backend.todayCheckinSummary)
                        : qsTr("Press Enter to save")
                    color: Tokens.textMuted
                    font.pixelSize: 11
                }

                LuButton {
                    text: qsTr("Save Check-in")
                    primary: true
                    onClicked: {
                        if (backend.submitMorningCheckin(win.checkinSleep, win.checkinEnergy, checkinIntentionInput.text))
                            win.checkinVisible = false;
                    }
                }
            }
        }
    }
}
