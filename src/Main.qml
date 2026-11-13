import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1020
    height: 680
    minimumWidth: 760
    minimumHeight: 500
    visible: true
    title: qsTr("LevelUp")
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    readonly property bool inputFocused: taskInput.activeFocus

    function fmtInt(val) {
        void translator.language;
        return Number(val).toLocaleString(Qt.locale(), 'f', 0);
    }

    function submitTask() {
        const text = taskInput.text.trim();
        if (text.length > 0) {
            if (backend.addTask(text)) {
                taskInput.text = "";
                taskInput.focus = false;
            }
        }
    }

    Shortcut {
        sequence: "?"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused
        onActivated: win.helpVisible = !win.helpVisible
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible) {
                win.helpVisible = false;
            } else if (win.inputFocused) {
                taskInput.focus = false;
            }
        }
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: Qt.quit()
    }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.completeSelectedTask()
    }
    Shortcut {
        sequence: "C"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.completeSelectedTask()
    }
    Shortcut {
        sequence: "A"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: taskInput.forceActiveFocus()
    }
    Shortcut {
        sequence: "/"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: taskInput.forceActiveFocus()
    }
    Shortcut {
        sequence: "D"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.deleteSelectedTask()
    }
    Shortcut {
        sequence: "Delete"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.deleteSelectedTask()
    }
    Shortcut {
        sequences: [StandardKey.Undo]
        context: Qt.ApplicationShortcut
        onActivated: backend.undoLastEvent()
    }
    Shortcut {
        sequence: "U"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.undoLastEvent()
    }
    Shortcut {
        sequence: "R"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.refresh()
    }
    Shortcut {
        sequence: "Down"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.selectNext()
    }
    Shortcut {
        sequence: "J"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.selectNext()
    }
    Shortcut {
        sequence: "Up"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.selectPrevious()
    }
    Shortcut {
        sequence: "K"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible
        onActivated: backend.selectPrevious()
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 18

                // Left Sidebar: Player Status, Attributes, and Skills
                Rectangle {
                    Layout.preferredWidth: 300
                    Layout.fillHeight: true
                    color: "#16161a"
                    radius: theme.radius
                    border.color: "#272730"
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 14

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("HUNTER STATUS")
                                    color: "#8e8e98"
                                    font.pixelSize: 11
                                    font.bold: true
                                    font.letterSpacing: 1.2
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("Level %1").arg(win.fmtInt(backend.level))
                                    color: "#f4f4f6"
                                    font.pixelSize: 26
                                    font.bold: true
                                }
                            }

                            Rectangle {
                                Layout.preferredWidth: 68
                                Layout.preferredHeight: 42
                                color: theme.accent
                                radius: Math.min(4, theme.radius)

                                Text {
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: qsTr("Rank %1").arg(backend.rank)
                                    color: theme.accentForeground
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                            }
                        }

                        // XP Progress Card
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 62
                            color: "#1e1e24"
                            radius: Math.min(4, theme.radius)
                            border.color: "#2c2c36"
                            border.width: 1

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        textFormat: Text.PlainText
                                        text: qsTr("EXP %1 / %2").arg(win.fmtInt(backend.totalXp)).arg(win.fmtInt(backend.requiredXp))
                                        color: "#d4d4dc"
                                        font.pixelSize: 12
                                        font.bold: true
                                    }
                                    Item { Layout.fillWidth: true }
                                    Text {
                                        textFormat: Text.PlainText
                                        text: qsTr("%1%").arg(win.fmtInt(backend.xpPercentage))
                                        color: theme.accent
                                        font.pixelSize: 12
                                        font.bold: true
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 8
                                    color: "#101014"
                                    radius: Math.min(4, theme.radius)

                                    Rectangle {
                                        width: parent.width * Math.min(1, Math.max(0, backend.xpPercentage / 100.0))
                                        height: parent.height
                                        color: theme.accent
                                        radius: Math.min(4, theme.radius)
                                    }
                                }
                            }
                        }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("ATTRIBUTES")
                            color: "#8e8e98"
                            font.pixelSize: 11
                            font.bold: true
                            font.letterSpacing: 1.2
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: backend.attributes
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 30
                                    color: "#1c1c22"
                                    radius: Math.min(4, theme.radius)

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Text {
                                            textFormat: Text.PlainText
                                            text: modelData.name
                                            color: "#b4b4c0"
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Item { Layout.fillWidth: true }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: win.fmtInt(modelData.value)
                                            color: modelData.value > 0 ? theme.accent : "#70707c"
                                            font.pixelSize: 13
                                            font.bold: true
                                        }
                                    }
                                }
                            }
                        }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("SKILLS")
                            color: "#8e8e98"
                            font.pixelSize: 11
                            font.bold: true
                            font.letterSpacing: 1.2
                        }

                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 4
                            model: backend.skills

                            delegate: Item {
                                width: ListView.view.width
                                height: 28

                                Rectangle {
                                    anchors.fill: parent
                                    color: "#1c1c22"
                                    radius: Math.min(4, theme.radius)

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 6

                                        Text {
                                            textFormat: Text.PlainText
                                            text: "#" + modelData.name
                                            color: "#d4d4dc"
                                            font.pixelSize: 12
                                        }

                                        Item { Layout.fillWidth: true }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("Lv.%1 (%2 XP)").arg(win.fmtInt(modelData.level)).arg(win.fmtInt(modelData.xp))
                                            color: "#8e8e98"
                                            font.pixelSize: 11
                                        }
                                    }
                                }
                            }

                            Text {
                                anchors.centerIn: parent
                                visible: backend.skills.length === 0
                                textFormat: Text.PlainText
                                text: qsTr("Tag quests with #skill to level skills")
                                color: "#585864"
                                font.pixelSize: 12
                            }
                        }
                    }
                }

                // Right Main Panel: Active Quests & Quick Add
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 14

                    // Header Row
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("Active Quests")
                            color: "#f4f4f6"
                            font.pixelSize: 22
                            font.bold: true
                        }

                        Rectangle {
                            Layout.preferredHeight: 26
                            Layout.preferredWidth: countLabel.implicitWidth + 16
                            color: "#1e1e26"
                            radius: Math.min(4, theme.radius)
                            border.color: "#2c2c38"
                            border.width: 1

                            Text {
                                id: countLabel
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: qsTr("%n quests", "", backend.taskCount).arg(win.fmtInt(backend.taskCount))
                                color: theme.accent
                                font.pixelSize: 12
                                font.bold: true
                            }
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            text: qsTr("Complete")
                            enabled: backend.selectedIndex >= 0
                            onClicked: backend.completeSelectedTask()
                        }

                        Button {
                            text: qsTr("Undo")
                            onClicked: backend.undoLastEvent()
                        }

                        Button {
                            text: "?"
                            onClicked: win.helpVisible = !win.helpVisible
                        }
                    }

                    // Quick-Add Bar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 62
                        color: "#16161a"
                        radius: theme.radius
                        border.color: taskInput.activeFocus ? theme.accent : "#272730"
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 10

                            TextField {
                                id: taskInput
                                Layout.fillWidth: true
                                placeholderText: qsTr("New quest: Study ML @academics !hard ~45m #ml")
                                selectByMouse: true
                                Keys.onReturnPressed: win.submitTask()
                                Keys.onEnterPressed: win.submitTask()
                            }

                            Button {
                                text: qsTr("Add Quest")
                                highlighted: true
                                enabled: taskInput.text.trim().length > 0
                                onClicked: win.submitTask()
                            }
                        }
                    }

                    // Syntax Quick Hint Bar
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: qsTr("Categories: @academics @work @health @personal @selfgrowth  •  Difficulty: !easy !med !hard !epic  •  Time: ~30m ~1h")
                            color: "#767682"
                            font.pixelSize: 11
                        }
                    }

                    // Active Quests List
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: "#16161a"
                        radius: theme.radius
                        border.color: "#272730"
                        border.width: 1

                        ListView {
                            id: questList
                            anchors.fill: parent
                            anchors.margins: 10
                            clip: true
                            spacing: 8
                            model: backend.tasks
                            currentIndex: backend.selectedIndex

                            delegate: Item {
                                width: questList.width
                                height: 64

                                readonly property bool isSelected: index === backend.selectedIndex

                                Rectangle {
                                    anchors.fill: parent
                                    color: parent.isSelected ? "#22222c" : "#1a1a20"
                                    radius: Math.min(4, theme.radius)
                                    border.color: parent.isSelected ? theme.accent : "#282832"
                                    border.width: 1

                                    MouseArea {
                                        anchors.fill: parent
                                        preventStealing: true
                                        onClicked: backend.selectedIndex = index
                                        onDoubleClicked: backend.completeTask(modelData.id)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 14
                                        anchors.rightMargin: 14
                                        spacing: 12

                                        // Check/Complete Circle Button
                                        Rectangle {
                                            Layout.preferredWidth: 26
                                            Layout.preferredHeight: 26
                                            radius: 13
                                            color: completeArea.containsMouse ? theme.accent : "transparent"
                                            border.color: theme.accent
                                            border.width: 2

                                            Text {
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: "✓"
                                                color: completeArea.containsMouse ? theme.accentForeground : theme.accent
                                                font.pixelSize: 13
                                                font.bold: true
                                            }

                                            MouseArea {
                                                id: completeArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                preventStealing: true
                                                onClicked: backend.completeTask(modelData.id)
                                            }
                                        }

                                        // Title and Metadata
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8

                                                Text {
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    textFormat: Text.PlainText
                                                    text: modelData.title
                                                    color: "#f4f4f6"
                                                    font.pixelSize: 15
                                                    font.bold: true
                                                }
                                            }

                                            RowLayout {
                                                spacing: 8

                                                Text {
                                                    textFormat: Text.PlainText
                                                    text: modelData.categoryName
                                                    color: theme.accent
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                }

                                                Text {
                                                    textFormat: Text.PlainText
                                                    text: "•"
                                                    color: "#585864"
                                                    font.pixelSize: 12
                                                }

                                                Text {
                                                    textFormat: Text.PlainText
                                                    text: modelData.difficulty
                                                    color: "#b4b4c0"
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                }

                                                Text {
                                                    textFormat: Text.PlainText
                                                    text: "•"
                                                    color: "#585864"
                                                    font.pixelSize: 12
                                                }

                                                Text {
                                                    textFormat: Text.PlainText
                                                    text: qsTr("%1m").arg(win.fmtInt(modelData.estimatedMinutes))
                                                    color: "#9a9aa6"
                                                    font.pixelSize: 12
                                                }

                                                Text {
                                                    visible: modelData.skills.length > 0
                                                    textFormat: Text.PlainText
                                                    text: modelData.skills
                                                    color: "#8e8e98"
                                                    font.pixelSize: 12
                                                }
                                            }
                                        }

                                        // XP Reward Badge
                                        Rectangle {
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: xpBadgeText.implicitWidth + 16
                                            color: "#262632"
                                            radius: Math.min(4, theme.radius)

                                            Text {
                                                id: xpBadgeText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: qsTr("+%1 XP").arg(win.fmtInt(modelData.xpReward))
                                                color: theme.accent
                                                font.pixelSize: 12
                                                font.bold: true
                                            }
                                        }

                                        // Delete Button
                                        Button {
                                            flat: true
                                            text: qsTr("Delete")
                                            onClicked: backend.deleteTask(modelData.id)
                                        }
                                    }
                                }
                            }
                        }

                        // Empty State
                        ColumnLayout {
                            anchors.centerIn: parent
                            visible: backend.taskCount === 0
                            spacing: 8

                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                textFormat: Text.PlainText
                                text: qsTr("No active quests")
                                color: "#d4d4dc"
                                font.pixelSize: 18
                                font.bold: true
                            }

                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                textFormat: Text.PlainText
                                text: qsTr("Press A to add a new quest and start earning XP")
                                color: "#767682"
                                font.pixelSize: 13
                            }
                        }
                    }
                }
            }

            // Footer Bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                color: "#16161a"
                radius: Math.min(4, theme.radius)
                border.color: "#272730"
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 12

                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: backend.errorMessage.length > 0
                              ? backend.errorMessage
                              : (backend.statusMessage.length > 0 ? backend.statusMessage : qsTr("Ready"))
                        color: backend.errorMessage.length > 0 ? "#ff6b6b" : "#a8a8b4"
                        font.pixelSize: 12
                    }

                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("A Add  •  Space Complete  •  D Delete  •  Ctrl+Z Undo  •  ? Help  •  Q Quit")
                        color: "#767682"
                        font.pixelSize: 12
                    }
                }
            }
        }

        // Keyboard Shortcuts & Syntax Help Overlay
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#cc09090c"

            MouseArea {
                anchors.fill: parent
                onClicked: win.helpVisible = false
            }

            Rectangle {
                width: Math.min(620, parent.width - 48)
                height: Math.min(470, parent.height - 48)
                anchors.centerIn: parent
                color: "#18181e"
                radius: theme.radius
                border.color: theme.accent
                border.width: 1

                MouseArea {
                    anchors.fill: parent
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("Keyboard Shortcuts & Quest Syntax")
                            color: "#f4f4f6"
                            font.pixelSize: 18
                            font.bold: true
                        }
                        Item { Layout.fillWidth: true }
                        Button {
                            text: qsTr("Close")
                            onClicked: win.helpVisible = false
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 20
                        rowSpacing: 8

                        Text { textFormat: Text.PlainText; text: "A / /"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { textFormat: Text.PlainText; text: qsTr("Focus new quest input"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Space / C"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { textFormat: Text.PlainText; text: qsTr("Complete selected quest"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Up / Down / J / K"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { textFormat: Text.PlainText; text: qsTr("Select previous or next quest"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "D / Delete"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { textFormat: Text.PlainText; text: qsTr("Delete selected quest"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Ctrl+Z / U"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { textFormat: Text.PlainText; text: qsTr("Undo last completed quest"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "R"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { textFormat: Text.PlainText; text: qsTr("Refresh status and quests"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "?"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { textFormat: Text.PlainText; text: qsTr("Toggle this help overlay"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Q"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { textFormat: Text.PlainText; text: qsTr("Quit LevelUp"); color: "#d4d4dc"; font.pixelSize: 13 }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: "#2c2c38"
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: qsTr("Format: Title @category !difficulty ~time #skill\n• @academics (INT/FOCUS), @work (MASTERY/CREATIVITY), @health (VITALITY/STRENGTH), @personal (DISCIPLINE/CREATIVITY), @selfgrowth (WISDOM/FOCUS)\n• !easy (15 XP), !med (35 XP), !hard (75 XP), !epic (150 XP)\n• ~15m, ~30m, ~45m, ~1h, ~90m")
                        color: "#b4b4c0"
                        font.pixelSize: 12
                    }
                }
            }
        }
    }
}
