import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

FocusScope {
    required property var win
    property alias reflectionInput: reflectionInput
    property alias perkSkillInput: perkSkillInput
    property alias perkRewardInput: perkRewardInput

    objectName: "reviewOverlay"
    anchors.fill: parent
    visible: win.reviewVisible
    focus: visible
    onVisibleChanged: if (visible) forceActiveFocus()

    Rectangle {
        anchors.fill: parent
        color: Tokens.backdrop
    }

    MouseArea {
        anchors.fill: parent
        onClicked: win.reviewVisible = false
    }

    Rectangle {
        width: Math.min(760, parent.width - 32)
        height: Math.min(reviewOverlayLayout.implicitHeight + 44, parent.height - 28)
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
            id: reviewOverlayLayout
            anchors.fill: parent
            anchors.margins: 22
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: qsTr("Weekly Review, Gate Trials & Skill Perks (W)")
                    color: "#f4f4f6"
                    font.pixelSize: 18
                    font.bold: true
                }

                LuButton {
                    text: qsTr("Export Markdown")
                    onClicked: backend.exportMarkdownJournal("")
                }

                LuButton {
                    text: qsTr("Close")
                    onClicked: win.reviewVisible = false
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                color: "#1c1c24"
                radius: Math.min(4, theme.radius)
                border.color: "#2c2c38"
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 4

                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: backend.weeklyReview.summaryText || ""
                        color: "#f4f4f6"
                        font.pixelSize: 13
                        font.bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: qsTr("Calibration: %1").arg(backend.calibrationSummary)
                        color: theme.accent
                        font.pixelSize: 12
                    }
                }
            }

            // Weekly Reflection Row (+25 XP & +1 WISDOM)
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    color: "#141418"
                    radius: Math.min(4, theme.radius)
                    border.color: reflectionInput.activeFocus ? theme.accent : "#272730"
                    border.width: 1

                    TextInput {
                        id: reflectionInput
                        objectName: "reflectionInput"
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        color: "#f4f4f6"
                        font.pixelSize: 13
                        clip: true
                        text: backend.weeklyReview.reflectionText || ""

                        Keys.onReturnPressed: {
                            if (reflectionInput.text.trim().length > 0) {
                                backend.submitWeeklyReflection(reflectionInput.text);
                                reflectionInput.focus = false;
                            }
                        }
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        visible: reflectionInput.text.length === 0
                        textFormat: Text.PlainText
                        text: qsTr("1-line weekly reflection (awards +25 XP & +1 WISDOM)...")
                        color: "#6c6c7a"
                        font.pixelSize: 12
                    }
                }

                LuButton {
                    primary: !backend.weeklyReview.reflectionSubmitted
                    text: backend.weeklyReview.reflectionSubmitted ? qsTr("Update Reflection") : qsTr("Save (+25 XP)")
                    onClicked: {
                        if (reflectionInput.text.trim().length > 0) {
                            backend.submitWeeklyReflection(reflectionInput.text);
                            reflectionInput.focus = false;
                        }
                    }
                }
            }

            // Rank-Up Gate Trials Section
            Text {
                textFormat: Text.PlainText
                text: qsTr("RANK-UP GATE TRIALS")
                color: "#8e8e98"
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 1.1
            }

            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: 118
                clip: true
                spacing: 5
                model: backend.rankTrials

                delegate: Rectangle {
                    width: ListView.view.width
                    height: trialCol.implicitHeight + 16
                    color: "#1c1c24"
                    radius: Math.min(4, theme.radius)
                    border.color: modelData.eligible ? theme.accent : "#282834"
                    border.width: 1

                    ColumnLayout {
                        id: trialCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 8
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.preferredHeight: 20
                                Layout.preferredWidth: trialBadgeText.implicitWidth + 10
                                color: modelData.status === "passed"
                                       ? "#1e3a2a"
                                       : (modelData.eligible ? theme.accent : "#252530")
                                radius: Math.min(3, theme.radius)

                                Text {
                                    id: trialBadgeText
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: modelData.fromRank + "→" + modelData.toRank + " " + modelData.status.toUpperCase()
                                    color: modelData.eligible ? theme.accentForeground : "#d4d4dc"
                                    font.pixelSize: 10
                                    font.bold: true
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: modelData.title + "  •  " + modelData.requirementSummary
                                color: "#d4d4dc"
                                font.pixelSize: 12
                            }

                            LuButton {
                                visible: modelData.eligible === true
                                primary: true
                                text: qsTr("Start Trial")
                                onClicked: backend.startRankTrial(modelData.id)
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 10
                            visible: modelData.status !== "passed"
                            Repeater {
                                model: modelData.checklist || []
                                delegate: Text {
                                    textFormat: Text.PlainText
                                    text: (modelData.met ? "[✓] " : "[ ] ") + modelData.label
                                    color: modelData.met ? "#7dd3a8" : "#8e8e98"
                                    font.pixelSize: 11
                                }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: modelData.status !== "passed" && (modelData.unlocksPreview || "") !== ""
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: qsTr("This gate opens: %1").arg(modelData.unlocksPreview)
                            color: Tokens.textMuted
                            font.pixelSize: 11
                        }
                    }
                }
            }

            // Skill Mastery Perks Builder (Lv.10 / Lv.25 / Lv.50)
            Text {
                textFormat: Text.PlainText
                text: qsTr("SKILL MASTERY PERKS (LV.10 / LV.25 / LV.50)")
                color: "#8e8e98"
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 1.1
            }

            RowLayout {
                id: perkBuilderRow
                property int selectedLevel: 10
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 130
                    Layout.preferredHeight: 34
                    color: "#141418"
                    radius: Math.min(4, theme.radius)
                    border.color: perkSkillInput.activeFocus ? theme.accent : "#272730"
                    border.width: 1

                    TextInput {
                        id: perkSkillInput
                        objectName: "perkSkillInput"
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        color: "#f4f4f6"
                        font.pixelSize: 12
                        clip: true
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        visible: perkSkillInput.text.length === 0
                        textFormat: Text.PlainText
                        text: qsTr("#skill")
                        color: "#6c6c7a"
                        font.pixelSize: 12
                    }
                }

                LuButton {
                    text: "Lv." + perkBuilderRow.selectedLevel
                    onClicked: {
                        if (perkBuilderRow.selectedLevel === 10) perkBuilderRow.selectedLevel = 25;
                        else if (perkBuilderRow.selectedLevel === 25) perkBuilderRow.selectedLevel = 50;
                        else perkBuilderRow.selectedLevel = 10;
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    color: "#141418"
                    radius: Math.min(4, theme.radius)
                    border.color: perkRewardInput.activeFocus ? theme.accent : "#272730"
                    border.width: 1

                    TextInput {
                        id: perkRewardInput
                        objectName: "perkRewardInput"
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        color: "#f4f4f6"
                        font.pixelSize: 12
                        clip: true
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        visible: perkRewardInput.text.length === 0
                        textFormat: Text.PlainText
                        text: qsTr("Custom milestone reward...")
                        color: "#6c6c7a"
                        font.pixelSize: 12
                    }
                }

                LuButton {
                    text: qsTr("Set Perk")
                    onClicked: {
                        if (backend.setSkillPerk(perkSkillInput.text, perkBuilderRow.selectedLevel, perkRewardInput.text)) {
                            perkRewardInput.text = "";
                            perkSkillInput.focus = false;
                            perkRewardInput.focus = false;
                        }
                    }
                }
            }
        }
    }
}
