import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"
import "views"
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
    property bool playbookVisible: false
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
    readonly property bool anyOverlayOpen: helpVisible || dhyanaVisible || nadaVisible || questsVisible || reviewVisible || checkinVisible || statusDrawerVisible || walkthroughVisible || drishtiVisible || playbookVisible || focusPromptTaskId > 0
    readonly property bool inputFocused: taskInput.activeFocus || questFilterInput.activeFocus || logMinutesInput.activeFocus || customMinutesInput.activeFocus || questsOverlay.newArcInput.activeFocus || reviewOverlay.reflectionInput.activeFocus || checkinOverlay.checkinIntentionInput.activeFocus || reviewOverlay.perkSkillInput.activeFocus || reviewOverlay.perkRewardInput.activeFocus || audioSanctumView.cliampUriInput.activeFocus || audioSanctumView.cliampPlaylistFilterInput.activeFocus || audioSanctumView.cliampTrackFilterInput.activeFocus || drishtiOverlay.drishtiFilterInput.activeFocus || drishtiOverlay.drishtiNameInput.activeFocus || drishtiOverlay.drishtiQueryInput.activeFocus || playbookOverlay.playbookSearchInput.activeFocus || playbookOverlay.playbookTitleInput.activeFocus || playbookOverlay.playbookBodyInput.activeFocus || playbookOverlay.playbookSourceInput.activeFocus || playbookOverlay.playbookMinsInput.activeFocus || shakhaNameInput.activeFocus || routineTitleInput.activeFocus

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
        playbookVisible = false;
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
            checkinOverlay.checkinIntentionInput.text = backend.todayCheckedIn ? backend.todayIntention : "";
        }
        statusDrawerVisible = (name === "status");
        walkthroughVisible = (name === "walkthrough");
        drishtiVisible = (name === "drishti");
        playbookVisible = (name === "playbook");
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
                       || (name === "drishti" && drishtiVisible)
                       || (name === "playbook" && playbookVisible);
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
    onPlaybookVisibleChanged: if (playbookVisible && !_switchingOverlay) openOverlay("playbook")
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
            } else if (audioSanctumView.cliampPlaylistFilterInput.activeFocus) {
                if (audioSanctumView.cliampPlaylistFilterInput.text.length > 0)
                    audioSanctumView.cliampPlaylistFilterInput.text = "";
                else
                    audioSanctumView.cliampPlaylistFilterInput.focus = false;
            } else if (audioSanctumView.cliampTrackFilterInput.activeFocus) {
                if (audioSanctumView.cliampTrackFilterInput.text.length > 0)
                    audioSanctumView.cliampTrackFilterInput.text = "";
                else
                    audioSanctumView.cliampTrackFilterInput.focus = false;
            } else if (questFilterInput.activeFocus) {
                if (questFilterInput.text.length > 0)
                    questFilterInput.text = "";
                else
                    questFilterInput.focus = false;
            } else if (win.inputFocused) {
                taskInput.focus = false;
                logMinutesInput.focus = false;
                customMinutesInput.focus = false;
                questsOverlay.newArcInput.focus = false;
                reviewOverlay.reflectionInput.focus = false;
                checkinOverlay.checkinIntentionInput.focus = false;
                reviewOverlay.perkSkillInput.focus = false;
                reviewOverlay.perkRewardInput.focus = false;
                audioSanctumView.cliampUriInput.focus = false;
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
                audioSanctumView.cliampTrackFilterInput.forceActiveFocus();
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
        enabled: !win.inputFocused && !audioSanctumView.cliampTrackListView.activeFocus && !audioSanctumView.cliampPlaylistListView.activeFocus && win.nadaVisible && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(-5)
    }
    Shortcut {
        sequence: "Right"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !audioSanctumView.cliampTrackListView.activeFocus && !audioSanctumView.cliampPlaylistListView.activeFocus && win.nadaVisible && backend.activeAudioApp === "cliamp"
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
    Shortcut {
        sequence: "T"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && (!win.anyOverlayOpen || win.playbookVisible)
        onActivated: win.toggleOverlay("playbook")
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
                            id: headerPlaybookBtn
                            text: win.width < 900 ? "T" : ("T " + Lore.t("playbook"))
                            onClicked: win.toggleOverlay("playbook")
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

                    // Tamas Playbook Nudge Strip (silenced in Mouna mode)
                    Rectangle {
                        id: tamasPlaybookCard
                        objectName: "tamasPlaybookStrip"
                        visible: backend.gunaState === "Tamas" && !backend.mounaEnabled && backend.tamasTip && (backend.tamasTip.id || "").length > 0
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: 40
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
                            color: Tokens.tamas
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 8
                            spacing: 8

                            Text {
                                textFormat: Text.PlainText
                                text: Lore.t("playbook").toUpperCase()
                                color: Tokens.tamas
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
                                text: (backend.tamasTip.title || "") + " — " + (backend.tamasTip.body || "")
                                color: Tokens.textSecondary
                                font.pixelSize: 12

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.toggleOverlay("playbook")
                                }
                            }

                            LuButton {
                                visible: backend.tamasTip && ((backend.tamasTip.quickActionType === "dhyana" && backend.tamasTip.quickActionMinutes > 0) || (backend.tamasTip.quickActionType === "quest" && (backend.tamasTip.quickActionTemplate || "").length > 0))
                                primary: true
                                text: backend.tamasTip.quickActionType === "dhyana"
                                      ? qsTr("Try %1m").arg(backend.tamasTip.quickActionMinutes)
                                      : qsTr("+ Quest")
                                onClicked: backend.applyPlaybookQuickAction(backend.tamasTip.id)
                            }

                            LuGhostButton {
                                text: qsTr("Shuffle")
                                onClicked: backend.shuffleTamasTip()
                            }

                            LuGhostButton {
                                text: qsTr("T")
                                onClicked: win.toggleOverlay("playbook")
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
        AudioSanctumView {
            id: audioSanctumView
            win: win
        }

        // Phase 2: Main Quest Arcs & System Director Overlay (M)
        QuestsOverlay {
            id: questsOverlay
            win: win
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
        ReviewOverlay {
            id: reviewOverlay
            win: win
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
                                            { key: "T",             desc: qsTr("Open Playbook (Sutra) field manual & Tamas tips") },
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
        CheckinOverlay {
            id: checkinOverlay
            win: win
        }

        // Margdarshak Interactive Spotlight Walkthrough
        WalkthroughOverlay {
            id: walkthroughOverlay
            win: win
            quickAddBar: quickAddBar
            headerArcsBtn: headerArcsBtn
            headerDhyanaBtn: headerDhyanaBtn
            headerReviewBtn: headerReviewBtn
            directorStripCard: directorStripCard
            headerNadaBtn: headerNadaBtn
        }

        // Drishti Quick-Switcher Overlay (V)
        DrishtiOverlay {
            id: drishtiOverlay
            win: win
        }

        // Playbook / Sutra Overlay (T / H)
        PlaybookOverlay {
            id: playbookOverlay
            win: win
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
        PustakaOverlay {
            id: pustakaSceneOverlay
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
                pustakaSceneOverlay.pustakaSceneTimer.restart();
            }
        }
    }
}
