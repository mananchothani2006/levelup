import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"
import "components/QuestSyntax.js" as QuestSyntax

ApplicationWindow {
    id: win
    width: 1020
    height: 680
    minimumWidth: 760
    minimumHeight: 500
    visible: true
    title: qsTr("LevelUp")
    color: Tokens.canvas

    property bool helpVisible: false
    property bool dhyanaVisible: false
    property bool nadaVisible: false
    property string dhyanaTab: "ledger"
    property bool questsVisible: false
    property bool reviewVisible: false
    property bool checkinVisible: false
    property int checkinSleep: 3
    property int checkinEnergy: 3
    property bool statusDrawerVisible: false
    property bool walkthroughVisible: false
    property bool drishtiVisible: false
    property int walkthroughStep: 0
    property int focusPromptTaskId: -1
    property bool _switchingOverlay: false
    property string questFilterText: ""
    property string questFilterCategory: ""
    property int questFilterTimeMode: 0 // 0=any, 1=<=24m, 2=<=48m, 3=>48m
    property bool questFilterArcOnly: false
    readonly property var filteredTasks: {
        const list = backend.tasks || [];
        const q = questFilterText.trim().toLowerCase();
        const cat = questFilterCategory.toLowerCase();
        const tMode = questFilterTimeMode;
        const arcOnly = questFilterArcOnly;
        const activeViewQ = backend.activeViewQuery || "";
        let out = [];
        for (let i = 0; i < list.length; ++i) {
            const item = list[i];
            if (activeViewQ.length > 0 && !backend.taskMatchesViewQuery(item, activeViewQ))
                continue;
            if (cat.length > 0 && (item.categoryName || "").toLowerCase() !== cat)
                continue;
            const mins = item.estimatedMinutes || 0;
            if (tMode === 1 && mins > 24) continue;
            if (tMode === 2 && mins > 48) continue;
            if (tMode === 3 && mins <= 48) continue;
            if (arcOnly && (item.questTitle || "").length === 0)
                continue;
            if (q.length > 0) {
                const hay = ((item.title || "") + " " + (item.skills || "") + " " + (item.questTitle || "") + " " + (item.categoryName || "")).toLowerCase();
                if (hay.indexOf(q) < 0)
                    continue;
            }
            let copy = Object.assign({}, item);
            copy.backendIndex = i;
            out.push(copy);
        }
        return out;
    }
    readonly property bool anyOverlayOpen: helpVisible || dhyanaVisible || nadaVisible || questsVisible || reviewVisible || checkinVisible || statusDrawerVisible || walkthroughVisible || drishtiVisible || focusPromptTaskId > 0
    readonly property bool inputFocused: taskInput.activeFocus || questFilterInput.activeFocus || logMinutesInput.activeFocus || customMinutesInput.activeFocus || newArcInput.activeFocus || reflectionInput.activeFocus || checkinIntentionInput.activeFocus || perkSkillInput.activeFocus || perkRewardInput.activeFocus || cliampUriInput.activeFocus || cliampPlaylistFilterInput.activeFocus || cliampTrackFilterInput.activeFocus || drishtiFilterInput.activeFocus || drishtiNameInput.activeFocus || drishtiQueryInput.activeFocus || shakhaNameInput.activeFocus || routineTitleInput.activeFocus

    Component.onCompleted: {
        if (!backend.walkthroughCompleted) {
            startWalkthrough();
        } else if (!backend.todayCheckedIn && Qt.application.name === "levelup") {
            openOverlay("checkin");
        }
    }

    function startWalkthrough() {
        walkthroughStep = 0;
        openOverlay("walkthrough");
    }

    function finishWalkthrough() {
        backend.walkthroughCompleted = true;
        closeAllOverlays();
    }

    function advanceWalkthrough() {
        if (walkthroughStep < 7)
            walkthroughStep++;
        else
            finishWalkthrough();
    }

    function closeAllOverlays() {
        _switchingOverlay = true;
        helpVisible = false;
        dhyanaVisible = false;
        nadaVisible = false;
        questsVisible = false;
        reviewVisible = false;
        checkinVisible = false;
        statusDrawerVisible = false;
        walkthroughVisible = false;
        drishtiVisible = false;
        focusPromptTaskId = -1;
        _switchingOverlay = false;
    }

    function openOverlay(name) {
        _switchingOverlay = true;
        helpVisible = (name === "help");
        dhyanaVisible = (name === "dhyana");
        nadaVisible = (name === "nada");
        questsVisible = (name === "quests");
        reviewVisible = (name === "review");
        checkinVisible = (name === "checkin");
        if (checkinVisible) {
            checkinSleep = backend.todayCheckedIn ? backend.todaySleepScore : 3;
            checkinEnergy = backend.todayCheckedIn ? backend.todayEnergyScore : 3;
            checkinIntentionInput.text = backend.todayCheckedIn ? backend.todayIntention : "";
        }
        statusDrawerVisible = (name === "status");
        walkthroughVisible = (name === "walkthrough");
        drishtiVisible = (name === "drishti");
        if (name !== "focusPrompt")
            focusPromptTaskId = -1;
        _switchingOverlay = false;
    }

    function toggleOverlay(name) {
        const isCurrent = (name === "help" && helpVisible)
                       || (name === "dhyana" && dhyanaVisible)
                       || (name === "nada" && nadaVisible)
                       || (name === "quests" && questsVisible)
                       || (name === "review" && reviewVisible)
                       || (name === "checkin" && checkinVisible)
                       || (name === "status" && statusDrawerVisible)
                       || (name === "walkthrough" && walkthroughVisible)
                       || (name === "drishti" && drishtiVisible);
        if (isCurrent)
            closeAllOverlays();
        else
            openOverlay(name);
    }

    onHelpVisibleChanged: if (helpVisible && !_switchingOverlay) openOverlay("help")
    onDhyanaVisibleChanged: if (dhyanaVisible && !_switchingOverlay) openOverlay("dhyana")
    onNadaVisibleChanged: if (nadaVisible && !_switchingOverlay) openOverlay("nada")
    onQuestsVisibleChanged: if (questsVisible && !_switchingOverlay) openOverlay("quests")
    onReviewVisibleChanged: if (reviewVisible && !_switchingOverlay) openOverlay("review")
    onCheckinVisibleChanged: if (checkinVisible && !_switchingOverlay) openOverlay("checkin")
    onStatusDrawerVisibleChanged: if (statusDrawerVisible && !_switchingOverlay) openOverlay("status")
    onWalkthroughVisibleChanged: if (walkthroughVisible && !_switchingOverlay) openOverlay("walkthrough")
    onDrishtiVisibleChanged: if (drishtiVisible && !_switchingOverlay) openOverlay("drishti")
    onFocusPromptTaskIdChanged: if (focusPromptTaskId > 0 && !_switchingOverlay) openOverlay("focusPrompt")

    readonly property var categoryOptions: Lore.isFull
        ? ["@hetu", "@shilpa", "@chikitsa", "@vyavahara", "@adhyatma"]
        : ["@academics", "@work", "@health", "@personal", "@selfgrowth"]
    readonly property var allCategoryOptions: Lore.isFull
        ? ["@hetu", "@shilpa", "@chikitsa", "@vyavahara", "@adhyatma", "@academics", "@work", "@health", "@personal", "@selfgrowth"]
        : ["@academics", "@work", "@health", "@personal", "@selfgrowth", "@hetu", "@shilpa", "@chikitsa", "@vyavahara", "@adhyatma"]
    readonly property var difficultyOptions: ["!easy", "!med", "!hard", "!epic"]
    readonly property var timeOptions: ["~15m", "~30m", "~45m", "~1h", "~90m"]
    readonly property var deadlineOptions: ["^today", "^tomorrow", "^fri", "^3d", "^1w"]

    function fmtInt(val) {
        void translator.language;
        return Number(val).toLocaleString(Qt.locale(), 'f', 0);
    }

    function requestCompleteTask(taskId) {
        if (taskId <= 0)
            return;
        if (backend.dhyanaActive && backend.dhyanaTaskId === taskId) {
            backend.stopSession(taskId);
        }
        if (backend.needsFocusPrompt(taskId)) {
            win.focusPromptTaskId = taskId;
            customMinutesInput.text = "";
        } else {
            backend.completeTask(taskId);
        }
    }

    function requestCompleteSelected() {
        if (backend.selectedIndex >= 0 && backend.selectedIndex < backend.tasks.length) {
            requestCompleteTask(backend.tasks[backend.selectedIndex].id);
        }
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

    function computeGhostText(raw) {
        return QuestSyntax.computeGhostText(raw, backend, Lore.isFull, qsTr("Quest title..."));
    }

    function applyTabCompletion() {
        const next = QuestSyntax.applyTabCompletion(taskInput.text, backend, Lore.isFull);
        if (next !== taskInput.text) {
            taskInput.text = next;
            taskInput.cursorPosition = taskInput.text.length;
        }
    }

    Shortcut {
        sequence: "?"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.walkthroughVisible && win.focusPromptTaskId < 0
        onActivated: win.toggleOverlay("help")
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.walkthroughVisible) {
                win.finishWalkthrough();
            } else if (cliampPlaylistFilterInput.activeFocus) {
                if (cliampPlaylistFilterInput.text.length > 0)
                    cliampPlaylistFilterInput.text = "";
                else
                    cliampPlaylistFilterInput.focus = false;
            } else if (cliampTrackFilterInput.activeFocus) {
                if (cliampTrackFilterInput.text.length > 0)
                    cliampTrackFilterInput.text = "";
                else
                    cliampTrackFilterInput.focus = false;
            } else if (questFilterInput.activeFocus) {
                if (questFilterInput.text.length > 0)
                    questFilterInput.text = "";
                else
                    questFilterInput.focus = false;
            } else if (win.inputFocused) {
                taskInput.focus = false;
                logMinutesInput.focus = false;
                customMinutesInput.focus = false;
                newArcInput.focus = false;
                reflectionInput.focus = false;
                checkinIntentionInput.focus = false;
                perkSkillInput.focus = false;
                perkRewardInput.focus = false;
                cliampUriInput.focus = false;
            } else if (win.anyOverlayOpen) {
                win.closeAllOverlays();
            }
        }
    }
    Shortcut {
        sequence: "W"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.walkthroughVisible && win.focusPromptTaskId < 0
        onActivated: win.toggleOverlay("review")
    }
    Shortcut {
        sequence: "G"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.walkthroughVisible && win.focusPromptTaskId < 0
        onActivated: win.toggleOverlay("checkin")
    }
    Shortcut {
        sequence: "1"
        context: Qt.ApplicationShortcut
        enabled: win.focusPromptTaskId > 0 && !win.inputFocused
        onActivated: {
            const tid = win.focusPromptTaskId;
            win.focusPromptTaskId = -1;
            backend.completeTaskWithFocus(tid, "tracked", 0);
        }
    }
    Shortcut {
        sequence: "2"
        context: Qt.ApplicationShortcut
        enabled: win.focusPromptTaskId > 0 && !win.inputFocused
        onActivated: {
            const tid = win.focusPromptTaskId;
            win.focusPromptTaskId = -1;
            backend.completeTaskWithFocus(tid, "waste_pct", 25);
        }
    }
    Shortcut {
        sequence: "3"
        context: Qt.ApplicationShortcut
        enabled: win.focusPromptTaskId > 0 && !win.inputFocused
        onActivated: {
            const tid = win.focusPromptTaskId;
            win.focusPromptTaskId = -1;
            backend.completeTaskWithFocus(tid, "waste_pct", 50);
        }
    }
    Shortcut {
        sequence: "Return"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.startSelectedQuestSession()
    }
    Shortcut {
        sequence: "P"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.walkthroughVisible && win.focusPromptTaskId < 0
        onActivated: backend.togglePauseSession()
    }
    Shortcut {
        sequence: "F"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.walkthroughVisible && win.focusPromptTaskId < 0
        onActivated: win.toggleOverlay("dhyana")
    }
    Shortcut {
        sequence: "S"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.walkthroughVisible && win.focusPromptTaskId < 0
        onActivated: win.toggleOverlay("nada")
    }
    Shortcut {
        sequence: "M"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.walkthroughVisible && win.focusPromptTaskId < 0
        onActivated: win.toggleOverlay("quests")
    }
    Shortcut {
        sequence: "I"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.walkthroughVisible && win.focusPromptTaskId < 0
        onActivated: win.toggleOverlay("status")
    }
    Shortcut {
        sequence: "Y"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen && backend.directorOffers.length > 0
        onActivated: backend.acceptDirectorOffer(0)
    }
    Shortcut {
        sequence: "N"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen && backend.directorOffers.length > 0
        onActivated: backend.dismissDirectorOffer(0)
    }
    Shortcut {
        sequence: "B"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.claimSelectedPartialCredit()
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: Qt.quit()
    }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: win.requestCompleteSelected()
    }
    Shortcut {
        sequence: "C"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: win.requestCompleteSelected()
    }
    Shortcut {
        sequence: "A"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: taskInput.forceActiveFocus()
    }
    Shortcut {
        sequence: "/"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && (!win.anyOverlayOpen || (win.nadaVisible && backend.activeAudioApp === "cliamp"))
        onActivated: {
            if (win.nadaVisible && backend.activeAudioApp === "cliamp")
                cliampTrackFilterInput.forceActiveFocus();
            else
                taskInput.forceActiveFocus();
        }
    }
    Shortcut {
        sequence: "D"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.deleteSelectedTask()
    }
    Shortcut {
        sequence: "Delete"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.deleteSelectedTask()
    }
    Shortcut {
        sequences: [StandardKey.Undo]
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused
        onActivated: backend.undoLastEvent()
    }
    Shortcut {
        sequence: "U"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.undoLastEvent()
    }
    Shortcut {
        sequence: "Shift+R"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.toggleRestDay()
    }
    Shortcut {
        sequence: "R"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.refresh()
    }
    Shortcut {
        sequence: "Down"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.selectNext()
    }
    Shortcut {
        sequence: "J"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.selectNext()
    }
    Shortcut {
        sequence: "Up"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.selectPrevious()
    }
    Shortcut {
        sequence: "K"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: backend.selectPrevious()
    }

    // Nada Cliamp Audio Sanctum Seek & Transport Shortcuts
    Shortcut {
        sequence: "Left"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !cliampTrackListView.activeFocus && !cliampPlaylistListView.activeFocus && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(-5)
    }
    Shortcut {
        sequence: "Right"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !cliampTrackListView.activeFocus && !cliampPlaylistListView.activeFocus && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(5)
    }
    Shortcut {
        sequence: "Shift+Left"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(-15)
    }
    Shortcut {
        sequence: "Shift+Right"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(15)
    }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.nadaVisible
        onActivated: {
            if (backend.activeAudioApp === "blanket")
                backend.blanketTogglePlay();
            else
                backend.cliampTogglePlay();
        }
    }
    Shortcut {
        sequence: "]"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampNext()
    }
    Shortcut {
        sequence: "["
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampPrev()
    }
    Shortcut {
        sequence: "Z"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampToggleShuffle()
    }
    Shortcut {
        sequence: "R"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampCycleRepeat()
    }
    Shortcut {
        sequence: "V"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.anyOverlayOpen
        onActivated: win.toggleOverlay("drishti")
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            enabled: !win.anyOverlayOpen
            anchors.fill: parent
            anchors.margins: win.width < 900 ? 12 : 18
            spacing: win.width < 900 ? 10 : 14

            // Compact Top HUD (< 900px) replacing the sidebar
            Rectangle {
                visible: win.width < 900
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                color: Tokens.surface
                radius: Tokens.r
                border.color: Tokens.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 8
                    spacing: 10

                    LuChip {
                        text: qsTr("%1 · %2").arg(backend.rank).arg(Lore.rankTitle(backend.rank))
                        mono: true
                    }

                    LuChip {
                        visible: backend.sandboxMode
                        text: qsTr("open gates")
                        mono: true
                    }

                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("Lv %1").arg(win.fmtInt(backend.level))
                        color: Tokens.text
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }

                    LuProgressBar {
                        Layout.fillWidth: true
                        Layout.maximumWidth: 160
                        value: backend.xpPercentage / 100.0
                    }

                    Text {
                        textFormat: Text.PlainText
                        text: win.fmtInt(backend.totalXp) + "/" + win.fmtInt(backend.requiredXp)
                        color: Tokens.textMuted
                        font.family: Tokens.monoFont
                        font.pixelSize: 11
                    }

                    Item { Layout.fillWidth: true }

                    LuGhostButton {
                        id: hudStatusBtn
                        text: qsTr("I Status")
                        onClicked: win.toggleOverlay("status")
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: win.width < 1000 ? 12 : 16

                // Left Sidebar: Player Status, Attributes, and Skills (>= 900px)
                Rectangle {
                    id: sidebarPanel
                    visible: win.width >= 900
                    Layout.preferredWidth: win.width < 1000 ? 200 : 240
                    Layout.minimumWidth: win.width < 1000 ? 200 : 240
                    Layout.fillHeight: true
                    color: Tokens.surface
                    radius: Tokens.r
                    border.color: Tokens.border
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: win.width < 1000 ? 12 : 16
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    textFormat: Text.PlainText
                                    text: Lore.rankTitle(backend.rank).toUpperCase()
                                    color: Tokens.textMuted
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    font.letterSpacing: 0.9
                                }

                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("Level %1").arg(win.fmtInt(backend.level))
                                    color: Tokens.text
                                    font.pixelSize: 24
                                    font.weight: Font.DemiBold
                                }
                            }

                            LuChip {
                                text: qsTr("Rank %1").arg(backend.rank)
                                mono: true
                            }

                            LuChip {
                                visible: backend.sandboxMode
                                text: qsTr("open gates")
                                mono: true
                            }
                        }

                        // XP Progress Card
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("%1 %2 / %3").arg(Lore.t("xp")).arg(win.fmtInt(backend.totalXp)).arg(win.fmtInt(backend.requiredXp))
                                    color: Tokens.textSecondary
                                    font.family: Tokens.monoFont
                                    font.pixelSize: 11
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("%1%").arg(win.fmtInt(backend.xpPercentage))
                                    color: Tokens.textMuted
                                    font.family: Tokens.monoFont
                                    font.pixelSize: 11
                                }
                            }

                            LuProgressBar {
                                Layout.fillWidth: true
                                value: backend.xpPercentage / 100.0
                            }
                        }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("ATTRIBUTES")
                            color: Tokens.textMuted
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            font.letterSpacing: 0.9
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Repeater {
                                model: backend.attributes
                                delegate: RowLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 22
                                    spacing: 6

                                    Text {
                                        textFormat: Text.PlainText
                                        text: Lore.attrName(modelData.name)
                                        color: Tokens.textSecondary
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }

                                    Text {
                                        visible: win.width >= 1000 && modelData.value > 0
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignRight
                                        elide: Text.ElideRight
                                        textFormat: Text.PlainText
                                        text: modelData.effect || ""
                                        color: Tokens.textMuted
                                        font.pixelSize: 11
                                    }

                                    Item {
                                        visible: !(win.width >= 1000 && modelData.value > 0)
                                        Layout.fillWidth: true
                                    }

                                    Text {
                                        Layout.minimumWidth: 20
                                        horizontalAlignment: Text.AlignRight
                                        textFormat: Text.PlainText
                                        text: win.fmtInt(modelData.value)
                                        color: modelData.value > 0 ? Tokens.accent : Tokens.textMuted
                                        font.family: Tokens.monoFont
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                    }
                                }
                            }
                        }

                        Text {
                            textFormat: Text.PlainText
                            text: Lore.t("skills").toUpperCase()
                            color: Tokens.textMuted
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            font.letterSpacing: 0.9
                        }

                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 4
                            model: backend.skills
                            ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                            delegate: Item {
                                width: ListView.view.width
                                height: (modelData.perkSummary && modelData.perkSummary.length > 0) ? 42 : 26

                                Rectangle {
                                    id: skillRowCard
                                    anchors.fill: parent
                                    color: Tokens.raised
                                    radius: Tokens.r

                                    MouseArea {
                                        id: skillRowHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.NoButton
                                    }

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 6
                                        anchors.topMargin: 4
                                        anchors.bottomMargin: 4
                                        spacing: 2

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 4

                                            Text {
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: "#" + modelData.name + (modelData.isRusty ? (" [" + Lore.t("rusty").toUpperCase() + "]") : "")
                                                color: modelData.isRusty ? Tokens.rajas : Tokens.textSecondary
                                                font.pixelSize: 12
                                                font.weight: modelData.isRusty === true ? Font.DemiBold : Font.Normal
                                            }

                                            Text {
                                                textFormat: Text.PlainText
                                                text: qsTr("Lv.%1").arg(win.fmtInt(modelData.level))
                                                color: Tokens.textMuted
                                                font.family: Tokens.monoFont
                                                font.pixelSize: 11
                                            }

                                            LuGhostButton {
                                                visible: skillRowHover.containsMouse || delSkillBtn.hovered
                                                id: delSkillBtn
                                                implicitHeight: 20
                                                implicitWidth: 20
                                                leftPadding: 0
                                                rightPadding: 0
                                                text: "×"
                                                onClicked: backend.deleteSkill(modelData.id)
                                            }
                                        }

                                        Text {
                                            visible: modelData.perkSummary !== undefined && modelData.perkSummary.length > 0
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: modelData.perkSummary || ""
                                            color: Tokens.accent
                                            font.pixelSize: 11
                                        }
                                    }
                                }
                            }

                            Text {
                                width: parent.width - 16
                                anchors.centerIn: parent
                                visible: backend.skills.length === 0
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: qsTr("Tag quests with #skill to level skills")
                                color: Tokens.textMuted
                                font.pixelSize: 12
                            }
                        }
                    }
                }

                // Right Main Panel: Active Quests & Quick Add
                ColumnLayout {
                    objectName: "rightMainPanel"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.fillHeight: true
                    spacing: win.width < 900 ? 8 : 12

                    // Quieter Header Row
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 6

                        Text {
                            Layout.minimumWidth: 0
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: Lore.t("active_quests")
                            color: Tokens.text
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }

                        LuChip {
                            text: win.fmtInt(backend.taskCount) + " " + Lore.t("quests").toLowerCase()
                            mono: true
                            textColor: Tokens.textMuted
                        }

                        Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                        LuGhostButton {
                            id: headerDhyanaBtn
                            text: backend.dhyanaActive
                                  ? ("● " + backend.dhyanaFormattedTime)
                                  : (win.width < 900 ? "F" : ("F " + Lore.t("focus")))
                            onClicked: win.toggleOverlay("dhyana")
                        }

                        LuGhostButton {
                            id: headerNadaBtn
                            text: win.width < 900 ? "S" : ("S " + Lore.t("audio"))
                            onClicked: win.toggleOverlay("nada")
                        }

                        LuGhostButton {
                            id: headerArcsBtn
                            text: win.width < 900 ? "M" : ("M " + Lore.t("arcs"))
                            onClicked: win.toggleOverlay("quests")
                        }

                        LuGhostButton {
                            id: headerReviewBtn
                            text: win.width < 900 ? "W" : ("W " + Lore.t("review"))
                            onClicked: win.toggleOverlay("review")
                        }

                        LuGhostButton {
                            text: "?"
                            onClicked: win.toggleOverlay("help")
                        }
                    }

                    // Quick-Add Bar with Inline Ghost Autocomplete
                    Rectangle {
                        id: quickAddBar
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: 50
                        color: Tokens.canvas
                        radius: Tokens.r
                        border.color: taskInput.activeFocus ? Tokens.accent : Tokens.border
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 10

                            Item {
                                id: inputContainer
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.fillHeight: true
                                clip: true

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.IBeamCursor
                                    onClicked: taskInput.forceActiveFocus()
                                }

                                TextInput {
                                    id: taskInput
                                    objectName: "taskInput"
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: Tokens.text
                                    selectionColor: Tokens.highlight
                                    selectedTextColor: Tokens.text
                                    font.pixelSize: 14
                                    selectByMouse: true
                                    clip: true
                                    activeFocusOnTab: false

                                    Keys.onReturnPressed: win.submitTask()
                                    Keys.onEnterPressed: win.submitTask()
                                    Keys.onTabPressed: event => {
                                        win.applyTabCompletion();
                                        event.accepted = true;
                                    }
                                }

                                // Inline Ghost Autocomplete (Category -> Difficulty -> Time -> Deadline -> Skill)
                                Text {
                                    id: ghostLabel
                                    anchors.left: parent.left
                                    anchors.leftMargin: taskInput.text.length === 0 ? 2 : Math.round(taskInput.cursorRectangle.x + 2)
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: text.length > 0 && (taskInput.text.length === 0 || taskInput.cursorPosition === taskInput.text.length) && taskInput.cursorRectangle.x < parent.width - 24
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    font: taskInput.font
                                    color: Tokens.textMuted
                                    text: win.computeGhostText(taskInput.text)
                                }
                            }

                            LuButton {
                                text: qsTr("Add")
                                primary: true
                                enabled: taskInput.text.trim().length > 0
                                onClicked: win.submitTask()
                            }
                        }
                    }

                    // Syntax Quick Hint Bar (or Historical Suggested Time Hint / Daily Capacity Hint)
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 8

                        readonly property string historyHint: backend.suggestionHintForInput(taskInput.text)

                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: parent.historyHint.length > 0
                                  ? (parent.historyHint + "  ·  " + qsTr("Tab to apply"))
                                  : (backend.capacityHint.length > 0
                                     ? backend.capacityHint
                                     : qsTr("Tab Autocomplete  ·  @category  ·  !easy !med !hard !epic  ·  ~30m ~1h  ·  ^today ^fri  ·  #skill  ·  &arc"))
                            color: parent.historyHint.length > 0
                                   ? Tokens.accent
                                   : (backend.capacityHint.length > 0 ? Tokens.rajas : Tokens.textMuted)
                            font.pixelSize: 11
                        }
                    }

                    // System / Director Strip (Monospace System Voice + 2px Accent Rule)
                    Rectangle {
                        id: directorStripCard
                        objectName: "directorStrip"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: 36
                        color: Tokens.surface
                        radius: Tokens.r
                        border.color: Tokens.border
                        border.width: 1

                        Rectangle {
                            width: 2
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.topMargin: 6
                            anchors.bottomMargin: 6
                            anchors.leftMargin: 6
                            radius: 1
                            color: Tokens.accent
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 8
                            spacing: 8

                            Text {
                                textFormat: Text.PlainText
                                text: Lore.t("director").toUpperCase()
                                color: Tokens.accent
                                font.family: Tokens.monoFont
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }

                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.alignment: Qt.AlignVCenter
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: backend.questStripSummary
                                color: Tokens.textSecondary
                                font.family: Tokens.monoFont
                                font.pixelSize: 12

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.toggleOverlay("quests")
                                }
                            }

                            LuButton {
                                visible: backend.directorOffers.length > 0
                                text: qsTr("[Y] Accept")
                                onClicked: backend.acceptDirectorOffer(0)
                            }

                            LuGhostButton {
                                visible: backend.directorOffers.length > 0
                                text: qsTr("[N] Dismiss")
                                onClicked: backend.dismissDirectorOffer(0)
                            }
                        }
                    }

                    // Active Quests List + Filter Bar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.fillHeight: true
                        color: Tokens.surface
                        radius: Tokens.r
                        border.color: Tokens.border
                        border.width: 1

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 6

                            // Filter Bar (quest text / category / time / adhyaya)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                LuField {
                                    id: questFilterInput
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 110
                                    implicitHeight: 28
                                    placeholderText: qsTr("Filter by quest, #skill, &arc...")
                                    text: win.questFilterText
                                    font.pixelSize: 12
                                    onTextEdited: win.questFilterText = text
                                }

                                LuGhostButton {
                                    text: win.questFilterCategory.length > 0
                                          ? ("@" + Lore.categoryToken(win.questFilterCategory))
                                          : qsTr("All Schools")
                                    onClicked: {
                                        const cats = ["", "Academics", "Work", "Health", "Personal", "Self-Growth"];
                                        const idx = cats.indexOf(win.questFilterCategory);
                                        win.questFilterCategory = cats[(idx + 1) % cats.length];
                                    }
                                }

                                LuGhostButton {
                                    text: win.questFilterTimeMode === 1 ? "≤ 24m"
                                          : (win.questFilterTimeMode === 2 ? "≤ 48m"
                                             : (win.questFilterTimeMode === 3 ? "> 48m" : qsTr("Any Time")))
                                    onClicked: win.questFilterTimeMode = (win.questFilterTimeMode + 1) % 4
                                }

                                LuButton {
                                    primary: win.questFilterArcOnly
                                    text: Lore.t("arc")
                                    onClicked: win.questFilterArcOnly = !win.questFilterArcOnly
                                }

                                LuGhostButton {
                                    visible: win.questFilterText.length > 0 || win.questFilterCategory.length > 0 || win.questFilterTimeMode !== 0 || win.questFilterArcOnly
                                    text: "×"
                                    onClicked: {
                                        win.questFilterText = "";
                                        questFilterInput.text = "";
                                        win.questFilterCategory = "";
                                        win.questFilterTimeMode = 0;
                                        win.questFilterArcOnly = false;
                                    }
                                }
                            }

                            // Active Drishti (Saved View) banner
                            RowLayout {
                                Layout.fillWidth: true
                                visible: backend.activeViewQuery.length > 0
                                spacing: 8

                                LuChip {
                                    text: (backend.activeViewName.length > 0 ? backend.activeViewName : Lore.t("views")) + " · " + backend.activeViewQuery
                                    mono: true
                                }
                                Item { Layout.fillWidth: true }
                                LuGhostButton {
                                    text: qsTr("Clear")
                                    onClicked: backend.clearActiveView()
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true

                                ListView {
                                    id: questList
                                    anchors.fill: parent
                                    clip: true
                                    spacing: 4
                                    model: win.filteredTasks
                                    currentIndex: -1
                                    ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                                    delegate: Item {
                                        id: questRowRoot
                                        width: questList.width
                                        readonly property bool isSelected: (modelData.backendIndex !== undefined ? modelData.backendIndex : index) === backend.selectedIndex
                                readonly property bool isDirector: (modelData.source || "user") === "director"
                                readonly property bool showSecondLine: isSelected || win.width >= 1000
                                readonly property string deadlineStr: modelData.deadlineLabel || ""
                                readonly property bool isOverdue: deadlineStr.startsWith("Late")
                                readonly property bool isDueToday: deadlineStr === "Today"
                                height: showSecondLine ? 52 : 40

                                Rectangle {
                                    anchors.fill: parent
                                    color: questRowRoot.isSelected ? Tokens.raised : (rowMouse.containsMouse ? theme.withAlpha(Tokens.raised, 0.55) : "transparent")
                                    radius: Tokens.r
                                    border.color: modelData.isTiming ? Tokens.accent : "transparent"
                                    border.width: modelData.isTiming ? 1 : 0

                                    // Left Difficulty Rail (2/3/4/5px in accent at 30/50/75/100% opacity)
                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.topMargin: 6
                                        anchors.bottomMargin: 6
                                        anchors.leftMargin: 4
                                        radius: 1
                                        width: {
                                            const d = (modelData.difficulty || "easy").toLowerCase();
                                            if (d === "epic") return 5;
                                            if (d === "hard") return 4;
                                            if (d === "med") return 3;
                                            return 2;
                                        }
                                        color: Tokens.accent
                                        opacity: {
                                            const d = (modelData.difficulty || "easy").toLowerCase();
                                            if (d === "epic") return 1.0;
                                            if (d === "hard") return 0.75;
                                            if (d === "med") return 0.50;
                                            return 0.30;
                                        }
                                    }

                                    MouseArea {
                                        id: rowMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        preventStealing: true
                                        onClicked: backend.selectedIndex = (modelData.backendIndex !== undefined ? modelData.backendIndex : index)
                                        onDoubleClicked: win.requestCompleteTask(modelData.id)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 10
                                        spacing: 10

                                        // State Mark: Circle (user) or Outlined Diamond (director)
                                        Item {
                                            Layout.preferredWidth: 20
                                            Layout.preferredHeight: 20

                                            Rectangle {
                                                visible: !questRowRoot.isDirector
                                                anchors.centerIn: parent
                                                width: 16
                                                height: 16
                                                radius: 8
                                                color: completeArea.containsMouse ? Tokens.accent : "transparent"
                                                border.color: (questRowRoot.isSelected || completeArea.containsMouse) ? Tokens.accent : Tokens.textMuted
                                                border.width: 1.5

                                                Text {
                                                    visible: completeArea.containsMouse
                                                    anchors.centerIn: parent
                                                    textFormat: Text.PlainText
                                                    text: "✓"
                                                    color: Tokens.onAccent
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                }
                                            }

                                            Rectangle {
                                                visible: questRowRoot.isDirector
                                                anchors.centerIn: parent
                                                width: 11
                                                height: 11
                                                rotation: 45
                                                color: completeArea.containsMouse ? Tokens.accent : "transparent"
                                                border.color: Tokens.accent
                                                border.width: 1.5
                                            }

                                            MouseArea {
                                                id: completeArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                preventStealing: true
                                                onClicked: win.requestCompleteTask(modelData.id)
                                            }
                                        }

                                        // Title & Optional Second Line
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            spacing: 2

                                            Text {
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: modelData.title
                                                color: Tokens.text
                                                font.pixelSize: 14
                                                font.weight: Font.Medium
                                            }

                                            Text {
                                                visible: questRowRoot.showSecondLine
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: {
                                                    let parts = [];
                                                    if (questRowRoot.isDirector)
                                                        parts.push(Lore.t("director").toLowerCase());
                                                    parts.push("@" + Lore.categoryToken(modelData.categoryName));
                                                    if (modelData.difficulty && questRowRoot.isSelected)
                                                        parts.push("!" + modelData.difficulty.toLowerCase());
                                                    if (modelData.skills && modelData.skills.length > 0)
                                                        parts.push(modelData.skills);
                                                    if (modelData.questTitle && modelData.questTitle.length > 0)
                                                        parts.push("&" + modelData.questTitle);
                                                    if (!questRowRoot.isDueToday && !questRowRoot.isOverdue && questRowRoot.deadlineStr.length > 0)
                                                        parts.push(questRowRoot.deadlineStr);
                                                    if ((modelData.trackedLabel || "").length > 0 && !modelData.isTiming)
                                                        parts.push(modelData.trackedLabel);
                                                    return parts.join(" · ");
                                                }
                                                color: Tokens.textMuted
                                                font.family: questRowRoot.isDirector ? Tokens.monoFont : ""
                                                font.pixelSize: 11
                                            }
                                        }

                                        // Selected-Row Actions Only (Bank XP + Delete)
                                        LuGhostButton {
                                            visible: questRowRoot.isSelected && (modelData.unbankedPartialXp || 0) > 0
                                            text: qsTr("B +%1").arg(win.fmtInt(modelData.unbankedPartialXp || 0))
                                            onClicked: backend.claimPartialCredit(modelData.id)
                                        }

                                        LuGhostButton {
                                            visible: questRowRoot.isSelected
                                            text: qsTr("D Delete")
                                            onClicked: backend.deleteTask(modelData.id)
                                        }

                                        // Single Right Meta: Timing OR Today OR Overdue OR Estimate
                                        RowLayout {
                                            spacing: 5
                                            visible: modelData.isTiming || questRowRoot.isDueToday || questRowRoot.isOverdue || (modelData.estimatedMinutes || 0) > 0

                                            Rectangle {
                                                visible: !modelData.isTiming && questRowRoot.isOverdue
                                                width: 5
                                                height: 5
                                                radius: 2.5
                                                color: Tokens.danger
                                            }

                                            Text {
                                                textFormat: Text.PlainText
                                                text: modelData.isTiming
                                                      ? ((backend.dhyanaPaused ? "⏸ " : "") + backend.dhyanaFormattedTime)
                                                      : (questRowRoot.isOverdue
                                                         ? qsTr("overdue")
                                                         : (questRowRoot.isDueToday
                                                            ? qsTr("today")
                                                            : qsTr("~%1m").arg(win.fmtInt(modelData.estimatedMinutes))))
                                                color: modelData.isTiming
                                                       ? (backend.dhyanaOvertime ? Tokens.rajas : Tokens.accent)
                                                       : (questRowRoot.isOverdue
                                                          ? Tokens.danger
                                                          : (questRowRoot.isDueToday ? Tokens.rajas : Tokens.textMuted))
                                                font.family: Tokens.monoFont
                                                font.pixelSize: 11
                                                font.weight: modelData.isTiming ? Font.DemiBold : Font.Normal
                                            }
                                        }

                                        // Right-Edge XP
                                        Text {
                                            Layout.minimumWidth: 34
                                            horizontalAlignment: Text.AlignRight
                                            textFormat: Text.PlainText
                                            text: "+" + win.fmtInt(modelData.xpReward)
                                            color: (questRowRoot.isSelected || rowMouse.containsMouse) ? Tokens.accent : Tokens.textMuted
                                            font.family: Tokens.monoFont
                                            font.pixelSize: 12
                                            font.weight: Font.Medium
                                        }
                                    }
                                }
                            }
                        }

                                // Floating +XP Moment Toast (rises 8px and fades over 600ms)
                                Text {
                                    id: xpMomentToast
                                    property int xpAmount: 0
                                    anchors.right: parent.right
                                    anchors.rightMargin: 14
                                    y: 8
                                    opacity: 0.0
                                    textFormat: Text.PlainText
                                    text: "+" + win.fmtInt(xpAmount) + " " + Lore.t("xp")
                                    color: Tokens.accent
                                    font.family: Tokens.monoFont
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold

                                    SequentialAnimation {
                                        id: xpMomentAnim
                                        PropertyAction { target: xpMomentToast; property: "y"; value: 14 }
                                        PropertyAction { target: xpMomentToast; property: "opacity"; value: 1.0 }
                                        ParallelAnimation {
                                            NumberAnimation { target: xpMomentToast; property: "y"; to: 6; duration: backend.reduceMotion ? 0 : 600; easing.type: Easing.OutCubic }
                                            NumberAnimation { target: xpMomentToast; property: "opacity"; to: 0.0; duration: backend.reduceMotion ? 150 : 600 }
                                        }
                                    }
                                }

                                // Filtered empty state
                                Text {
                                    anchors.centerIn: parent
                                    visible: backend.taskCount > 0 && win.filteredTasks.length === 0
                                    textFormat: Text.PlainText
                                    text: qsTr("No quests match the current filter")
                                    color: Tokens.textMuted
                                    font.pixelSize: 13
                                }

                                // Empty State (Director Offer First when available)
                                ColumnLayout {
                                    width: parent.width - 48
                                    anchors.centerIn: parent
                                    visible: backend.taskCount === 0
                                    spacing: 10

                                    Text {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        text: backend.directorOffers.length > 0
                                              ? (Lore.t("director").toUpperCase() + " · " + Lore.t("offers").toUpperCase())
                                              : qsTr("No active %1").arg(Lore.t("quests").toLowerCase())
                                        color: backend.directorOffers.length > 0 ? Tokens.accent : Tokens.textSecondary
                                        font.family: backend.directorOffers.length > 0 ? Tokens.monoFont : ""
                                        font.pixelSize: backend.directorOffers.length > 0 ? 11 : 16
                                        font.weight: Font.DemiBold
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        text: backend.directorOffers.length > 0
                                              ? (backend.directorOffers[0].title || "")
                                              : qsTr("Press A to add a quest and start earning %1").arg(Lore.t("xp"))
                                        color: backend.directorOffers.length > 0 ? Tokens.text : Tokens.textMuted
                                        font.family: backend.directorOffers.length > 0 ? Tokens.monoFont : ""
                                        font.pixelSize: 13
                                    }

                                    RowLayout {
                                        visible: backend.directorOffers.length > 0
                                        Layout.alignment: Qt.AlignHCenter
                                        spacing: 8

                                        LuButton {
                                            primary: true
                                            text: qsTr("[Y] Accept Offer")
                                            onClicked: backend.acceptDirectorOffer(0)
                                        }

                                        LuGhostButton {
                                            text: qsTr("[N] Dismiss")
                                            onClicked: backend.dismissDirectorOffer(0)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Footer Bar
            Rectangle {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.preferredHeight: 36
                color: Tokens.surface
                radius: Tokens.r
                border.color: Tokens.border
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10

                    // Guna shape + Laya (Rupak 3+2+2) pips
                    Rectangle {
                        id: footerLayaChip
                        Layout.preferredHeight: 22
                        Layout.preferredWidth: gunaLayaRow.implicitWidth + 14
                        color: Tokens.raised
                        radius: Math.max(0, Tokens.r - 2)

                        RowLayout {
                            id: gunaLayaRow
                            anchors.centerIn: parent
                            spacing: 6

                            GunaMark {
                                guna: backend.gunaState
                            }

                            LayaPips {
                                activeDays: backend.rhythmDays
                                restToday: backend.todayIsRest
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: win.fmtInt(backend.rhythmDays) + "/7"
                                color: backend.comebackActive ? Tokens.accent : Tokens.textSecondary
                                font.family: Tokens.monoFont
                                font.pixelSize: 11
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.toggleRestDay()
                        }
                    }

                    // Active Dhyana Session Pill (breathing dot when running)
                    Rectangle {
                        visible: backend.dhyanaActive
                        Layout.preferredHeight: 20
                        Layout.preferredWidth: dhyanaChipRow.implicitWidth + 16
                        radius: Math.max(0, Tokens.r - 2)
                        color: Tokens.raised

                        RowLayout {
                            id: dhyanaChipRow
                            anchors.centerIn: parent
                            spacing: 6

                            Rectangle {
                                width: 6
                                height: 6
                                radius: 3
                                color: backend.dhyanaOvertime ? Tokens.rajas : Tokens.accent
                                opacity: 1.0
                                SequentialAnimation on opacity {
                                    running: backend.dhyanaActive && !backend.dhyanaPaused && !backend.reduceMotion
                                    loops: Animation.Infinite
                                    NumberAnimation { to: 0.7; duration: 1500; easing.type: Easing.InOutSine }
                                    NumberAnimation { to: 1.0; duration: 1500; easing.type: Easing.InOutSine }
                                }
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: (backend.dhyanaPaused ? "⏸ " : "") + backend.dhyanaTaskTitle + "  " + backend.dhyanaFormattedTime
                                color: backend.dhyanaOvertime ? Tokens.rajas : Tokens.accent
                                font.family: Tokens.monoFont
                                font.pixelSize: 11
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.togglePauseSession()
                        }
                    }

                    // Active Audio Sanctum Pill (Cliamp / Blanket) -> opens Nada (S)
                    LuChip {
                        visible: backend.audioSummaryLabel.length > 0
                        Layout.maximumWidth: 220
                        text: backend.audioSummaryLabel
                        mono: true
                        textColor: Tokens.accent

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.toggleOverlay("nada")
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: backend.errorMessage.length > 0
                              ? backend.errorMessage
                              : (backend.statusMessage.length > 0 ? backend.statusMessage : qsTr("Ready"))
                        color: backend.errorMessage.length > 0 ? Tokens.danger : Tokens.textSecondary
                        font.pixelSize: 12
                    }

                    Text {
                        visible: win.width >= 820
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: parent.width * 0.54
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: qsTr("A Add · Enter Focus · Space Complete · F Dhyana · S Nada · Shift+R Rest · ? Help")
                        color: Tokens.textMuted
                        font.family: Tokens.monoFont
                        font.pixelSize: 11
                    }
                }
            }
        }

        // Dhyana Focus Timer & Time Ledger (F) — Compact Modal (max 560x440)
        FocusScope {
            anchors.fill: parent
            visible: win.dhyanaVisible
            focus: visible
            onVisibleChanged: if (visible) forceActiveFocus()

            Rectangle {
                anchors.fill: parent
                color: Tokens.backdrop
            }

            MouseArea {
                anchors.fill: parent
                onClicked: win.dhyanaVisible = false
            }

            Rectangle {
                id: dhyanaCard
                width: Math.min(680, parent.width - 28)
                height: Math.min(540, parent.height - 24)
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
                    id: dhyanaLayout
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12

                    // Top Header Bar
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: qsTr("Dhyana")
                            color: Tokens.text
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }

                        LuGhostButton {
                            text: qsTr("Close")
                            onClicked: win.dhyanaVisible = false
                        }
                    }

                    // Timer Display & Controls
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: timerCol.implicitHeight + 20
                        color: Tokens.surface
                        radius: Tokens.r
                        border.color: Tokens.border
                        border.width: 1

                        ColumnLayout {
                            id: timerCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        textFormat: Text.PlainText
                                        text: backend.dhyanaFormattedTime
                                        color: backend.dhyanaOvertime ? Tokens.rajas : Tokens.text
                                        font.family: Tokens.monoFont
                                        font.pixelSize: 28
                                        font.weight: Font.DemiBold
                                    }

                                    Rectangle {
                                        visible: backend.dhyanaOvertime
                                        Layout.preferredWidth: 120
                                        Layout.preferredHeight: 2
                                        color: Tokens.rajas
                                        radius: 1
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        elide: Text.ElideRight
                                        textFormat: Text.PlainText
                                        text: backend.dhyanaActive
                                              ? ((backend.dhyanaPaused ? qsTr("PAUSED · ") : (backend.dhyanaOvertime ? qsTr("OVERTIME · ") : qsTr("ACTIVE · ")))
                                                 + backend.dhyanaTaskTitle)
                                              : qsTr("No active session")
                                        color: backend.dhyanaActive ? (backend.dhyanaOvertime ? Tokens.rajas : Tokens.accent) : Tokens.textMuted
                                        font.family: Tokens.monoFont
                                        font.pixelSize: 11
                                    }
                                }

                                RowLayout {
                                    spacing: 6
                                    LuButton {
                                        text: backend.dhyanaPaused ? qsTr("Resume") : qsTr("Pause")
                                        enabled: backend.dhyanaActive
                                        onClicked: backend.togglePauseSession()
                                    }
                                    LuButton {
                                        visible: backend.dhyanaActive && backend.dhyanaTaskId <= 0 && backend.selectedIndex >= 0
                                        text: qsTr("Stop & Assign")
                                        onClicked: backend.stopSession(backend.tasks[backend.selectedIndex].id)
                                    }
                                    LuButton {
                                        text: qsTr("Stop")
                                        enabled: backend.dhyanaActive
                                        onClicked: backend.stopSession()
                                    }
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                LuButton {
                                    primary: true
                                    text: qsTr("Focus Quest")
                                    enabled: backend.selectedIndex >= 0
                                    onClicked: backend.startSelectedQuestSession()
                                }
                                LuButton {
                                    text: Lore.t("preset_24")
                                    onClicked: backend.startScreenSession("timed", 24, backend.selectedIndex >= 0 ? backend.tasks[backend.selectedIndex].id : -1)
                                }
                                LuButton {
                                    text: Lore.t("preset_48")
                                    onClicked: backend.startScreenSession("timed", 48, backend.selectedIndex >= 0 ? backend.tasks[backend.selectedIndex].id : -1)
                                }
                                LuButton {
                                    text: qsTr("Endless")
                                    onClicked: backend.startScreenSession("endless", 0, backend.selectedIndex >= 0 ? backend.tasks[backend.selectedIndex].id : -1)
                                }
                                LuButton {
                                    primary: logMinutesRow.visible
                                    text: qsTr("Log")
                                    onClicked: {
                                        logMinutesRow.visible = !logMinutesRow.visible;
                                        if (logMinutesRow.visible) {
                                            logMinutesInput.text = "";
                                            logMinutesInput.forceActiveFocus();
                                        }
                                    }
                                }
                            }

                            RowLayout {
                                id: logMinutesRow
                                visible: false
                                Layout.fillWidth: true
                                spacing: 6

                                LuField {
                                    id: logMinutesInput
                                    Layout.fillWidth: true
                                    implicitHeight: 28
                                    placeholderText: backend.selectedIndex >= 0
                                        ? qsTr("Minutes already worked on \"%1\" (e.g. 50)").arg(backend.tasks[backend.selectedIndex].title)
                                        : qsTr("Minutes to log (unassigned, e.g. 50)")
                                    validator: IntValidator { bottom: 1; top: 1440 }
                                    function submitLog() {
                                        const mins = parseInt(text.trim(), 10);
                                        if (mins > 0) {
                                            const tid = backend.selectedIndex >= 0 ? backend.tasks[backend.selectedIndex].id : -1;
                                            if (backend.logPastSession(mins, tid)) {
                                                text = "";
                                                focus = false;
                                                logMinutesRow.visible = false;
                                            }
                                        }
                                    }
                                    Keys.onReturnPressed: submitLog()
                                    Keys.onEnterPressed: submitLog()
                                }

                                LuButton {
                                    primary: true
                                    text: qsTr("Save")
                                    enabled: parseInt(logMinutesInput.text.trim(), 10) > 0
                                    onClicked: logMinutesInput.submitLog()
                                }

                                LuGhostButton {
                                    text: qsTr("Cancel")
                                    onClicked: {
                                        logMinutesInput.focus = false;
                                        logMinutesRow.visible = false;
                                    }
                                }
                            }
                        }
                    }

                    // 1-Line Mini-Player
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        color: Tokens.surface
                        radius: Tokens.r
                        border.color: Tokens.border
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 6
                            spacing: 6

                            LuIcon {
                                name: "music"
                                size: 14
                                color: Tokens.accent
                            }

                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: backend.cliampTitle.length > 0
                                      ? (backend.cliampTitle + (backend.cliampArtist.length > 0 ? (" · " + backend.cliampArtist) : ""))
                                      : (backend.audioSummaryLabel.length > 0 ? backend.audioSummaryLabel : qsTr("No audio playing"))
                                color: Tokens.textSecondary
                                font.pixelSize: 12
                            }

                            LuGhostButton {
                                implicitWidth: 28
                                leftPadding: 4
                                rightPadding: 4
                                text: ""
                                onClicked: backend.cliampPrev()
                                LuIcon { anchors.centerIn: parent; name: "skip-back"; size: 13; color: Tokens.textSecondary }
                            }

                            LuGhostButton {
                                implicitWidth: 28
                                leftPadding: 4
                                rightPadding: 4
                                text: ""
                                onClicked: backend.cliampTogglePlay()
                                LuIcon { anchors.centerIn: parent; name: backend.cliampState === "playing" ? "pause" : "play"; size: 13; color: Tokens.accent }
                            }

                            LuGhostButton {
                                implicitWidth: 28
                                leftPadding: 4
                                rightPadding: 4
                                text: ""
                                onClicked: backend.cliampNext()
                                LuIcon { anchors.centerIn: parent; name: "skip-forward"; size: 13; color: Tokens.textSecondary }
                            }

                            LuGhostButton {
                                text: qsTr("S Nada")
                                onClicked: win.openOverlay("nada")
                            }
                        }
                    }

                    // Ledger / Itihasa Switcher
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        LuButton {
                            primary: win.dhyanaTab !== "itihasa"
                            text: qsTr("%1 (%2)").arg(Lore.t("ledger")).arg(win.fmtInt(backend.recentSessions.length))
                            onClicked: win.dhyanaTab = "ledger"
                        }

                        LuButton {
                            primary: win.dhyanaTab === "itihasa"
                            text: qsTr("Itihasa (%1)").arg(win.fmtInt(backend.chronicleEntries.length))
                            onClicked: win.dhyanaTab = "itihasa"
                        }
                    }

                    // Scrollable Time Ledger (Lekha) & Itihasa (Chronicle)
                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentHeight: win.dhyanaTab === "itihasa" ? itihasaContent.implicitHeight : ledgerContent.implicitHeight
                        clip: true
                        ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                        ColumnLayout {
                            id: itihasaContent
                            visible: win.dhyanaTab === "itihasa"
                            width: parent.width
                            spacing: 8

                            Repeater {
                                model: backend.chronicleEntries
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: itihasaRowCol.implicitHeight + 16
                                    color: Tokens.surface
                                    radius: Tokens.r

                                    Rectangle {
                                        width: 2
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.topMargin: 8
                                        anchors.bottomMargin: 8
                                        anchors.leftMargin: 8
                                        radius: 1
                                        color: Tokens.accent
                                    }

                                    ColumnLayout {
                                        id: itihasaRowCol
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.leftMargin: 18
                                        anchors.rightMargin: 10
                                        spacing: 4

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            LuChip {
                                                text: modelData.parva
                                                mono: true
                                                textColor: Tokens.accent
                                            }

                                            LuChip {
                                                visible: (modelData.adhyayaTitle || "").length > 0
                                                text: modelData.adhyayaTitle || ""
                                                mono: true
                                            }

                                            Item { Layout.fillWidth: true }

                                            Text {
                                                textFormat: Text.PlainText
                                                text: modelData.createdDate
                                                color: Tokens.textMuted
                                                font.family: Tokens.monoFont
                                                font.pixelSize: 11
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            textFormat: Text.PlainText
                                            text: modelData.line
                                            color: Tokens.text
                                            font.family: Tokens.monoFont
                                            font.pixelSize: 12
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: backend.chronicleEntries.length === 0
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: qsTr("Your Itihasa (chronicle) begins when you complete a Karya (quest), keep a Khali (rest beat), or log a Ghati (24m) of Dhyana.")
                                color: Tokens.textMuted
                                font.family: Tokens.monoFont
                                font.pixelSize: 12
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("%1 (%2 / %3)").arg(Lore.t("seals").toUpperCase()).arg(backend.earnedMudraCount).arg(backend.mudras.length)
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: backend.mudras
                                    delegate: LuChip {
                                        text: (modelData.earned ? "✦ " : "○ ") + modelData.title
                                        opacity: modelData.earned ? 1.0 : 0.45
                                    }
                                }
                            }

                            // Pustaka (strictly hidden until Rank S)
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                visible: backend.pustakaUnlocked

                                Text {
                                    textFormat: Text.PlainText
                                    text: Lore.t("book").toUpperCase()
                                    color: Tokens.textMuted
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    font.letterSpacing: 0.9
                                }

                                Repeater {
                                    model: backend.pustakas
                                    delegate: RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Text {
                                            Layout.fillWidth: true
                                            textFormat: Text.PlainText
                                            text: modelData.title + (modelData.sealed ? qsTr(" (Sealed)") : qsTr(" (Open)"))
                                            color: Tokens.text
                                            font.pixelSize: 12
                                        }
                                        LuButton {
                                            text: qsTr("Export Markdown")
                                            onClicked: backend.exportPustakaMarkdown(modelData.volume)
                                        }
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            id: ledgerContent
                            visible: win.dhyanaTab !== "itihasa"
                            width: parent.width
                            spacing: 8

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("%1 (%2)").arg(Lore.t("ledger").toUpperCase()).arg(win.fmtInt(backend.recentSessions.length))
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            Repeater {
                                model: backend.recentSessions
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    color: Tokens.surface
                                    radius: Tokens.r

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 8
                                        spacing: 8

                                        Text {
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: modelData.taskTitle
                                            color: Tokens.textSecondary
                                            font.pixelSize: 12
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: modelData.durationLabel
                                            color: Tokens.accent
                                            font.family: Tokens.monoFont
                                            font.pixelSize: 12
                                        }

                                        LuGhostButton {
                                            visible: (modelData.taskId || -1) <= 0 && backend.selectedIndex >= 0
                                            text: qsTr("Assign")
                                            onClicked: backend.assignSession(modelData.id, backend.tasks[backend.selectedIndex].id)
                                        }

                                        LuGhostButton {
                                            enabled: (modelData.activeMinutes || 1) > 5
                                            text: "-5m"
                                            onClicked: backend.trimSession(modelData.id, Math.max(1, (modelData.activeMinutes || 6) - 5))
                                        }

                                        LuGhostButton {
                                            text: "+5m"
                                            onClicked: backend.trimSession(modelData.id, (modelData.activeMinutes || 1) + 5)
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: backend.recentSessions.length === 0
                                textFormat: Text.PlainText
                                text: qsTr("No completed Dhyana sessions yet")
                                color: Tokens.textMuted
                                font.pixelSize: 12
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("QUEST BREAKDOWN")
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            Repeater {
                                model: backend.questTimeBreakdown
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 32
                                    color: Tokens.surface
                                    radius: Tokens.r

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Text {
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: modelData.title + (modelData.status === "completed" ? qsTr("  [Done]") : "")
                                            color: modelData.status === "completed" ? Tokens.textMuted : Tokens.text
                                            font.pixelSize: 12
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("%1 sess · %2 / ~%3m")
                                                  .arg(win.fmtInt(modelData.sessionCount))
                                                  .arg(modelData.trackedLabel)
                                                  .arg(win.fmtInt(modelData.estimatedMinutes))
                                            color: Tokens.accent
                                            font.family: Tokens.monoFont
                                            font.pixelSize: 11
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: backend.questTimeBreakdown.length === 0
                                textFormat: Text.PlainText
                                text: qsTr("No per-quest time logged yet")
                                color: Tokens.textMuted
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }
        }

        // Nada Audio Overlay (S): Music (Cliamp) | Ambient (Blanket)
        FocusScope {
            anchors.fill: parent
            visible: win.nadaVisible
            focus: visible
            onVisibleChanged: if (visible) forceActiveFocus()

            Rectangle {
                anchors.fill: parent
                color: Tokens.backdrop
            }

            MouseArea {
                anchors.fill: parent
                onClicked: win.nadaVisible = false
            }

            Rectangle {
                id: nadaCard
                width: Math.min(920, parent.width - 28)
                height: Math.min(680, parent.height - 24)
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
                    id: nadaLayout
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 10

                    // Top Header Bar
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: qsTr("Nada — Music & Ambient")
                            color: Tokens.text
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }

                        // Sync Audio with Dhyana Timer Toggle
                        LuButton {
                            primary: backend.syncAudioWithDhyana
                            text: backend.syncAudioWithDhyana ? qsTr("Timer-Audio Sync: ON") : qsTr("Timer-Audio Sync: OFF")
                            onClicked: backend.syncAudioWithDhyana = !backend.syncAudioWithDhyana
                        }

                        LuGhostButton {
                            text: qsTr("Close")
                            onClicked: win.nadaVisible = false
                        }
                    }

                    // Level 1 Navigation: Segmented Control [ Music | Ambient ]
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 10

                        // App Switcher Bar: [ MUSIC (CLIAMP) ] vs [ AMBIENT (BLANKET) ]
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            // Cliamp App Card Button
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 46
                                color: backend.activeAudioApp === "cliamp" ? Tokens.surface : Tokens.canvas
                                radius: Tokens.r
                                border.color: backend.activeAudioApp === "cliamp" ? Tokens.accent : Tokens.border
                                border.width: 1

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 10

                                    Rectangle {
                                        Layout.preferredWidth: 10
                                        Layout.preferredHeight: 10
                                        radius: 5
                                        color: backend.cliampState === "playing"
                                               ? theme.accent
                                               : (backend.cliampRunning ? "#ffaa5c" : "#585864")
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 1

                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("CLIAMP MUSIC / SPOTIFY / FM")
                                            color: backend.activeAudioApp === "cliamp" ? "#f4f4f6" : "#b4b4c0"
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: backend.cliampRunning
                                                  ? (backend.cliampTitle.length > 0
                                                     ? (backend.cliampState.toUpperCase() + " · " + backend.cliampTitle)
                                                     : qsTr("Connected · Ready to load playlist"))
                                                  : qsTr("Daemon offline — click to start or select playlist")
                                            color: backend.cliampState === "playing" ? theme.accent : "#8e8e98"
                                            font.pixelSize: 11
                                        }
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.activeAudioApp = "cliamp"
                                }
                            }

                            // Blanket App Card Button
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 46
                                color: backend.activeAudioApp === "blanket" ? "#20202c" : "#14141a"
                                radius: Math.min(4, theme.radius)
                                border.color: backend.activeAudioApp === "blanket" ? theme.accent : "#282834"
                                border.width: 1

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 10

                                    Rectangle {
                                        Layout.preferredWidth: 10
                                        Layout.preferredHeight: 10
                                        radius: 5
                                        color: (backend.blanketPlaying && backend.blanketActiveSoundCount > 0)
                                               ? theme.accent
                                               : (backend.blanketActiveSoundCount > 0 ? "#ffaa5c" : "#585864")
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 1

                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("BLANKET AMBIENT SOUNDSCAPES")
                                            color: backend.activeAudioApp === "blanket" ? "#f4f4f6" : "#b4b4c0"
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: backend.blanketPlaying && backend.blanketActiveSoundCount > 0
                                                  ? qsTr("PLAYING · %1 active sounds · Master %2%")
                                                        .arg(win.fmtInt(backend.blanketActiveSoundCount))
                                                        .arg(win.fmtInt(backend.blanketMasterVolume))
                                                  : qsTr("Paused / Idle · 14 ambient loops ready")
                                            color: (backend.blanketPlaying && backend.blanketActiveSoundCount > 0) ? theme.accent : "#8e8e98"
                                            font.pixelSize: 11
                                        }
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.activeAudioApp = "blanket"
                                }
                            }
                        }

                        // -----------------------------------------------------------------
                        // SUB-VIEW A: CLIAMP PLAYER & TWO-PANE SPOTIFY / RADIO / LOCAL BROWSER
                        // -----------------------------------------------------------------
                        ColumnLayout {
                            visible: backend.activeAudioApp === "cliamp"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 8

                            // Cliamp Now Playing & Transport Deck
                            Rectangle {
                                id: cliampPlayerCard
                                Layout.fillWidth: true
                                Layout.preferredHeight: 122
                                color: "#14141a"
                                radius: Math.min(4, theme.radius)
                                border.color: (cliampPlayerCard.activeFocus || backend.cliampState === "playing") ? theme.accent : "#282834"
                                border.width: cliampPlayerCard.activeFocus ? 2 : 1
                                activeFocusOnTab: true
                                Keys.onDownPressed: event => {
                                    if (cliampTrackListView.count > 0)
                                        cliampTrackListView.forceActiveFocus();
                                    else if (cliampPlaylistListView.count > 0)
                                        cliampPlaylistListView.forceActiveFocus();
                                    event.accepted = true;
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 6

                                    // Row 1: Track Title, Artist, Daemon controls
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            spacing: 1

                                            Text {
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: backend.cliampTitle.length > 0
                                                      ? backend.cliampTitle
                                                      : (backend.cliampRunning ? qsTr("No track active — click a playlist on the left, then click any song") : qsTr("Cliamp Daemon Offline"))
                                                color: "#f4f4f6"
                                                font.pixelSize: 14
                                                font.bold: true
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: backend.cliampArtist.length > 0
                                                      ? (backend.cliampArtist + (backend.cliampAlbum.length > 0 ? ("  •  " + backend.cliampAlbum) : ""))
                                                      : (backend.cliampPlaylist.length > 0 ? backend.cliampPlaylist : qsTr("Spotify Playlists / Cliamp Radio / Local"))
                                                color: "#9a9aa6"
                                                font.pixelSize: 11
                                            }
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: backend.cliampFormattedProgress
                                            color: theme.accent
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Rectangle {
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: restartText.implicitWidth + 18
                                            color: restartHover.containsMouse ? "#262634" : "#1c1c24"
                                            radius: Math.min(4, theme.radius)
                                            border.color: "#323240"
                                            border.width: 1

                                            Text {
                                                id: restartText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: backend.cliampRunning ? qsTr("Restart") : qsTr("Start Daemon")
                                                color: "#d4d4dc"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }

                                            MouseArea {
                                                id: restartHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.startCliampDaemon(backend.cliampProvider)
                                            }
                                        }

                                        Rectangle {
                                            visible: backend.cliampRunning
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: stopDaemonText.implicitWidth + 18
                                            color: stopDaemonHover.containsMouse ? "#2c1e24" : "#1c1c24"
                                            radius: Math.min(4, theme.radius)
                                            border.color: stopDaemonHover.containsMouse ? "#ff6b6b" : "#323240"
                                            border.width: 1

                                            Text {
                                                id: stopDaemonText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: qsTr("Stop Daemon")
                                                color: stopDaemonHover.containsMouse ? "#ff8a8a" : "#b4b4c0"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }

                                            MouseArea {
                                                id: stopDaemonHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.stopCliampDaemon()
                                            }
                                        }
                                    }

                                    // Row 2: Interactive Click & Drag Track Seek Bar
                                    Item {
                                        id: cliampSeekBar
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 14

                                        property bool dragging: false
                                        property real dragRatio: 0.0
                                        readonly property real liveRatio: backend.cliampDurationSecs > 0
                                            ? Math.min(1.0, Math.max(0.0, backend.cliampPositionSecs / backend.cliampDurationSecs))
                                            : 0.0
                                        readonly property real displayRatio: dragging ? dragRatio : liveRatio

                                        Rectangle {
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: parent.width
                                            height: (seekMouse.containsMouse || cliampSeekBar.dragging) ? 7 : 5
                                            color: "#22222c"
                                            radius: height / 2

                                            Rectangle {
                                                width: cliampSeekBar.displayRatio * parent.width
                                                height: parent.height
                                                color: theme.accent
                                                radius: height / 2
                                            }
                                        }

                                        Rectangle {
                                            visible: backend.cliampDurationSecs > 0 && (seekMouse.containsMouse || cliampSeekBar.dragging)
                                            width: 12
                                            height: 12
                                            radius: 6
                                            color: theme.accent
                                            border.color: "#0e0e10"
                                            border.width: 1
                                            anchors.verticalCenter: parent.verticalCenter
                                            x: Math.max(0, Math.min(parent.width - width, (cliampSeekBar.displayRatio * parent.width) - (width / 2)))
                                        }

                                        MouseArea {
                                            id: seekMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            enabled: backend.cliampDurationSecs > 0
                                            cursorShape: backend.cliampDurationSecs > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor

                                            function ratioFor(x) {
                                                return Math.max(0.0, Math.min(1.0, x / Math.max(1, cliampSeekBar.width)));
                                            }

                                            onPressed: function(mouse) {
                                                cliampSeekBar.dragging = true;
                                                cliampSeekBar.dragRatio = ratioFor(mouse.x);
                                            }
                                            onPositionChanged: function(mouse) {
                                                if (cliampSeekBar.dragging) {
                                                    cliampSeekBar.dragRatio = ratioFor(mouse.x);
                                                }
                                            }
                                            onReleased: function(mouse) {
                                                const r = ratioFor(mouse.x);
                                                cliampSeekBar.dragging = false;
                                                if (backend.cliampDurationSecs > 0) {
                                                    backend.cliampSeekAbsolute(Math.round(r * backend.cliampDurationSecs));
                                                }
                                            }
                                            onCanceled: cliampSeekBar.dragging = false
                                        }
                                    }

                                    // Row 3: Uniform Transport Controls + Shuffle/Repeat + Volume dB Slider
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Rectangle {
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: prevBtnText.implicitWidth + 16
                                            color: prevHover.containsMouse ? "#262634" : "#1c1c24"
                                            radius: Math.min(4, theme.radius)
                                            border.color: "#323240"
                                            border.width: 1
                                            Text {
                                                id: prevBtnText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: qsTr("Prev")
                                                color: "#d4d4dc"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }
                                            MouseArea {
                                                id: prevHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cliampPrev()
                                            }
                                        }

                                        Rectangle {
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: playBtnText.implicitWidth + 18
                                            color: backend.cliampState === "playing" ? theme.accent : (playHover.containsMouse ? "#262634" : "#1c1c24")
                                            radius: Math.min(4, theme.radius)
                                            border.color: backend.cliampState === "playing" ? theme.accent : "#323240"
                                            border.width: 1
                                            Text {
                                                id: playBtnText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: backend.cliampState === "playing" ? qsTr("Pause") : qsTr("Play")
                                                color: backend.cliampState === "playing" ? theme.accentForeground : "#f4f4f6"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }
                                            MouseArea {
                                                id: playHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cliampTogglePlay()
                                            }
                                        }

                                        Rectangle {
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: nextBtnText.implicitWidth + 16
                                            color: nextHover.containsMouse ? "#262634" : "#1c1c24"
                                            radius: Math.min(4, theme.radius)
                                            border.color: "#323240"
                                            border.width: 1
                                            Text {
                                                id: nextBtnText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: qsTr("Next")
                                                color: "#d4d4dc"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }
                                            MouseArea {
                                                id: nextHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cliampNext()
                                            }
                                        }

                                        Rectangle {
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: stopBtnText.implicitWidth + 16
                                            color: stopHover.containsMouse ? "#262634" : "#1c1c24"
                                            radius: Math.min(4, theme.radius)
                                            border.color: "#323240"
                                            border.width: 1
                                            Text {
                                                id: stopBtnText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: qsTr("Stop")
                                                color: "#b4b4c0"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }
                                            MouseArea {
                                                id: stopHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cliampStop()
                                            }
                                        }

                                        Rectangle {
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: shuffleBtnText.implicitWidth + 16
                                            color: backend.cliampShuffle ? theme.accent : (shuffleHover.containsMouse ? "#262634" : "#1c1c24")
                                            radius: Math.min(4, theme.radius)
                                            border.color: backend.cliampShuffle ? theme.accent : "#323240"
                                            border.width: 1
                                            Text {
                                                id: shuffleBtnText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: backend.cliampShuffle ? qsTr("Shuffle: ON") : qsTr("Shuffle")
                                                color: backend.cliampShuffle ? theme.accentForeground : "#b4b4c0"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }
                                            MouseArea {
                                                id: shuffleHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cliampToggleShuffle()
                                            }
                                        }

                                        Rectangle {
                                            Layout.preferredHeight: 28
                                            Layout.preferredWidth: repeatBtnText.implicitWidth + 16
                                            color: backend.cliampRepeat !== "Off" ? "#242436" : (repeatHover.containsMouse ? "#262634" : "#1c1c24")
                                            radius: Math.min(4, theme.radius)
                                            border.color: backend.cliampRepeat !== "Off" ? theme.accent : "#323240"
                                            border.width: 1
                                            Text {
                                                id: repeatBtnText
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: qsTr("Repeat: %1").arg(backend.cliampRepeat)
                                                color: backend.cliampRepeat !== "Off" ? theme.accent : "#b4b4c0"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }
                                            MouseArea {
                                                id: repeatHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cliampCycleRepeat()
                                            }
                                        }

                                        Text {
                                            visible: win.width >= 900
                                            textFormat: Text.PlainText
                                            text: qsTr("←/→ ±5s")
                                            color: "#6a6a78"
                                            font.pixelSize: 10
                                        }

                                        Item { Layout.fillWidth: true }

                                        // Volume Controls (-30dB to +6dB)
                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("VOL %1%2dB").arg(backend.cliampVolumeDb > 0 ? "+" : "").arg(win.fmtInt(backend.cliampVolumeDb))
                                            color: "#b4b4c0"
                                            font.pixelSize: 11
                                            font.bold: true
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: 26
                                            Layout.preferredHeight: 22
                                            color: "#22222c"
                                            radius: 3
                                            border.color: "#323240"
                                            border.width: 1
                                            Text {
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: "-3"
                                                color: "#d4d4dc"
                                                font.pixelSize: 11
                                            }
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cliampSetVolume(backend.cliampVolumeDb - 3)
                                            }
                                        }

                                        Rectangle {
                                            id: cliampVolBar
                                            Layout.preferredWidth: 80
                                            Layout.preferredHeight: 10
                                            color: "#22222c"
                                            radius: 5
                                            border.color: "#323240"
                                            border.width: 1

                                            Rectangle {
                                                width: Math.max(0, Math.min(parent.width, ((backend.cliampVolumeDb + 30) / 36.0) * parent.width))
                                                height: parent.height
                                                radius: 5
                                                color: theme.accent
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: function(mouse) {
                                                    const ratio = Math.max(0, Math.min(1, mouse.x / cliampVolBar.width));
                                                    backend.cliampSetVolume(Math.round(-30 + ratio * 36));
                                                }
                                            }
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: 26
                                            Layout.preferredHeight: 22
                                            color: "#22222c"
                                            radius: 3
                                            border.color: "#323240"
                                            border.width: 1
                                            Text {
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: "+3"
                                                color: "#d4d4dc"
                                                font.pixelSize: 11
                                            }
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.cliampSetVolume(backend.cliampVolumeDb + 3)
                                            }
                                        }
                                    }
                                }
                            }

                            // Provider Switcher Bar (Spotify / Cliamp Radio / Local) + Status + Direct URI Input
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("PROVIDER:")
                                    color: "#8e8e98"
                                    font.pixelSize: 11
                                    font.bold: true
                                }

                                Repeater {
                                    model: [
                                        { id: "spotify", label: qsTr("Spotify Playlists") },
                                        { id: "cliamp",  label: qsTr("Cliamp Radio") },
                                        { id: "local",   label: qsTr("Local / History") }
                                    ]
                                    delegate: Rectangle {
                                        Layout.preferredHeight: 28
                                        Layout.preferredWidth: provPillText.implicitWidth + 18
                                        color: backend.cliampProvider === modelData.id ? theme.accent : "#1c1c24"
                                        radius: Math.min(4, theme.radius)
                                        border.color: backend.cliampProvider === modelData.id ? theme.accent : "#2c2c38"
                                        border.width: 1

                                        Text {
                                            id: provPillText
                                            anchors.centerIn: parent
                                            textFormat: Text.PlainText
                                            text: modelData.label
                                            color: backend.cliampProvider === modelData.id ? theme.accentForeground : "#d4d4dc"
                                            font.pixelSize: 11
                                            font.bold: true
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: backend.cliampProvider = modelData.id
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.preferredHeight: 28
                                    Layout.preferredWidth: reloadPlText.implicitWidth + 16
                                    color: "#1c1c24"
                                    radius: Math.min(4, theme.radius)
                                    border.color: "#2c2c38"
                                    border.width: 1

                                    Text {
                                        id: reloadPlText
                                        anchors.centerIn: parent
                                        textFormat: Text.PlainText
                                        text: backend.cliampLoading ? qsTr("Loading...") : qsTr("Reload")
                                        color: backend.cliampLoading ? theme.accent : "#d4d4dc"
                                        font.pixelSize: 11
                                        font.bold: true
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: backend.refreshCliampProviderPlaylists()
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: backend.cliampLoadingStatus
                                    color: backend.cliampLoading ? theme.accent : "#8e8e98"
                                    font.pixelSize: 11
                                    font.bold: backend.cliampLoading
                                }

                                LuField {
                                    id: cliampUriInput
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: 165
                                    Layout.minimumWidth: 90
                                    placeholderText: qsTr("spotify:track:... or URL")
                                    font.pixelSize: 11
                                    Keys.onReturnPressed: {
                                        if (cliampUriInput.text.trim().length > 0) {
                                            backend.cliampPlayTrack(cliampUriInput.text.trim());
                                            cliampUriInput.text = "";
                                        }
                                    }
                                }

                                LuButton {
                                    text: qsTr("Queue")
                                    onClicked: {
                                        if (cliampUriInput.text.trim().length > 0) {
                                            backend.cliampPlayTrack(cliampUriInput.text.trim());
                                            cliampUriInput.text = "";
                                        }
                                    }
                                }
                            }

                            // Two-Pane Split Browser: Left = Playlists, Right = Songs in Selected Playlist (supports 600-1000+ songs)
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: 8

                                // LEFT PANE: PLAYLISTS BROWSER
                                Rectangle {
                                    Layout.preferredWidth: Math.min(275, Math.max(200, parent.width * 0.35))
                                    Layout.fillHeight: true
                                    color: "#14141a"
                                    radius: Math.min(4, theme.radius)
                                    border.color: "#272730"
                                    border.width: 1

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Text {
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: qsTr("PLAYLISTS (%1/%2)")
                                                      .arg(win.fmtInt(backend.cliampPlaylists.length))
                                                      .arg(win.fmtInt(backend.cliampTotalPlaylistCount))
                                                color: "#d4d4dc"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }
                                        }

                                        LuField {
                                            id: cliampPlaylistFilterInput
                                            Layout.fillWidth: true
                                            placeholderText: qsTr("Search playlists...")
                                            text: backend.cliampPlaylistFilter
                                            font.pixelSize: 12
                                            onTextEdited: backend.cliampPlaylistFilter = text
                                            function focusPlaylistList() {
                                                if (cliampPlaylistListView.count > 0) {
                                                    if (cliampPlaylistListView.currentIndex < 0 || cliampPlaylistListView.currentIndex >= cliampPlaylistListView.count)
                                                        cliampPlaylistListView.currentIndex = 0;
                                                    cliampPlaylistListView.forceActiveFocus();
                                                }
                                            }
                                            Keys.onUpPressed: event => { cliampPlayerCard.forceActiveFocus(); event.accepted = true; }
                                            Keys.onDownPressed: event => { focusPlaylistList(); event.accepted = true; }
                                            Keys.onReturnPressed: event => { focusPlaylistList(); event.accepted = true; }
                                            Keys.onEnterPressed: event => { focusPlaylistList(); event.accepted = true; }
                                        }

                                        ListView {
                                            id: cliampPlaylistListView
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            clip: true
                                            spacing: 4
                                            model: backend.cliampPlaylists
                                            currentIndex: 0
                                            keyNavigationEnabled: true
                                            activeFocusOnTab: true
                                            onCountChanged: {
                                                if (count === 0) currentIndex = -1;
                                                else if (currentIndex < 0 || currentIndex >= count) currentIndex = 0;
                                            }
                                            function selectCurrentPlaylist() {
                                                if (currentIndex < 0 || currentIndex >= backend.cliampPlaylists.length)
                                                    return;
                                                const p = backend.cliampPlaylists[currentIndex];
                                                backend.selectCliampPlaylist(p.id, p.name, p.provider, false);
                                            }
                                            Keys.onUpPressed: event => {
                                                if (currentIndex > 0)
                                                    currentIndex--;
                                                else
                                                    cliampPlayerCard.forceActiveFocus();
                                                event.accepted = true;
                                            }
                                            Keys.onDownPressed: event => {
                                                if (currentIndex < count - 1)
                                                    currentIndex++;
                                                event.accepted = true;
                                            }
                                            Keys.onRightPressed: event => {
                                                if (cliampTrackListView.count > 0) {
                                                    if (cliampTrackListView.currentIndex < 0 || cliampTrackListView.currentIndex >= cliampTrackListView.count)
                                                        cliampTrackListView.currentIndex = 0;
                                                    cliampTrackListView.forceActiveFocus();
                                                } else {
                                                    cliampTrackFilterInput.forceActiveFocus();
                                                }
                                                event.accepted = true;
                                            }
                                            Keys.onReturnPressed: event => { selectCurrentPlaylist(); event.accepted = true; }
                                            Keys.onEnterPressed: event => { selectCurrentPlaylist(); event.accepted = true; }
                                            Keys.onPressed: event => {
                                                if (event.key === Qt.Key_J) {
                                                    if (currentIndex < count - 1) currentIndex++;
                                                    event.accepted = true;
                                                } else if (event.key === Qt.Key_K) {
                                                    if (currentIndex > 0) currentIndex--;
                                                    event.accepted = true;
                                                }
                                            }
                                            ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                                            delegate: Rectangle {
                                                width: cliampPlaylistListView.width
                                                height: 40
                                                readonly property bool keyboardSelected: ListView.isCurrentItem && cliampPlaylistListView.activeFocus
                                                color: modelData.isSelected ? "#262638" : (keyboardSelected ? Tokens.highlight : (plHover.containsMouse ? "#1e1e2a" : "#181820"))
                                                radius: Math.min(4, theme.radius)
                                                border.color: (modelData.isSelected || keyboardSelected) ? theme.accent : "#24242e"
                                                border.width: 1

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 8
                                                    anchors.rightMargin: 8
                                                    spacing: 6

                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        Layout.minimumWidth: 0
                                                        spacing: 1

                                                        Text {
                                                            Layout.fillWidth: true
                                                            Layout.minimumWidth: 0
                                                            elide: Text.ElideRight
                                                            textFormat: Text.PlainText
                                                            text: modelData.name
                                                            color: modelData.isSelected ? theme.accent : "#f4f4f6"
                                                            font.pixelSize: 12
                                                            font.bold: true
                                                        }

                                                        Text {
                                                            Layout.fillWidth: true
                                                            Layout.minimumWidth: 0
                                                            elide: Text.ElideRight
                                                            textFormat: Text.PlainText
                                                            text: (modelData.section && modelData.section.length > 0)
                                                                  ? modelData.section
                                                                  : modelData.provider.toUpperCase()
                                                            color: "#767682"
                                                            font.pixelSize: 10
                                                        }
                                                    }

                                                    Rectangle {
                                                        visible: (modelData.trackCount || 0) > 0
                                                        Layout.preferredHeight: 20
                                                        Layout.preferredWidth: plCountText.implicitWidth + 10
                                                        color: modelData.isSelected ? theme.accent : "#22222c"
                                                        radius: 3

                                                        Text {
                                                            id: plCountText
                                                            anchors.centerIn: parent
                                                            textFormat: Text.PlainText
                                                            text: win.fmtInt(modelData.trackCount)
                                                            color: modelData.isSelected ? theme.accentForeground : "#b4b4c0"
                                                            font.pixelSize: 10
                                                            font.bold: true
                                                        }
                                                    }
                                                }

                                                MouseArea {
                                                    id: plHover
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        cliampPlaylistListView.currentIndex = index;
                                                        backend.selectCliampPlaylist(modelData.id, modelData.name, modelData.provider, false);
                                                    }
                                                    onDoubleClicked: backend.cliampLoadPlaylist(modelData.id)
                                                }
                                            }
                                        }
                                    }
                                }

                                // RIGHT PANE: SONGS IN SELECTED PLAYLIST (Virtualized for 600-1000+ songs)
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    color: "#14141a"
                                    radius: Math.min(4, theme.radius)
                                    border.color: "#272730"
                                    border.width: 1

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                spacing: 1

                                                Text {
                                                    Layout.fillWidth: true
                                                    Layout.minimumWidth: 0
                                                    elide: Text.ElideRight
                                                    textFormat: Text.PlainText
                                                    text: backend.selectedCliampPlaylist.length > 0
                                                          ? backend.selectedCliampPlaylist
                                                          : qsTr("Select a playlist")
                                                    color: "#f4f4f6"
                                                    font.pixelSize: 13
                                                    font.bold: true
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    Layout.minimumWidth: 0
                                                    elide: Text.ElideRight
                                                    textFormat: Text.PlainText
                                                    text: backend.cliampLoading
                                                          ? backend.cliampLoadingStatus
                                                          : qsTr("Showing %1 of %2 songs — click any song to play")
                                                                .arg(win.fmtInt(backend.cliampTracks.length))
                                                                .arg(win.fmtInt(backend.cliampTotalTrackCount))
                                                    color: backend.cliampLoading ? theme.accent : "#8e8e98"
                                                    font.pixelSize: 10
                                                }
                                            }

                                            LuField {
                                                id: cliampTrackFilterInput
                                                Layout.fillWidth: true
                                                Layout.maximumWidth: 185
                                                Layout.minimumWidth: 100
                                                placeholderText: qsTr("Search songs / artists...")
                                                text: backend.cliampTrackFilter
                                                font.pixelSize: 12
                                                onTextEdited: backend.cliampTrackFilter = text
                                                function focusTrackList() {
                                                    if (cliampTrackListView.count > 0) {
                                                        if (cliampTrackListView.currentIndex < 0 || cliampTrackListView.currentIndex >= cliampTrackListView.count)
                                                            cliampTrackListView.currentIndex = 0;
                                                        cliampTrackListView.forceActiveFocus();
                                                    }
                                                }
                                                Keys.onUpPressed: event => { cliampPlayerCard.forceActiveFocus(); event.accepted = true; }
                                                Keys.onDownPressed: event => { focusTrackList(); event.accepted = true; }
                                                Keys.onReturnPressed: event => { focusTrackList(); event.accepted = true; }
                                                Keys.onEnterPressed: event => { focusTrackList(); event.accepted = true; }
                                            }

                                            LuButton {
                                                enabled: backend.selectedCliampPlaylistId.length > 0 || backend.selectedCliampPlaylist.length > 0
                                                text: qsTr("Play Playlist")
                                                onClicked: backend.cliampLoadPlaylist(backend.selectedCliampPlaylistId.length > 0 ? backend.selectedCliampPlaylistId : backend.selectedCliampPlaylist)
                                            }
                                        }

                                        Item {
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true

                                            ListView {
                                                id: cliampTrackListView
                                                anchors.fill: parent
                                                clip: true
                                                spacing: 4
                                                model: backend.cliampTracks
                                                currentIndex: 0
                                                keyNavigationEnabled: true
                                                activeFocusOnTab: true
                                                onCountChanged: {
                                                    if (count === 0) currentIndex = -1;
                                                    else if (currentIndex < 0 || currentIndex >= count) currentIndex = 0;
                                                }
                                                function playCurrentTrack() {
                                                    if (currentIndex < 0 || currentIndex >= backend.cliampTracks.length)
                                                        return;
                                                    const t = backend.cliampTracks[currentIndex];
                                                    backend.cliampPlayPlaylistTrack(
                                                        t.rawIndex !== undefined ? t.rawIndex : (t.index - 1),
                                                        t.path,
                                                        t.title,
                                                        t.artist
                                                    );
                                                }
                                                Keys.onUpPressed: event => {
                                                    if (currentIndex > 0)
                                                        currentIndex--;
                                                    else
                                                        cliampPlayerCard.forceActiveFocus();
                                                    event.accepted = true;
                                                }
                                                Keys.onDownPressed: event => {
                                                    if (currentIndex < count - 1)
                                                        currentIndex++;
                                                    event.accepted = true;
                                                }
                                                Keys.onLeftPressed: event => {
                                                    if (cliampPlaylistListView.count > 0) {
                                                        if (cliampPlaylistListView.currentIndex < 0 || cliampPlaylistListView.currentIndex >= cliampPlaylistListView.count)
                                                            cliampPlaylistListView.currentIndex = 0;
                                                        cliampPlaylistListView.forceActiveFocus();
                                                    } else {
                                                        cliampPlaylistFilterInput.forceActiveFocus();
                                                    }
                                                    event.accepted = true;
                                                }
                                                Keys.onReturnPressed: event => { playCurrentTrack(); event.accepted = true; }
                                                Keys.onEnterPressed: event => { playCurrentTrack(); event.accepted = true; }
                                                Keys.onPressed: event => {
                                                    if (event.key === Qt.Key_J) {
                                                        if (currentIndex < count - 1) currentIndex++;
                                                        event.accepted = true;
                                                    } else if (event.key === Qt.Key_K) {
                                                        if (currentIndex > 0) currentIndex--;
                                                        event.accepted = true;
                                                    }
                                                }
                                                ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                                                delegate: Rectangle {
                                                    width: cliampTrackListView.width
                                                    height: 36
                                                    readonly property bool keyboardSelected: ListView.isCurrentItem && cliampTrackListView.activeFocus
                                                    color: modelData.isPlaying ? "#242434" : (keyboardSelected ? Tokens.highlight : (trackHover.containsMouse ? "#1e1e28" : "#181820"))
                                                    radius: Math.min(4, theme.radius)
                                                    border.color: (modelData.isPlaying || keyboardSelected) ? theme.accent : "#24242e"
                                                    border.width: 1

                                                    RowLayout {
                                                        anchors.fill: parent
                                                        anchors.leftMargin: 10
                                                        anchors.rightMargin: 10
                                                        spacing: 8

                                                        Text {
                                                            Layout.preferredWidth: 34
                                                            textFormat: Text.PlainText
                                                            text: modelData.isPlaying ? "▶" : (win.fmtInt(modelData.index) + ".")
                                                            color: modelData.isPlaying ? theme.accent : "#767682"
                                                            font.pixelSize: 11
                                                            font.bold: true
                                                        }

                                                        Text {
                                                            Layout.fillWidth: true
                                                            Layout.minimumWidth: 0
                                                            elide: Text.ElideRight
                                                            textFormat: Text.PlainText
                                                            text: modelData.title
                                                            color: modelData.isPlaying ? theme.accent : "#f4f4f6"
                                                            font.pixelSize: 12
                                                            font.bold: true
                                                        }

                                                        Text {
                                                            Layout.preferredWidth: 155
                                                            Layout.minimumWidth: 0
                                                            elide: Text.ElideRight
                                                            textFormat: Text.PlainText
                                                            text: modelData.artist
                                                            color: "#9a9aa6"
                                                            font.pixelSize: 11
                                                        }

                                                        Rectangle {
                                                            Layout.preferredHeight: 18
                                                            Layout.preferredWidth: srcLabel.implicitWidth + 8
                                                            color: "#22222c"
                                                            radius: 3
                                                            Text {
                                                                id: srcLabel
                                                                anchors.centerIn: parent
                                                                textFormat: Text.PlainText
                                                                text: modelData.source
                                                                color: theme.accent
                                                                font.pixelSize: 9
                                                                font.bold: true
                                                            }
                                                        }

                                                        Text {
                                                            Layout.preferredWidth: 42
                                                            horizontalAlignment: Text.AlignRight
                                                            textFormat: Text.PlainText
                                                            text: modelData.durationLabel
                                                            color: "#8e8e98"
                                                            font.pixelSize: 11
                                                        }
                                                    }

                                                    MouseArea {
                                                        id: trackHover
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: {
                                                            cliampTrackListView.currentIndex = index;
                                                            backend.cliampPlayPlaylistTrack(
                                                                modelData.rawIndex !== undefined ? modelData.rawIndex : (modelData.index - 1),
                                                                modelData.path,
                                                                modelData.title,
                                                                modelData.artist
                                                            );
                                                        }
                                                    }
                                                }
                                            }

                                            Text {
                                                anchors.centerIn: parent
                                                width: parent.width - 32
                                                horizontalAlignment: Text.AlignHCenter
                                                wrapMode: Text.WordWrap
                                                visible: backend.cliampTracks.length === 0
                                                textFormat: Text.PlainText
                                                text: backend.cliampLoading
                                                      ? backend.cliampLoadingStatus
                                                      : qsTr("No tracks shown for \"%1\" — click a playlist on the left to load all of its songs")
                                                            .arg(backend.selectedCliampPlaylist)
                                                color: backend.cliampLoading ? theme.accent : "#767682"
                                                font.pixelSize: 12
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // -----------------------------------------------------------------
                        // SUB-VIEW B: BLANKET AMBIENT SOUNDSCAPE MIXER (14 Channels)
                        // -----------------------------------------------------------------
                        ColumnLayout {
                            visible: backend.activeAudioApp === "blanket"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 8

                            // Blanket Master Control & Preset Deck
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 92
                                color: "#14141a"
                                radius: Math.min(4, theme.radius)
                                border.color: (backend.blanketPlaying && backend.blanketActiveSoundCount > 0) ? theme.accent : "#282834"
                                border.width: 1

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 8

                                    // Master Play/Pause + Master Volume + Reset + Open Blanket GTK
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        LuButton {
                                            primary: backend.blanketPlaying
                                            text: backend.blanketPlaying ? qsTr("Pause Ambient") : qsTr("Play Ambient")
                                            onClicked: backend.blanketTogglePlay()
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("%1 / 14 sounds active").arg(win.fmtInt(backend.blanketActiveSoundCount))
                                            color: backend.blanketActiveSoundCount > 0 ? theme.accent : "#8e8e98"
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Item { Layout.fillWidth: true }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("MASTER %1%").arg(win.fmtInt(backend.blanketMasterVolume))
                                            color: "#b4b4c0"
                                            font.pixelSize: 11
                                            font.bold: true
                                        }

                                        Rectangle {
                                            id: blanketMasterBar
                                            Layout.preferredWidth: 100
                                            Layout.preferredHeight: 10
                                            color: "#22222c"
                                            radius: 5
                                            border.color: "#323240"
                                            border.width: 1

                                            Rectangle {
                                                width: (backend.blanketMasterVolume / 100.0) * parent.width
                                                height: parent.height
                                                radius: 5
                                                color: theme.accent
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: function(mouse) {
                                                    const pct = Math.round(Math.max(0, Math.min(1, mouse.x / blanketMasterBar.width)) * 100);
                                                    backend.blanketSetMasterVolume(pct);
                                                }
                                            }
                                        }

                                        LuButton {
                                            flat: true
                                            text: qsTr("Reset All")
                                            onClicked: backend.blanketResetAll()
                                        }

                                        LuButton {
                                            flat: true
                                            text: qsTr("Open Blanket App")
                                            onClicked: backend.launchBlanketApp()
                                        }
                                    }

                                    // Curated Ambient Presets Row
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("PRESETS:")
                                            color: "#8e8e98"
                                            font.pixelSize: 11
                                            font.bold: true
                                        }

                                        Repeater {
                                            model: backend.blanketPresets
                                            delegate: Rectangle {
                                                Layout.preferredHeight: 26
                                                Layout.preferredWidth: presetPillLabel.implicitWidth + 16
                                                color: backend.blanketActivePreset === modelData.id ? theme.accent : "#1e1e28"
                                                radius: Math.min(4, theme.radius)
                                                border.color: backend.blanketActivePreset === modelData.id ? theme.accent : "#2c2c38"
                                                border.width: 1

                                                Text {
                                                    id: presetPillLabel
                                                    anchors.centerIn: parent
                                                    textFormat: Text.PlainText
                                                    text: modelData.title
                                                    color: backend.blanketActivePreset === modelData.id ? theme.accentForeground : "#d4d4dc"
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: backend.blanketApplyPreset(modelData.id)
                                                }
                                            }
                                        }

                                        Item { Layout.fillWidth: true }
                                    }
                                }
                            }

                            // 14 Blanket Sound Channels List
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                color: "#14141a"
                                radius: Math.min(4, theme.radius)
                                border.color: "#272730"
                                border.width: 1

                                GridView {
                                    id: blanketSoundListView
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    clip: true
                                    readonly property int cols: width >= 640 ? 2 : 1
                                    cellWidth: Math.floor(width / cols)
                                    cellHeight: 42
                                    model: backend.blanketSounds
                                    ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                                    property real lastScrollY: 0
                                    property bool restoringScroll: false

                                    function captureScroll() {
                                        lastScrollY = contentY;
                                    }

                                    onContentYChanged: {
                                        if (!restoringScroll && (moving || flicking || dragging)) {
                                            lastScrollY = contentY;
                                        }
                                    }

                                    onModelChanged: {
                                        const target = Math.min(lastScrollY, Math.max(0, contentHeight - height));
                                        if (target > 0) {
                                            restoringScroll = true;
                                            Qt.callLater(function() {
                                                const maxY = Math.max(0, blanketSoundListView.contentHeight - blanketSoundListView.height);
                                                blanketSoundListView.contentY = Math.min(blanketSoundListView.lastScrollY, maxY);
                                                blanketSoundListView.restoringScroll = false;
                                            });
                                        }
                                    }

                                    delegate: Item {
                                        width: blanketSoundListView.cellWidth
                                        height: blanketSoundListView.cellHeight

                                        Rectangle {
                                            anchors.fill: parent
                                            anchors.margins: 3
                                            color: modelData.active ? Tokens.raised : Tokens.surface
                                            radius: Tokens.r
                                            border.color: modelData.active ? Tokens.accent : Tokens.border
                                            border.width: 1

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                spacing: 10

                                                // Toggle Mute/Unmute Pill
                                                Rectangle {
                                                    Layout.preferredWidth: 24
                                                    Layout.preferredHeight: 24
                                                    radius: 12
                                                    color: modelData.active ? Tokens.accent : Tokens.canvas
                                                    border.color: modelData.active ? Tokens.accent : Tokens.border
                                                    border.width: 1

                                                    LuIcon {
                                                        anchors.centerIn: parent
                                                        name: modelData.icon
                                                        size: 13
                                                        color: modelData.active ? Tokens.onAccent : Tokens.textSecondary
                                                    }

                                                    MouseArea {
                                                        anchors.fill: parent
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: {
                                                            blanketSoundListView.captureScroll();
                                                            backend.blanketToggleSound(modelData.id);
                                                        }
                                                    }
                                                }

                                                // Sound Title
                                                Text {
                                                    Layout.preferredWidth: 98
                                                    elide: Text.ElideRight
                                                    textFormat: Text.PlainText
                                                    text: modelData.title
                                                    color: modelData.active ? Tokens.text : Tokens.textSecondary
                                                    font.pixelSize: 12
                                                    font.weight: modelData.active ? Font.DemiBold : Font.Normal

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        blanketSoundListView.captureScroll();
                                                        backend.blanketToggleSound(modelData.id);
                                                    }
                                                }
                                            }

                                            // Category Badge
                                            Rectangle {
                                                Layout.preferredHeight: 20
                                                Layout.preferredWidth: 64
                                                color: "#22222c"
                                                radius: 3

                                                Text {
                                                    anchors.centerIn: parent
                                                    textFormat: Text.PlainText
                                                    text: modelData.category.toUpperCase()
                                                    color: "#8e8e98"
                                                    font.pixelSize: 9
                                                    font.bold: true
                                                }
                                            }

                                            // -10% Step Button
                                            Rectangle {
                                                Layout.preferredWidth: 26
                                                Layout.preferredHeight: 22
                                                color: "#22222c"
                                                radius: 3
                                                border.color: "#323240"
                                                border.width: 1
                                                Text {
                                                    anchors.centerIn: parent
                                                    textFormat: Text.PlainText
                                                    text: "−"
                                                    color: "#d4d4dc"
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                }
                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        blanketSoundListView.captureScroll();
                                                        backend.blanketSetSoundVolume(modelData.id, modelData.volume - 10);
                                                    }
                                                }
                                            }

                                            // Interactive Sound Volume Slider Bar (0-100%)
                                            Rectangle {
                                                id: soundVolBar
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 10
                                                color: "#22222c"
                                                radius: 5
                                                border.color: "#323240"
                                                border.width: 1

                                                Rectangle {
                                                    width: (modelData.volume / 100.0) * parent.width
                                                    height: parent.height
                                                    radius: 5
                                                    color: modelData.active ? theme.accent : "#585864"
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onPressed: function(mouse) {
                                                        blanketSoundListView.captureScroll();
                                                        const pct = Math.round(Math.max(0, Math.min(1, mouse.x / soundVolBar.width)) * 100);
                                                        backend.blanketSetSoundVolume(modelData.id, pct);
                                                    }
                                                    onPositionChanged: function(mouse) {
                                                        if (pressed) {
                                                            blanketSoundListView.captureScroll();
                                                            const pct = Math.round(Math.max(0, Math.min(1, mouse.x / soundVolBar.width)) * 100);
                                                            backend.blanketSetSoundVolume(modelData.id, pct);
                                                        }
                                                    }
                                                }
                                            }

                                            // +10% Step Button
                                            Rectangle {
                                                Layout.preferredWidth: 26
                                                Layout.preferredHeight: 22
                                                color: "#22222c"
                                                radius: 3
                                                border.color: "#323240"
                                                border.width: 1
                                                Text {
                                                    anchors.centerIn: parent
                                                    textFormat: Text.PlainText
                                                    text: "+"
                                                    color: "#d4d4dc"
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                }
                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        blanketSoundListView.captureScroll();
                                                        backend.blanketSetSoundVolume(modelData.id, modelData.volume + 10);
                                                    }
                                                }
                                            }

                                            // Volume Readout
                                            Text {
                                                Layout.preferredWidth: 42
                                                horizontalAlignment: Text.AlignRight
                                                textFormat: Text.PlainText
                                                text: modelData.active ? (win.fmtInt(modelData.volume) + "%") : qsTr("OFF")
                                                color: modelData.active ? theme.accent : "#686874"
                                                font.pixelSize: 12
                                                font.bold: true
                                            }
                                        }
                                    }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Phase 2: Main Quest Arcs & System Director Overlay (M)
        FocusScope {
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

        // 1-Key Focus Rating Prompt (shown only when tracked time > 1.5x estimate)
        FocusScope {
            anchors.fill: parent
            visible: win.focusPromptTaskId > 0
            focus: visible
            onVisibleChanged: if (visible) forceActiveFocus()

            Rectangle {
                anchors.fill: parent
                color: Tokens.backdrop
            }

            MouseArea {
                anchors.fill: parent
                onClicked: win.focusPromptTaskId = -1
            }

            Rectangle {
                width: Math.min(600, parent.width - 36)
                height: Math.min(focusPromptLayout.implicitHeight + 48, parent.height - 32)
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
                    id: focusPromptLayout
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 14

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: qsTr("Dhyana Focus Check — Tracked time exceeded 1.5× estimate")
                        color: "#f4f4f6"
                        font.pixelSize: 17
                        font.bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: qsTr("How focused was this session? Effective time scales your XP and future time suggestions:")
                        color: "#b4b4c0"
                        font.pixelSize: 13
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        LuButton {
                            Layout.fillWidth: true
                            primary: true
                            text: qsTr("[1] Focused (0% waste)")
                            onClicked: {
                                const tid = win.focusPromptTaskId;
                                win.focusPromptTaskId = -1;
                                backend.completeTaskWithFocus(tid, "tracked", 0);
                            }
                        }

                        LuButton {
                            Layout.fillWidth: true
                            text: qsTr("[2] Mixed (25% waste)")
                            onClicked: {
                                const tid = win.focusPromptTaskId;
                                win.focusPromptTaskId = -1;
                                backend.completeTaskWithFocus(tid, "waste_pct", 25);
                            }
                        }

                        LuButton {
                            Layout.fillWidth: true
                            text: qsTr("[3] Drifted (50% waste)")
                            onClicked: {
                                const tid = win.focusPromptTaskId;
                                win.focusPromptTaskId = -1;
                                backend.completeTaskWithFocus(tid, "waste_pct", 50);
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            color: "#16161a"
                            radius: Math.min(4, theme.radius)
                            border.color: customMinutesInput.activeFocus ? theme.accent : "#272730"
                            border.width: 1

                            TextInput {
                                id: customMinutesInput
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                verticalAlignment: TextInput.AlignVCenter
                                color: "#f4f4f6"
                                font.pixelSize: 13
                                clip: true

                                Keys.onReturnPressed: {
                                    const mins = parseInt(customMinutesInput.text.trim(), 10);
                                    if (mins > 0 && win.focusPromptTaskId > 0) {
                                        const tid = win.focusPromptTaskId;
                                        win.focusPromptTaskId = -1;
                                        customMinutesInput.focus = false;
                                        backend.completeTaskWithFocus(tid, "manual", mins);
                                    }
                                }
                            }

                            Text {
                                anchors.left: parent.left
                                anchors.leftMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                visible: customMinutesInput.text.length === 0
                                textFormat: Text.PlainText
                                text: qsTr("Or type effective minutes (e.g. 40) and press Enter...")
                                color: "#6c6c7a"
                                font.pixelSize: 13
                            }
                        }

                        LuButton {
                            text: qsTr("Cancel")
                            onClicked: win.focusPromptTaskId = -1
                        }
                    }
                }
            }
        }

        // Phase 3: Weekly Review, Rank-Up Gate Trials & Skill Mastery Perks Overlay (W)
        FocusScope {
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

        // Keyboard Shortcuts & Syntax Help Overlay
        FocusScope {
            anchors.fill: parent
            visible: win.helpVisible
            focus: visible
            onVisibleChanged: if (visible) forceActiveFocus()

            Rectangle {
                anchors.fill: parent
                color: Tokens.backdrop
            }

            MouseArea {
                anchors.fill: parent
                onClicked: win.helpVisible = false
            }

            Rectangle {
                width: Math.min(760, parent.width - 32)
                height: Math.min(620, parent.height - 28)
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
                    id: helpLayout
                    property string activeTab: "shortcuts"
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: helpLayout.activeTab === "glossary"
                                  ? qsTr("Vidyapith Glossary")
                                  : (helpLayout.activeTab === "settings" ? qsTr("Settings — World & Theme") : qsTr("Keyboard Shortcuts & Quest Syntax"))
                            color: Tokens.text
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }

                        LuGhostButton {
                            text: qsTr("Replay Intro")
                            onClicked: win.startWalkthrough()
                        }

                        LuGhostButton {
                            text: qsTr("Close")
                            onClicked: win.helpVisible = false
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        LuButton {
                            primary: helpLayout.activeTab === "shortcuts"
                            text: qsTr("Shortcuts & Syntax")
                            onClicked: helpLayout.activeTab = "shortcuts"
                        }
                        LuButton {
                            primary: helpLayout.activeTab === "glossary"
                            text: qsTr("Glossary")
                            onClicked: helpLayout.activeTab = "glossary"
                        }
                        LuButton {
                            primary: helpLayout.activeTab === "settings"
                            text: qsTr("Settings")
                            onClicked: helpLayout.activeTab = "settings"
                        }
                    }

                    // TAB 1: SHORTCUTS & SYNTAX
                    Flickable {
                        visible: helpLayout.activeTab === "shortcuts"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentHeight: shortcutsCol.implicitHeight
                        clip: true
                        ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                        ColumnLayout {
                            id: shortcutsCol
                            width: parent.width
                            spacing: 12

                            Repeater {
                                model: [
                                    {
                                        section: qsTr("QUESTS & NAVIGATION"),
                                        rows: [
                                            { key: "A  /  /",        desc: qsTr("Focus new quest input") },
                                            { key: "Tab",           desc: qsTr("Autocomplete or cycle @school, !difficulty, ~time, ^deadline, #skill, &arc") },
                                            { key: "Up / Down / J / K", desc: qsTr("Select previous or next quest") },
                                            { key: "Space  /  C",   desc: qsTr("Complete selected quest") },
                                            { key: "B",             desc: qsTr("Bank partial XP from tracked Dhyana time") },
                                            { key: "D  /  Delete",  desc: qsTr("Delete selected quest") },
                                            { key: "Ctrl+Z  /  U",  desc: qsTr("Undo last completed quest") }
                                        ]
                                    },
                                    {
                                        section: qsTr("FOCUS & AUDIO"),
                                        rows: [
                                            { key: "Enter",         desc: qsTr("Start Dhyana focus timer on selected quest") },
                                            { key: "P",             desc: qsTr("Pause or resume active Dhyana timer") },
                                            { key: "F",             desc: qsTr("Open Dhyana timer & Lekha ledger") },
                                            { key: "S",             desc: qsTr("Open Nada (Cliamp music & Blanket ambient)") },
                                            { key: "[  /  ]  /  Space", desc: qsTr("In Nada: previous, next, play/pause") },
                                            { key: "Z  /  R  /  /", desc: qsTr("In Nada: shuffle, repeat, search songs") }
                                        ]
                                    },
                                    {
                                        section: qsTr("SYSTEM, REVIEWS & WINDOW"),
                                        rows: [
                                            { key: "M",             desc: qsTr("Open Adhyayas (Main Arcs) & Margdarshak") },
                                            { key: "Y  /  N",       desc: qsTr("Accept (Y) or dismiss (N) Margdarshak offer") },
                                            { key: "W",             desc: qsTr("Open Samiksha (Review), Dvara (Trials), Puraskara (Perks)") },
                                            { key: "I",             desc: qsTr("Open Status & Kala (Skills) drawer") },
                                            { key: "Shift+R",       desc: qsTr("Toggle today as Khali (Rest Day) in Laya") },
                                            { key: "R  /  ?  /  Q", desc: qsTr("Refresh (R), Help (?), Quit (Q)") }
                                        ]
                                    }
                                ]

                                delegate: ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Text {
                                        textFormat: Text.PlainText
                                        text: modelData.section
                                        color: Tokens.textMuted
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                        font.letterSpacing: 0.9
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: sectionRows.implicitHeight
                                        color: Tokens.surface
                                        radius: Tokens.r
                                        border.color: Tokens.border
                                        border.width: 1
                                        clip: true

                                        ColumnLayout {
                                            id: sectionRows
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            spacing: 0

                                            Repeater {
                                                model: modelData.rows
                                                delegate: ColumnLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 0

                                                    Rectangle {
                                                        visible: index > 0
                                                        Layout.fillWidth: true
                                                        Layout.preferredHeight: 1
                                                        color: Tokens.border
                                                    }

                                                    RowLayout {
                                                        Layout.fillWidth: true
                                                        Layout.margins: 8
                                                        spacing: 12

                                                        LuChip {
                                                            Layout.preferredWidth: 148
                                                            text: modelData.key
                                                            mono: true
                                                            textColor: Tokens.accent
                                                        }

                                                        Text {
                                                            Layout.fillWidth: true
                                                            wrapMode: Text.WordWrap
                                                            textFormat: Text.PlainText
                                                            text: modelData.desc
                                                            color: Tokens.textSecondary
                                                            font.pixelSize: 12
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("QUEST SYNTAX")
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: syntaxRows.implicitHeight
                                color: Tokens.surface
                                radius: Tokens.r
                                border.color: Tokens.border
                                border.width: 1

                                ColumnLayout {
                                    id: syntaxRows
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    spacing: 0

                                    Repeater {
                                        model: [
                                            { tok: "@school",     desc: qsTr("@hetu (@academics), @shilpa (@work), @chikitsa (@health), @vyavahara (@personal), @adhyatma (@selfgrowth)") },
                                            { tok: "!difficulty", desc: qsTr("!easy (15 XP), !med (35 XP), !hard (75 XP), !epic (150 XP)") },
                                            { tok: "~time",       desc: qsTr("~15m, ~30m, ~45m, ~1h, ~90m") },
                                            { tok: "^deadline",   desc: qsTr("^today, ^tomorrow, ^fri, ^3d, ^1w") },
                                            { tok: "#skill &arc", desc: qsTr("#skill levels a Kala; &arc links to a Main Adhyaya") }
                                        ]
                                        delegate: ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 0

                                            Rectangle {
                                                visible: index > 0
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 1
                                                color: Tokens.border
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                Layout.margins: 8
                                                spacing: 12

                                                LuChip {
                                                    Layout.preferredWidth: 148
                                                    text: modelData.tok
                                                    mono: true
                                                    textColor: Tokens.accent
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    wrapMode: Text.WordWrap
                                                    textFormat: Text.PlainText
                                                    text: modelData.desc
                                                    color: Tokens.textSecondary
                                                    font.pixelSize: 12
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // TAB 2: VIDYAPITH GLOSSARY
                    Flickable {
                        visible: helpLayout.activeTab === "glossary"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentHeight: glossaryCol.implicitHeight
                        clip: true
                        ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                        ColumnLayout {
                            id: glossaryCol
                            width: parent.width
                            spacing: 12

                            Repeater {
                                model: Lore.glossaryGroups
                                delegate: ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Text {
                                        textFormat: Text.PlainText
                                        text: modelData.group.toUpperCase()
                                        color: Tokens.textMuted
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                        font.letterSpacing: 0.9
                                    }

                                    Repeater {
                                        model: modelData.items
                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: glossRow.implicitHeight + 12
                                            color: Tokens.surface
                                            radius: Tokens.r

                                            RowLayout {
                                                id: glossRow
                                                anchors.left: parent.left
                                                anchors.right: parent.right
                                                anchors.verticalCenter: parent.verticalCenter
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                spacing: 10

                                                Text {
                                                    Layout.preferredWidth: 165
                                                    wrapMode: Text.WordWrap
                                                    textFormat: Text.PlainText
                                                    text: modelData.term
                                                    color: Tokens.accent
                                                    font.family: Tokens.monoFont
                                                    font.pixelSize: 12
                                                }

                                                Text {
                                                    Layout.preferredWidth: 100
                                                    wrapMode: Text.WordWrap
                                                    textFormat: Text.PlainText
                                                    text: modelData.plain
                                                    color: Tokens.text
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    wrapMode: Text.WordWrap
                                                    textFormat: Text.PlainText
                                                    text: modelData.meaning
                                                    color: Tokens.textSecondary
                                                    font.pixelSize: 12
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: qsTr("About the Vidyapith: Nalanda/Vikramashila gate exams, the classical pancavidya, ghati/muhurta time units, and Rupak tala (3+2+2) are historical; the rank ladder order and Vidyapith name are LevelUp's own synthesis.")
                                color: Tokens.textMuted
                                font.pixelSize: 11
                            }
                        }
                    }

                    // TAB 3: SETTINGS (LORE & THEME PRESETS)
                    Flickable {
                        visible: helpLayout.activeTab === "settings"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentHeight: settingsCol.implicitHeight
                        clip: true
                        ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                        ColumnLayout {
                            id: settingsCol
                            width: parent.width
                            spacing: 14

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("VOCABULARY INTENSITY")
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            RowLayout {
                                spacing: 8
                                LuButton {
                                    primary: backend.loreLevel === "full"
                                    text: qsTr("Full (Vidyapith)")
                                    onClicked: backend.loreLevel = "full"
                                }
                                LuButton {
                                    primary: backend.loreLevel === "light"
                                    text: qsTr("Light (Minimal)")
                                    onClicked: backend.loreLevel = "light"
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: backend.loreLevel === "full"
                                      ? qsTr("Full uses Vidyapith terms across the whole interface (Karya, Anubhava, Adhyaya, Margdarshak, Schools).")
                                      : qsTr("Light keeps rank titles, Dhyana, Laya/Khali, and ghati/muhurta while using plain English elsewhere.")
                                color: Tokens.textSecondary
                                font.pixelSize: 12
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("COLOR PRESET")
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 8

                                Repeater {
                                    model: [
                                        { id: "omarchy", label: "Follow Omarchy", unlockKey: "pigment.omarchy", gateHint: "" },
                                        { id: "nila",    label: "Nila (Indigo)",  unlockKey: "pigment.nila",    gateHint: "" },
                                        { id: "kajal",   label: "Kajal (Mono)",   unlockKey: "pigment.kajal",   gateHint: "Rank D" },
                                        { id: "hari",    label: "Hari (Earth)",   unlockKey: "pigment.hari",    gateHint: "Rank C" },
                                        { id: "diya",    label: "Diya (Warm)",    unlockKey: "pigment.diya",    gateHint: "Rank B" }
                                    ]
                                    delegate: LuButton {
                                        readonly property bool unlocked: Unlocks.has(modelData.unlockKey)
                                        enabled: unlocked
                                        opacity: unlocked ? 1.0 : 0.45
                                        primary: backend.themePreset === modelData.id
                                        text: unlocked ? modelData.label : qsTr("%1 (%2)").arg(modelData.label).arg(modelData.gateHint)
                                        onClicked: if (unlocked) backend.themePreset = modelData.id
                                    }
                                }
                            }

                            LuButton {
                                visible: backend.themePreset !== "omarchy"
                                primary: backend.accentFollowsOmarchy
                                text: backend.accentFollowsOmarchy ? qsTr("Accent: Follow Omarchy (ON)") : qsTr("Accent: Preset Default (OFF)")
                                onClicked: backend.accentFollowsOmarchy = !backend.accentFollowsOmarchy
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("SANDBOX")
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            LuButton {
                                primary: backend.sandboxMode
                                text: backend.sandboxMode ? qsTr("Open all gates: ON (tools & pigments)") : qsTr("Open all gates: OFF")
                                onClicked: backend.sandboxMode = !backend.sandboxMode
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("%1 (%2/%3) & %4 (%5/%6)")
                                    .arg(Lore.t("branches").toUpperCase())
                                    .arg(backend.shakhas.length).arg(backend.shakhaSlotLimit)
                                    .arg(Lore.t("routines").toUpperCase())
                                    .arg(backend.routines.length).arg(backend.dinacharyaSlotLimit)
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                enabled: backend.shakhaSlotLimit > 0
                                opacity: enabled ? 1.0 : 0.5
                                property int selectedCatId: 4

                                LuField {
                                    id: shakhaNameInput
                                    Layout.fillWidth: true
                                    placeholderText: backend.shakhaSlotLimit > 0 ? qsTr("New @branch (e.g. guitar)") : qsTr("Unlocks at Rank D")
                                }
                                LuGhostButton {
                                    readonly property var catLabels: ["", "Academics", "Work", "Health", "Personal", "Self-Growth"]
                                    text: catLabels[parent.selectedCatId]
                                    onClicked: parent.selectedCatId = (parent.selectedCatId % 5) + 1
                                }
                                LuButton {
                                    text: qsTr("Add")
                                    onClicked: {
                                        if (backend.addShakha(shakhaNameInput.text, parent.selectedCatId))
                                            shakhaNameInput.text = "";
                                    }
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                visible: backend.shakhas.length > 0
                                Repeater {
                                    model: backend.shakhas
                                    delegate: LuButton {
                                        text: "@" + modelData.name + " (" + modelData.categoryName + ") ×"
                                        onClicked: backend.deleteShakha(modelData.id)
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                enabled: backend.dinacharyaSlotLimit > 0
                                opacity: enabled ? 1.0 : 0.5
                                property string schedType: "daily"

                                LuField {
                                    id: routineTitleInput
                                    Layout.fillWidth: true
                                    placeholderText: backend.dinacharyaSlotLimit > 0 ? qsTr("New routine title...") : qsTr("Unlocks at Rank C")
                                }
                                LuGhostButton {
                                    text: parent.schedType === "daily" ? qsTr("Daily") : qsTr("Weekdays")
                                    onClicked: parent.schedType = (parent.schedType === "daily" ? "weekdays" : "daily")
                                }
                                LuButton {
                                    text: qsTr("Add")
                                    onClicked: {
                                        if (backend.addRoutine(routineTitleInput.text, parent.schedType, 4))
                                            routineTitleInput.text = "";
                                    }
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6
                                visible: backend.routines.length > 0
                                Repeater {
                                    model: backend.routines
                                    delegate: LuButton {
                                        text: modelData.title + " [" + modelData.scheduleType + "] ×"
                                        onClicked: backend.deleteRoutine(modelData.id)
                                    }
                                }
                            }

                            Text {
                                textFormat: Text.PlainText
                                text: qsTr("MOTION & SOUND")
                                color: Tokens.textMuted
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                font.letterSpacing: 0.9
                            }

                            RowLayout {
                                spacing: 8
                                LuButton {
                                    primary: backend.reduceMotion
                                    text: backend.reduceMotion ? qsTr("Reduce Motion: ON") : qsTr("Reduce Motion: OFF")
                                    onClicked: backend.reduceMotion = !backend.reduceMotion
                                }
                                LuButton {
                                    primary: backend.completionSoundEnabled
                                    text: backend.completionSoundEnabled ? qsTr("Tanpura Pluck: ON") : qsTr("Tanpura Pluck: OFF")
                                    onClicked: backend.completionSoundEnabled = !backend.completionSoundEnabled
                                }
                                LuButton {
                                    readonly property bool mounaOpen: Unlocks.has("mouna")
                                    enabled: mounaOpen
                                    opacity: mounaOpen ? 1.0 : 0.45
                                    primary: backend.mounaEnabled
                                    text: mounaOpen
                                        ? (backend.mounaEnabled ? qsTr("%1: ON").arg(Lore.t("quiet_mode")) : qsTr("%1: OFF").arg(Lore.t("quiet_mode")))
                                        : qsTr("%1 (Rank S)").arg(Lore.t("quiet_mode"))
                                    onClicked: if (mounaOpen) backend.mounaEnabled = !backend.mounaEnabled
                                }
                                LuButton {
                                    primary: backend.notificationsEnabled
                                    text: backend.notificationsEnabled ? qsTr("Desktop Notifs: ON") : qsTr("Desktop Notifs: OFF")
                                    onClicked: backend.notificationsEnabled = !backend.notificationsEnabled
                                }
                            }
                        }
                    }
                }
            }
        }

        // Status Drawer Overlay (I) — Attributes & Skills for narrow viewports
        FocusScope {
            anchors.fill: parent
            visible: win.statusDrawerVisible
            focus: visible
            onVisibleChanged: if (visible) forceActiveFocus()

            Rectangle {
                anchors.fill: parent
                color: Tokens.backdrop
            }

            MouseArea {
                anchors.fill: parent
                onClicked: win.statusDrawerVisible = false
            }

            Rectangle {
                width: Math.min(560, parent.width - 32)
                height: Math.min(600, parent.height - 32)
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
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: qsTr("Level %1 · %2 (%3)").arg(win.fmtInt(backend.level)).arg(Lore.rankTitle(backend.rank)).arg(backend.rank)
                            color: Tokens.text
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }
                        LuGhostButton {
                            text: qsTr("Close")
                            onClicked: win.statusDrawerVisible = false
                        }
                    }

                    LuProgressBar {
                        Layout.fillWidth: true
                        value: backend.xpPercentage / 100.0
                    }

                    Text {
                        textFormat: Text.PlainText
                        text: qsTr("ATTRIBUTES")
                        color: Tokens.textMuted
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        font.letterSpacing: 0.9
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: backend.attributes
                            delegate: RowLayout {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 22
                                spacing: 8
                                Text {
                                    textFormat: Text.PlainText
                                    text: Lore.attrName(modelData.name)
                                    color: Tokens.textSecondary
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignRight
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: modelData.value > 0 ? (modelData.effect || "") : ""
                                    color: Tokens.textMuted
                                    font.pixelSize: 11
                                }
                                Text {
                                    Layout.minimumWidth: 22
                                    horizontalAlignment: Text.AlignRight
                                    textFormat: Text.PlainText
                                    text: win.fmtInt(modelData.value)
                                    color: modelData.value > 0 ? Tokens.accent : Tokens.textMuted
                                    font.family: Tokens.monoFont
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                            }
                        }
                    }

                    Text {
                        textFormat: Text.PlainText
                        text: Lore.t("skills").toUpperCase()
                        color: Tokens.textMuted
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        font.letterSpacing: 0.9
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        model: backend.skills
                        ScrollBar.vertical: LuScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            width: ListView.view.width
                            height: 30
                            color: Tokens.surface
                            radius: Tokens.r
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8
                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: "#" + modelData.name + (modelData.isRusty ? (" [" + Lore.t("rusty").toUpperCase() + "]") : "")
                                    color: modelData.isRusty ? Tokens.rajas : Tokens.textSecondary
                                    font.pixelSize: 12
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("Lv.%1").arg(win.fmtInt(modelData.level))
                                    color: Tokens.textMuted
                                    font.family: Tokens.monoFont
                                    font.pixelSize: 11
                                }
                                LuGhostButton {
                                    implicitHeight: 20
                                    implicitWidth: 20
                                    leftPadding: 0
                                    rightPadding: 0
                                    text: "×"
                                    onClicked: backend.deleteSkill(modelData.id)
                                }
                            }
                        }

                        Text {
                            anchors.centerIn: parent
                            visible: backend.skills.length === 0
                            textFormat: Text.PlainText
                            text: qsTr("Tag quests with #skill to level skills")
                            color: Tokens.textMuted
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }

        // Morning Check-in Overlay (G)
        FocusScope {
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

        // Margdarshak Interactive Spotlight Walkthrough
        FocusScope {
            id: walkthroughOverlay
            objectName: "walkthroughOverlay"
            anchors.fill: parent
            visible: win.walkthroughVisible
            focus: visible
            onVisibleChanged: if (visible) forceActiveFocus()

            readonly property var steps: [
                {
                    title: qsTr("MARGDARSHAK (GUIDE)"),
                    body: qsTr("I am your Margdarshak (guide). Welcome to the city of Vidyapith. You enter as a Jijnasu (inquirer) — Rank E."),
                    hint: qsTr("Press Enter to begin  ·  Esc to skip"),
                    target: null
                },
                {
                    title: qsTr("KARYA (QUEST) INPUT  ·  PRESS / OR A"),
                    body: qsTr("Press / or A to focus this bar and add a Karya (quest). Syntax: Title @school !difficulty ~time ^deadline #skill &arc. Press Tab to autocomplete."),
                    hint: qsTr("Press / or A (or Enter) to continue"),
                    target: quickAddBar
                },
                {
                    title: qsTr("ADHYAYAS (CHAPTERS)  ·  PRESS M"),
                    body: qsTr("Press M to open Adhyayas (chapters) for multi-week goals and linked Karya (quests)."),
                    hint: qsTr("Press M (or Enter) to continue"),
                    target: headerArcsBtn
                },
                {
                    title: qsTr("DHYANA (FOCUS) & LEKHA (RECORD)  ·  PRESS F"),
                    body: qsTr("Press F to open Dhyana (sustained focus) with Ghati (24m), Muhurta (48m), Endless presets, and your Lekha (time record). Press P anytime to pause or resume."),
                    hint: qsTr("Press F or P (or Enter) to continue"),
                    target: headerDhyanaBtn
                },
                {
                    title: qsTr("SAMIKSHA (REVIEW) & KALA (SKILLS)  ·  PRESS W / I"),
                    body: qsTr("Press W for Samiksha (weekly review), Dvara (rank gate trials), and Puraskara (skill perks). Press I to open your Status and Kala (skills) drawer."),
                    hint: qsTr("Press W or I (or Enter) to continue"),
                    target: headerReviewBtn
                },
                {
                    title: qsTr("UPADESHA (COUNSEL)  ·  PRESS Y / N"),
                    body: qsTr("Here your Margdarshak (guide) offers Upadesha (counsel) based on your Guna (energy state). Press Y to accept an offer, or N to dismiss it."),
                    hint: qsTr("Press Y or N (or Enter) to continue"),
                    target: directorStripCard
                },
                {
                    title: qsTr("NADA (AUDIO) & LAYA (RHYTHM)  ·  PRESS S"),
                    body: qsTr("Press S to open Nada (music & ambient soundscapes). Press Shift+R to mark a Khali (rest beat) in your 7-day Laya (rhythm)."),
                    hint: qsTr("Press S (or Enter) to continue"),
                    target: headerNadaBtn
                },
                {
                    title: qsTr("THE PATH TO SIDDHA (RANK S)"),
                    body: qsTr("Your Margdarshak (guide) keeps watch over your Lekha (record), Laya (rhythm), and Dvara (gate trials) so you can advance step by step until you reach Rank S — Siddha (accomplished)."),
                    hint: qsTr("Press Enter to enter Vidyapith"),
                    target: null
                }
            ]

            readonly property var currentStepObj: steps[Math.max(0, Math.min(steps.length - 1, win.walkthroughStep))]
            readonly property var spotItem: (currentStepObj.target && currentStepObj.target.visible) ? currentStepObj.target : null
            readonly property rect spotRect: {
                void win.width; void win.height; void win.walkthroughStep;
                if (!spotItem) return Qt.rect(0, 0, 0, 0);
                const pt = spotItem.mapToItem(walkthroughOverlay, 0, 0);
                return Qt.rect(pt.x, pt.y, spotItem.width, spotItem.height);
            }
            readonly property bool hasSpot: spotItem !== null && spotRect.width > 0 && spotRect.height > 0

            Keys.onPressed: event => {
                if (event.key === Qt.Key_Escape) {
                    win.finishWalkthrough();
                    event.accepted = true;
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Right || event.key === Qt.Key_Space) {
                    win.advanceWalkthrough();
                    event.accepted = true;
                } else if (event.key === Qt.Key_Left) {
                    if (win.walkthroughStep > 0) win.walkthroughStep--;
                    event.accepted = true;
                } else if (win.walkthroughStep === 1 && (event.key === Qt.Key_Slash || event.key === Qt.Key_A)) {
                    win.advanceWalkthrough();
                    event.accepted = true;
                } else if (win.walkthroughStep === 2 && event.key === Qt.Key_M) {
                    win.advanceWalkthrough();
                    event.accepted = true;
                } else if (win.walkthroughStep === 3 && (event.key === Qt.Key_F || event.key === Qt.Key_P)) {
                    win.advanceWalkthrough();
                    event.accepted = true;
                } else if (win.walkthroughStep === 4 && (event.key === Qt.Key_W || event.key === Qt.Key_I)) {
                    win.advanceWalkthrough();
                    event.accepted = true;
                } else if (win.walkthroughStep === 5 && (event.key === Qt.Key_Y || event.key === Qt.Key_N)) {
                    win.advanceWalkthrough();
                    event.accepted = true;
                } else if (win.walkthroughStep === 6 && event.key === Qt.Key_S) {
                    win.advanceWalkthrough();
                    event.accepted = true;
                }
            }

            // Full backdrop when no spotlight target
            Rectangle {
                anchors.fill: parent
                visible: !walkthroughOverlay.hasSpot
                color: Tokens.backdrop
            }

            // 4-slice spotlight dim when a target is active
            Rectangle {
                visible: walkthroughOverlay.hasSpot
                x: 0; y: 0
                width: parent.width
                height: Math.max(0, walkthroughOverlay.spotRect.y - 4)
                color: Tokens.backdrop
            }
            Rectangle {
                visible: walkthroughOverlay.hasSpot
                x: 0
                y: walkthroughOverlay.spotRect.y + walkthroughOverlay.spotRect.height + 4
                width: parent.width
                height: Math.max(0, parent.height - y)
                color: Tokens.backdrop
            }
            Rectangle {
                visible: walkthroughOverlay.hasSpot
                x: 0
                y: Math.max(0, walkthroughOverlay.spotRect.y - 4)
                width: Math.max(0, walkthroughOverlay.spotRect.x - 4)
                height: walkthroughOverlay.spotRect.height + 8
                color: Tokens.backdrop
            }
            Rectangle {
                visible: walkthroughOverlay.hasSpot
                x: walkthroughOverlay.spotRect.x + walkthroughOverlay.spotRect.width + 4
                y: Math.max(0, walkthroughOverlay.spotRect.y - 4)
                width: Math.max(0, parent.width - x)
                height: walkthroughOverlay.spotRect.height + 8
                color: Tokens.backdrop
            }

            // Accented focus outline around spotlighted control
            Rectangle {
                visible: walkthroughOverlay.hasSpot
                x: walkthroughOverlay.spotRect.x - 4
                y: walkthroughOverlay.spotRect.y - 4
                width: walkthroughOverlay.spotRect.width + 8
                height: walkthroughOverlay.spotRect.height + 8
                color: "transparent"
                radius: Tokens.r + 2
                border.color: Tokens.accent
                border.width: 2
            }

            MouseArea {
                anchors.fill: parent
            }

            // Margdarshak Dialog Card
            Rectangle {
                id: walkthroughCard
                width: Math.min(480, parent.width - 36)
                height: walkthroughCol.implicitHeight + 32
                color: Tokens.raised
                radius: Tokens.r
                border.color: Tokens.border
                border.width: 1

                x: {
                    if (!walkthroughOverlay.hasSpot)
                        return (parent.width - width) / 2;
                    const desired = walkthroughOverlay.spotRect.x + walkthroughOverlay.spotRect.width / 2 - width / 2;
                    return Math.max(16, Math.min(parent.width - width - 16, desired));
                }
                y: {
                    if (!walkthroughOverlay.hasSpot)
                        return (parent.height - height) / 2;
                    const belowY = walkthroughOverlay.spotRect.y + walkthroughOverlay.spotRect.height + 16;
                    if (belowY + height <= parent.height - 16)
                        return belowY;
                    return Math.max(16, walkthroughOverlay.spotRect.y - height - 16);
                }

                Rectangle {
                    width: 2
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.topMargin: 12
                    anchors.bottomMargin: 12
                    anchors.leftMargin: 10
                    radius: 1
                    color: Tokens.accent
                }

                ColumnLayout {
                    id: walkthroughCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 22
                    anchors.rightMargin: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: walkthroughOverlay.currentStepObj.title
                            color: Tokens.accent
                            font.family: Tokens.monoFont
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        Text {
                            textFormat: Text.PlainText
                            text: (win.walkthroughStep + 1) + "/" + walkthroughOverlay.steps.length
                            color: Tokens.textMuted
                            font.family: Tokens.monoFont
                            font.pixelSize: 11
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: walkthroughOverlay.currentStepObj.body
                        color: Tokens.text
                        font.family: Tokens.monoFont
                        font.pixelSize: 12
                        lineHeight: 1.35
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: walkthroughOverlay.currentStepObj.hint
                            color: Tokens.textMuted
                            font.family: Tokens.monoFont
                            font.pixelSize: 11
                        }

                        LuGhostButton {
                            text: qsTr("Skip [Esc]")
                            onClicked: win.finishWalkthrough()
                        }

                        LuButton {
                            primary: true
                            text: win.walkthroughStep < walkthroughOverlay.steps.length - 1 ? qsTr("Next [Enter]") : qsTr("Begin [Enter]")
                            onClicked: win.advanceWalkthrough()
                        }
                    }
                }
            }
        }

        // Drishti Quick-Switcher Overlay (V)
        Rectangle {
            id: drishtiOverlay
            visible: win.drishtiVisible
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, 0.55)
            z: 180

            property int selectedViewIdx: 0
            readonly property var filteredViews: {
                const list = backend.views || [];
                const q = drishtiFilterInput.text.trim().toLowerCase();
                if (q.length === 0) return list;
                let out = [];
                for (let i = 0; i < list.length; ++i) {
                    const v = list[i];
                    if ((v.name || "").toLowerCase().indexOf(q) >= 0 || (v.query || "").toLowerCase().indexOf(q) >= 0)
                        out.push(v);
                }
                return out;
            }

            onVisibleChanged: {
                if (visible) {
                    selectedViewIdx = 0;
                    drishtiFilterInput.text = "";
                    drishtiFilterInput.forceActiveFocus();
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: win.closeAllOverlays()
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, 480)
                height: Math.min(parent.height - 60, 420)
                color: Tokens.surface
                radius: theme.radius
                border.color: Tokens.border
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            textFormat: Text.PlainText
                            text: Lore.t("views") + qsTr(" (%1/%2)").arg(backend.views.length).arg(backend.drishtiSlotLimit)
                            color: Tokens.text
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        LuGhostButton {
                            text: qsTr("Esc")
                            onClicked: win.closeAllOverlays()
                        }
                    }

                    LuField {
                        id: drishtiFilterInput
                        Layout.fillWidth: true
                        placeholderText: qsTr("Type to filter views (J/K, Enter, Esc)...")
                        onTextChanged: drishtiOverlay.selectedViewIdx = 0
                        Keys.onPressed: function(event) {
                            const count = drishtiOverlay.filteredViews.length;
                            if (event.key === Qt.Key_Escape) {
                                win.closeAllOverlays();
                                event.accepted = true;
                            } else if ((event.key === Qt.Key_Down || event.key === Qt.Key_J) && count > 0) {
                                drishtiOverlay.selectedViewIdx = (drishtiOverlay.selectedViewIdx + 1) % count;
                                event.accepted = true;
                            } else if ((event.key === Qt.Key_Up || event.key === Qt.Key_K) && count > 0) {
                                drishtiOverlay.selectedViewIdx = (drishtiOverlay.selectedViewIdx - 1 + count) % count;
                                event.accepted = true;
                            } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && count > 0) {
                                const chosen = drishtiOverlay.filteredViews[drishtiOverlay.selectedViewIdx];
                                backend.applyView(chosen.id);
                                win.closeAllOverlays();
                                event.accepted = true;
                            }
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        model: drishtiOverlay.filteredViews

                        delegate: Rectangle {
                            width: ListView.view.width
                            height: 36
                            radius: theme.radius
                            color: index === drishtiOverlay.selectedViewIdx ? Tokens.surfaceRaised : "transparent"
                            border.color: index === drishtiOverlay.selectedViewIdx ? Tokens.accent : Tokens.border
                            border.width: index === drishtiOverlay.selectedViewIdx ? 1 : 0

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 8
                                Text {
                                    textFormat: Text.PlainText
                                    text: modelData.name
                                    color: Tokens.text
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: modelData.query
                                    color: Tokens.textMuted
                                    font.family: Tokens.monoFont
                                    font.pixelSize: 11
                                }
                                LuGhostButton {
                                    text: "×"
                                    onClicked: backend.deleteView(modelData.id)
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton
                                onClicked: {
                                    backend.applyView(modelData.id);
                                    win.closeAllOverlays();
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        enabled: backend.drishtiSlotLimit > 0
                        opacity: enabled ? 1.0 : 0.5
                        LuField {
                            id: drishtiNameInput
                            Layout.preferredWidth: 120
                            placeholderText: qsTr("Name")
                        }
                        LuField {
                            id: drishtiQueryInput
                            Layout.fillWidth: true
                            placeholderText: backend.drishtiSlotLimit > 0 ? qsTr("@work #ml ^week") : qsTr("Unlocks at Rank D")
                        }
                        LuButton {
                            primary: true
                            text: qsTr("Save")
                            onClicked: {
                                if (backend.addView(drishtiNameInput.text, drishtiQueryInput.text)) {
                                    drishtiNameInput.text = "";
                                    drishtiQueryInput.text = "";
                                }
                            }
                        }
                    }
                }
            }
        }

        // Dvara Rank-Up Accent Hairline (1px, 700ms draw across top edge)
        Rectangle {
            id: dvaraHairline
            anchors.top: parent.top
            anchors.left: parent.left
            height: 1
            width: 0
            opacity: 0.0
            color: Tokens.accent

            SequentialAnimation {
                id: dvaraHairlineAnim
                PropertyAction { target: dvaraHairline; property: "width"; value: 0 }
                PropertyAction { target: dvaraHairline; property: "opacity"; value: 1.0 }
                NumberAnimation { target: dvaraHairline; property: "width"; to: win.width; duration: backend.reduceMotion ? 0 : 700; easing.type: Easing.OutCubic }
                PauseAnimation { duration: 400 }
                NumberAnimation { target: dvaraHairline; property: "opacity"; to: 0.0; duration: backend.reduceMotion ? 0 : 300 }
            }
        }

        // Quiet inline pigment preview prompt after passing a gate
        Rectangle {
            id: pigmentPromptBanner
            property string pendingRank: ""
            property string pendingPigment: ""
            visible: pendingPigment !== ""
            anchors.top: parent.top
            anchors.topMargin: 10
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width - 32, pigmentPromptRow.implicitWidth + 24)
            height: 36
            radius: theme.radius
            color: Tokens.surfaceRaised
            border.color: Tokens.accent
            border.width: 1
            z: 200

            RowLayout {
                id: pigmentPromptRow
                anchors.centerIn: parent
                spacing: 10

                Text {
                    textFormat: Text.PlainText
                    text: qsTr("Rank %1 opened — wear the new %2 pigment now?")
                        .arg(pigmentPromptBanner.pendingRank)
                        .arg(pigmentPromptBanner.pendingPigment)
                    color: Tokens.text
                    font.pixelSize: 12
                }

                LuButton {
                    primary: true
                    text: qsTr("Wear")
                    onClicked: {
                        backend.themePreset = pigmentPromptBanner.pendingPigment;
                        pigmentPromptBanner.pendingPigment = "";
                    }
                }

                LuButton {
                    text: qsTr("Keep")
                    onClicked: pigmentPromptBanner.pendingPigment = ""
                }
            }
        }

        // Pustaka S-gate Reveal Scene (Esc skips)
        Rectangle {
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

        Connections {
            target: backend
            function onQuestCompletedMoment(xpGained, rankedUp) {
                xpMomentToast.xpAmount = xpGained;
                xpMomentAnim.restart();
                if (rankedUp)
                    dvaraHairlineAnim.restart();
            }
            function onGateCeremonyTriggered(toRank, pigmentId) {
                dvaraHairlineAnim.restart();
                if (pigmentId !== "") {
                    pigmentPromptBanner.pendingRank = toRank;
                    pigmentPromptBanner.pendingPigment = pigmentId;
                }
            }
            function onPustakaSceneTriggered(volume) {
                pustakaSceneOverlay.volume = volume;
                pustakaSceneOverlay.forceActiveFocus();
                pustakaSceneTimer.restart();
            }
        }
    }
}
