import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

ApplicationWindow {
    id: widgetWin
    width: 410
    height: 560
    visible: true
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    title: qsTr("LevelUp Widget")

    property bool _closing: false

    onActiveChanged: {
        if (!active && !_closing) {
            closeWidget();
        }
    }

    function closeWidget() {
        if (_closing) return;
        _closing = true;
        Qt.quit();
    }

    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: widgetWin.closeWidget()
    }

    Rectangle {
        anchors.fill: parent
        color: Tokens.canvas
        radius: Tokens.r
        border.color: Tokens.border
        border.width: 1
        clip: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            // 1. Header Anchor: Level, Rank, Guna, Rhythm + Quick Actions
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    RowLayout {
                        spacing: 6
                        Text {
                            text: qsTr("LVL %1").arg(backend.level)
                            color: Tokens.text
                            font.pixelSize: 15
                            font.bold: true
                        }
                        Rectangle {
                            color: Tokens.surface
                            radius: 4
                            border.color: Tokens.border
                            border.width: 1
                            implicitWidth: rankLbl.implicitWidth + 10
                            implicitHeight: 20
                            Text {
                                id: rankLbl
                                anchors.centerIn: parent
                                text: backend.rank
                                color: Tokens.accent
                                font.pixelSize: 11
                                font.bold: true
                            }
                        }
                        GunaMark {
                            guna: backend.gunaState
                        }
                        LayaPips {
                            activeDays: backend.rhythmDays
                            restToday: backend.todayIsRest
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: qsTr("%1 / %2 XP (%3%) · %4/7d")
                            .arg(backend.totalXp)
                            .arg(backend.requiredXp)
                            .arg(backend.xpPercentage)
                            .arg(backend.rhythmDays)
                        color: Tokens.textMuted
                        font.pixelSize: 11
                    }
                }

                LuGhostButton {
                    text: backend.todayIsRest ? qsTr("Rest ✓") : qsTr("Rest")
                    onClicked: backend.toggleRestDay()
                }
                LuGhostButton {
                    text: qsTr("Undo")
                    onClicked: backend.undoLastEvent()
                }
                LuButton {
                    text: qsTr("Open")
                    primary: true
                    onClicked: {
                        backend.openFullApp();
                        widgetWin.closeWidget();
                    }
                }
            }

            LuProgressBar {
                Layout.fillWidth: true
                value: backend.xpPercentage / 100.0
            }

            // 2. Morning Check-in / Today's Intention
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: checkinCol.implicitHeight + 14
                color: Tokens.surface
                radius: Tokens.r
                border.color: Tokens.border
                border.width: 1

                ColumnLayout {
                    id: checkinCol
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        visible: backend.todayCheckedIn
                        spacing: 6
                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: backend.todayIntention.length > 0
                                ? qsTr("Focus: %1").arg(backend.todayIntention)
                                : backend.todayCheckinSummary
                            color: Tokens.textSecondary
                            font.pixelSize: 12
                        }
                        Text {
                            text: qsTr("E:%1/5").arg(backend.todayEnergyScore)
                            color: Tokens.accent
                            font.pixelSize: 11
                            font.bold: true
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: !backend.todayCheckedIn
                        spacing: 6
                        Text {
                            text: qsTr("Energy:")
                            color: Tokens.textSecondary
                            font.pixelSize: 12
                            font.bold: true
                        }
                        Repeater {
                            model: [1, 2, 3, 4, 5]
                            delegate: LuGhostButton {
                                Layout.fillWidth: true
                                text: String(modelData)
                                onClicked: backend.submitMorningCheckin(3, modelData, "")
                            }
                        }
                    }
                }
            }

            // 3. Active Dhyana Session Card
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: dhyanaRow.implicitHeight + 16
                color: Tokens.raised
                radius: Tokens.r
                border.color: backend.dhyanaActive ? Tokens.accent : Tokens.border
                border.width: 1

                RowLayout {
                    id: dhyanaRow
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: backend.dhyanaActive
                                ? backend.dhyanaTaskTitle
                                : qsTr("Dhyana · Idle")
                            color: Tokens.text
                            font.pixelSize: 13
                            font.bold: true
                        }
                        Text {
                            text: backend.dhyanaActive
                                ? qsTr("%1 · %2").arg(backend.dhyanaPaused ? qsTr("Paused") : qsTr("Focusing")).arg(backend.dhyanaFormattedTime)
                                : qsTr("Start a quick focus block")
                            color: backend.dhyanaActive ? Tokens.accent : Tokens.textMuted
                            font.pixelSize: 11
                            font.bold: backend.dhyanaActive
                        }
                    }

                    LuButton {
                        visible: !backend.dhyanaActive
                        text: qsTr("25m")
                        primary: true
                        onClicked: backend.startScreenSession("timed", 25, -1)
                    }
                    LuGhostButton {
                        visible: !backend.dhyanaActive
                        text: qsTr("Endless")
                        onClicked: backend.startScreenSession("endless", 0, -1)
                    }

                    LuGhostButton {
                        visible: backend.dhyanaActive
                        text: backend.dhyanaPaused ? qsTr("Resume") : qsTr("Pause")
                        onClicked: backend.togglePauseSession()
                    }
                    LuButton {
                        visible: backend.dhyanaActive
                        text: qsTr("Stop")
                        onClicked: backend.stopSession(-1)
                    }
                }
            }

            // 4. Audio Sanctum (Cliamp + Blanket)
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: audioRow.implicitHeight + 14
                color: Tokens.surface
                radius: Tokens.r
                border.color: Tokens.border
                border.width: 1

                RowLayout {
                    id: audioRow
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    LuIcon {
                        name: "music"
                        size: 14
                        color: backend.cliampRunning ? Tokens.accent : Tokens.textMuted
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            text: backend.cliampRunning && backend.cliampTitle.length > 0
                                ? backend.cliampTitle
                                : (backend.cliampRunning ? qsTr("Cliamp Ready") : qsTr("Cliamp Offline"))
                            color: Tokens.text
                            font.pixelSize: 12
                        }
                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            visible: backend.cliampRunning && backend.cliampArtist.length > 0
                            text: backend.cliampArtist
                            color: Tokens.textMuted
                            font.pixelSize: 10
                        }
                    }

                    LuGhostButton {
                        visible: backend.cliampRunning
                        text: "⏮"
                        onClicked: backend.cliampPrev()
                    }
                    LuGhostButton {
                        visible: backend.cliampRunning
                        text: backend.cliampState === "playing" ? "⏸" : "▶"
                        onClicked: backend.cliampTogglePlay()
                    }
                    LuGhostButton {
                        visible: backend.cliampRunning
                        text: "⏭"
                        onClicked: backend.cliampNext()
                    }
                    LuButton {
                        visible: !backend.cliampRunning && backend.cliampInstalled
                        text: qsTr("Start")
                        onClicked: backend.startCliampDaemon()
                    }
                    LuGhostButton {
                        visible: backend.blanketInstalled
                        text: backend.blanketPlaying
                            ? qsTr("🌧 %1").arg(backend.blanketActiveSoundCount)
                            : qsTr("🌧 Off")
                        onClicked: backend.blanketTogglePlay()
                    }
                }
            }

            // 5. Today's Quests & Progress
            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: qsTr("Active Quests (%1) · Done Today: %2")
                        .arg(backend.taskCount)
                        .arg(backend.dailyDoneCount)
                    color: Tokens.textSecondary
                    font.pixelSize: 12
                    font.bold: true
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: backend.tasks
                ScrollBar.vertical: LuScrollBar {}

                delegate: Rectangle {
                    width: ListView.view.width
                    implicitHeight: taskRow.implicitHeight + 12
                    color: (backend.dhyanaActive && backend.dhyanaTaskId === modelData.id)
                        ? Tokens.raised : Tokens.surface
                    radius: Tokens.r
                    border.color: (backend.dhyanaActive && backend.dhyanaTaskId === modelData.id)
                        ? Tokens.accent : Tokens.border
                    border.width: 1

                    RowLayout {
                        id: taskRow
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 8

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: modelData.title
                                color: Tokens.text
                                font.pixelSize: 12
                                font.bold: true
                            }
                            Text {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: qsTr("%1 · ~%2m · +%3 XP%4")
                                    .arg(modelData.categoryName)
                                    .arg(modelData.estimatedMinutes)
                                    .arg(modelData.xpReward)
                                    .arg(modelData.deadlineLabel && modelData.deadlineLabel.length > 0 ? " · " + modelData.deadlineLabel : "")
                                color: Tokens.textMuted
                                font.pixelSize: 10
                            }
                        }

                        LuGhostButton {
                            text: "▶"
                            onClicked: backend.startQuestSession(modelData.id)
                        }
                        LuButton {
                            text: "✓"
                            primary: true
                            onClicked: backend.completeTask(modelData.id)
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: backend.taskCount === 0
                    text: qsTr("No active quests. Use Quick Capture or Open LevelUp.")
                    color: Tokens.textMuted
                    font.pixelSize: 12
                }
            }

            // 6. Footer Status
            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: backend.statusMessage.length > 0 ? backend.statusMessage : qsTr("Esc to close")
                    color: Tokens.textMuted
                    font.pixelSize: 10
                }
            }
        }
    }
}
