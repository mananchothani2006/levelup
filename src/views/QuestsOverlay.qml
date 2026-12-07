import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

FocusScope {
    required property var win
    property alias newArcInput: newArcInput

    anchors.fill: parent
    visible: win.questsVisible
    focus: visible
    onVisibleChanged: if (visible) forceActiveFocus()

    Rectangle {
        anchors.fill: parent
        color: Tokens.backdrop
    }

    MouseArea {
        anchors.fill: parent
        onClicked: win.questsVisible = false
    }

    Rectangle {
        width: Math.min(760, parent.width - 32)
        height: Math.min(questsOverlayLayout.implicitHeight + 48, parent.height - 28)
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
            id: questsOverlayLayout
            anchors.fill: parent
            anchors.margins: 24
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: qsTr("Main Quest Arcs & System Director")
                        color: "#f4f4f6"
                        font.pixelSize: 18
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: backend.gunaSummary
                        color: theme.accent
                        font.pixelSize: 12
                        font.bold: true
                    }
                }
                LuButton {
                    text: qsTr("Close")
                    onClicked: win.questsVisible = false
                }
            }

            Text {
                textFormat: Text.PlainText
                text: qsTr("SYSTEM DIRECTOR OFFERS  (Press Y to Accept top offer, N to Dismiss)")
                color: "#8e8e98"
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 1.1
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: backend.directorOffers
                    delegate: Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 50
                        color: "#1c1c22"
                        radius: Math.min(4, theme.radius)
                        border.color: "#2c2c38"
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: modelData.title
                                    color: "#f4f4f6"
                                    font.pixelSize: 13
                                    font.bold: true
                                }

                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: modelData.reasonLabel + "  •  " + modelData.difficulty + " ~" + modelData.estimatedMinutes + "m"
                                    color: "#9a9aa6"
                                    font.pixelSize: 11
                                }
                            }

                            Rectangle {
                                Layout.alignment: Qt.AlignVCenter
                                Layout.preferredHeight: 28
                                Layout.preferredWidth: overlayAcceptText.implicitWidth + 20
                                color: overlayAcceptArea.containsMouse ? theme.accent : (index === 0 ? "#242430" : "#1c1c24")
                                radius: Math.min(4, theme.radius)
                                border.color: theme.accent
                                border.width: 1

                                Text {
                                    id: overlayAcceptText
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: qsTr("Accept")
                                    color: overlayAcceptArea.containsMouse ? theme.accentForeground : theme.accent
                                    font.pixelSize: 12
                                    font.bold: true
                                }

                                MouseArea {
                                    id: overlayAcceptArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.acceptDirectorOffer(index)
                                }
                            }

                            Rectangle {
                                Layout.alignment: Qt.AlignVCenter
                                Layout.preferredHeight: 28
                                Layout.preferredWidth: overlayDismissText.implicitWidth + 20
                                color: overlayDismissArea.containsMouse ? "#282834" : "#16161c"
                                radius: Math.min(4, theme.radius)
                                border.color: "#2c2c38"
                                border.width: 1

                                Text {
                                    id: overlayDismissText
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: qsTr("Dismiss")
                                    color: overlayDismissArea.containsMouse ? "#f4f4f6" : "#b4b4c0"
                                    font.pixelSize: 12
                                    font.bold: true
                                }

                                MouseArea {
                                    id: overlayDismissArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.dismissDirectorOffer(index)
                                }
                            }
                        }
                    }
                }

                Text {
                    visible: backend.directorOffers.length === 0
                    textFormat: Text.PlainText
                    text: qsTr("All current System Director recommendations handled for today")
                    color: "#585864"
                    font.pixelSize: 12
                }
            }

            Text {
                textFormat: Text.PlainText
                text: qsTr("MAIN QUEST ARCS  (Tag tasks with &arc-name to link)")
                color: "#8e8e98"
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 1.1
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    color: "#16161a"
                    radius: Math.min(4, theme.radius)
                    border.color: newArcInput.activeFocus ? theme.accent : "#272730"
                    border.width: 1

                    TextInput {
                        id: newArcInput
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        color: "#f4f4f6"
                        font.pixelSize: 13
                        clip: true

                        Keys.onReturnPressed: {
                            const t = newArcInput.text.trim();
                            if (t.length > 0) {
                                backend.addQuestArc(t, "main", 100);
                                newArcInput.text = "";
                                newArcInput.focus = false;
                            }
                        }
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        visible: newArcInput.text.length === 0
                        textFormat: Text.PlainText
                        text: qsTr("New Main Quest arc title (e.g. ML Course)...")
                        color: "#6c6c7a"
                        font.pixelSize: 13
                    }
                }

                LuButton {
                    text: qsTr("Create Arc")
                    enabled: newArcInput.text.trim().length > 0
                    onClicked: {
                        const t = newArcInput.text.trim();
                        if (t.length > 0) {
                            backend.addQuestArc(t, "main", 100);
                            newArcInput.text = "";
                            newArcInput.focus = false;
                        }
                    }
                }

                LuButton {
                    flat: true
                    text: qsTr("Side (24h)")
                    enabled: newArcInput.text.trim().length > 0
                    onClicked: {
                        const t = newArcInput.text.trim();
                        if (t.length > 0) {
                            backend.addQuestArc(t, "side", 50);
                            newArcInput.text = "";
                            newArcInput.focus = false;
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: backend.questArcs
                    delegate: Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 54
                        color: "#1c1c22"
                        radius: Math.min(4, theme.radius)

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: "&" + modelData.title + (modelData.questType === "SIDE" ? qsTr("  [SIDE · 24h]") : qsTr("  [MAIN]"))
                                    color: "#f4f4f6"
                                    font.pixelSize: 13
                                    font.bold: true
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("%1/%2 tasks (%3%) • ~%4m left • +%5 XP")
                                          .arg(win.fmtInt(modelData.completedTasks))
                                          .arg(win.fmtInt(modelData.totalTasks))
                                          .arg(win.fmtInt(modelData.progressPct))
                                          .arg(win.fmtInt(modelData.remainingMinutes))
                                          .arg(win.fmtInt(modelData.xpReward))
                                    color: theme.accent
                                    font.pixelSize: 11
                                    font.bold: true
                                }

                                LuButton {
                                    flat: true
                                    text: qsTr("Delete")
                                    onClicked: backend.deleteQuestArc(modelData.id)
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 6
                                color: "#101014"
                                radius: Math.min(3, theme.radius)

                                Rectangle {
                                    width: parent.width * Math.min(1, Math.max(0, modelData.progressPct / 100.0))
                                    height: parent.height
                                    color: theme.accent
                                    radius: Math.min(3, theme.radius)
                                }
                            }
                        }
                    }
                }

                Text {
                    visible: backend.questArcs.length === 0
                    textFormat: Text.PlainText
                    text: qsTr("No active Main Quest arcs yet — create one above or tag any quest with &arc-name")
                    color: "#585864"
                    font.pixelSize: 12
                }
            }
        }
    }
}
