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
    property bool dhyanaVisible: false
    property string dhyanaTab: "audio"
    property bool questsVisible: false
    property bool reviewVisible: false
    property int focusPromptTaskId: -1
    readonly property bool inputFocused: taskInput.activeFocus || customMinutesInput.activeFocus || newArcInput.activeFocus || reflectionInput.activeFocus || perkSkillInput.activeFocus || perkRewardInput.activeFocus || cliampUriInput.activeFocus || cliampPlaylistFilterInput.activeFocus || cliampTrackFilterInput.activeFocus

    readonly property var categoryOptions: ["@academics", "@work", "@health", "@personal", "@selfgrowth"]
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

    function analyzeInput(raw) {
        const trimmed = raw.trim();
        const tokens = trimmed.length > 0 ? trimmed.split(/\s+/) : [];
        const endsWithSpace = raw.length > 0 && /\s$/.test(raw);
        const activeToken = (!endsWithSpace && tokens.length > 0) ? tokens[tokens.length - 1] : "";
        const completedTokens = (!endsWithSpace && tokens.length > 0) ? tokens.slice(0, tokens.length - 1) : tokens;

        let hasCategory = false;
        let hasDifficulty = false;
        let hasTime = false;
        let hasDeadline = false;
        let hasSkill = false;
        let hasArc = false;
        let categoryId = 4;
        let difficulty = "med";

        function checkToken(tok, isCompleteWord) {
            const lower = tok.toLowerCase();
            if (lower.startsWith("@") && lower.length > 1) {
                const c = lower.slice(1);
                if (c === "academics" || c === "academic" || c === "work" || c === "health" ||
                    c === "personal" || c === "self-growth" || c === "selfgrowth" || c === "growth" || isCompleteWord) {
                    hasCategory = true;
                    if (c === "academics" || c === "academic") categoryId = 1;
                    else if (c === "work") categoryId = 2;
                    else if (c === "health") categoryId = 3;
                    else if (c === "personal") categoryId = 4;
                    else if (c === "self-growth" || c === "selfgrowth" || c === "growth") categoryId = 5;
                }
            } else if (lower.startsWith("!") && lower.length > 1) {
                const d = lower.slice(1);
                if (d === "easy" || d === "med" || d === "medium" || d === "hard" || d === "epic" || isCompleteWord) {
                    hasDifficulty = true;
                    if (d === "easy") difficulty = "easy";
                    else if (d === "med" || d === "medium") difficulty = "med";
                    else if (d === "hard") difficulty = "hard";
                    else if (d === "epic") difficulty = "epic";
                }
            } else if (lower.startsWith("~") && lower.length > 1) {
                const t = lower.slice(1);
                if (/^\d+(\.\d+)?[mh]$/.test(t) || (isCompleteWord && /^\d+$/.test(t))) {
                    hasTime = true;
                }
            } else if (lower.startsWith("^") && lower.length > 1) {
                const dl = lower.slice(1);
                if (dl === "today" || dl === "tod" || dl === "tomorrow" || dl === "tmrw" || dl === "tom" ||
                    dl === "mon" || dl === "tue" || dl === "wed" || dl === "thu" || dl === "fri" || dl === "sat" || dl === "sun" ||
                    /^\d+[dw]$/.test(dl) || /^\d{4}-\d{2}-\d{2}$/.test(dl) || isCompleteWord) {
                    hasDeadline = true;
                }
            } else if (lower.startsWith("#") && lower.length > 1) {
                hasSkill = true;
            } else if (lower.startsWith("&") && lower.length > 1) {
                hasArc = true;
            }
        }

        for (let i = 0; i < completedTokens.length; ++i) {
            checkToken(completedTokens[i], true);
        }
        if (activeToken.length > 0) {
            checkToken(activeToken, false);
        }

        return {
            endsWithSpace: endsWithSpace,
            activeToken: activeToken,
            hasCategory: hasCategory,
            hasDifficulty: hasDifficulty,
            hasTime: hasTime,
            hasDeadline: hasDeadline,
            hasSkill: hasSkill,
            hasArc: hasArc,
            categoryId: categoryId,
            difficulty: difficulty
        };
    }

    function firstMatch(prefix, options, fallback) {
        const lower = prefix.toLowerCase();
        for (let i = 0; i < options.length; ++i) {
            if (options[i].startsWith(lower)) {
                return options[i];
            }
        }
        return fallback;
    }

    function matchingOptions(prefix, options) {
        const lower = prefix.toLowerCase();
        let out = [];
        for (let i = 0; i < options.length; ++i) {
            if (options[i].startsWith(lower)) {
                out.push(options[i]);
            }
        }
        return out;
    }

    function computeGhostText(raw) {
        if (raw.length === 0) {
            return qsTr("Quest title...");
        }

        const state = analyzeInput(raw);
        const active = state.activeToken;
        const lower = active.toLowerCase();
        const sep = state.endsWithSpace ? "" : " ";

        // If actively typing a @category token (not yet a full valid category)
        if (lower.startsWith("@") && !state.hasCategory) {
            const matches = matchingOptions(lower, win.categoryOptions);
            if (matches.length > 0) {
                const primary = matches[0].slice(lower.length);
                const others = matches.slice(1).join(" ");
                return others.length > 0 ? (primary + "  (" + others + ")") : primary;
            }
            return "";
        }

        // If actively typing a !difficulty token (not yet a full valid difficulty)
        if (lower.startsWith("!") && !state.hasDifficulty) {
            const matches = matchingOptions(lower, win.difficultyOptions);
            if (matches.length > 0) {
                const primary = matches[0].slice(lower.length);
                const others = matches.slice(1).join(" ");
                return others.length > 0 ? (primary + "  (" + others + ")") : primary;
            }
            return "";
        }

        // If actively typing a ~time token (not yet a full valid time)
        if (lower.startsWith("~") && !state.hasTime) {
            const matches = matchingOptions(lower, win.timeOptions);
            if (matches.length > 0) {
                const primary = matches[0].slice(lower.length);
                const others = matches.slice(1).join(" ");
                return others.length > 0 ? (primary + "  (" + others + ")") : primary;
            }
            if (/^~\d+$/.test(lower)) {
                return "m";
            }
            return "";
        }

        // If actively typing a ^deadline token (not yet a full valid deadline)
        if (lower.startsWith("^") && !state.hasDeadline) {
            const matches = matchingOptions(lower, win.deadlineOptions);
            if (matches.length > 0) {
                const primary = matches[0].slice(lower.length);
                const others = matches.slice(1).join(" ");
                return others.length > 0 ? (primary + "  (" + others + ")") : primary;
            }
            if (/^\^\d+$/.test(lower)) {
                return "d";
            }
            return "";
        }

        // If actively typing a #skill token
        if (lower.startsWith("#")) {
            if (lower === "#") {
                return "skill";
            }
            for (let i = 0; i < backend.skills.length; ++i) {
                const candidate = "#" + backend.skills[i].name.toLowerCase();
                if (candidate.startsWith(lower) && candidate.length > lower.length) {
                    return candidate.slice(lower.length);
                }
            }
        }

        // If actively typing an &arc token
        if (lower.startsWith("&")) {
            if (lower === "&") {
                if (backend.questArcs.length > 0) {
                    return backend.questArcs[0].title.replace(/\s+/g, "-");
                }
                return "main-arc";
            }
            for (let i = 0; i < backend.questArcs.length; ++i) {
                const slug = "&" + backend.questArcs[i].title.replace(/\s+/g, "-");
                if (slug.toLowerCase().startsWith(lower) && slug.length > lower.length) {
                    return slug.slice(lower.length);
                }
            }
            return "";
        }

        // Step-by-step syntax prompt in order: Category -> Difficulty -> Time -> Deadline -> Skill -> Arc
        if (!state.hasCategory) {
            return sep + "@academics | @work | @health | @personal | @selfgrowth";
        }
        if (!state.hasDifficulty) {
            return sep + "!easy | !med | !hard | !epic";
        }
        if (!state.hasTime) {
            const suggested = backend.suggestedMinutesFor(state.categoryId, state.difficulty);
            if (suggested > 0) {
                return sep + "~" + suggested + "m (suggested) | ~15m | ~30m | ~45m | ~1h";
            }
            return sep + "~15m | ~30m | ~45m | ~1h | ~90m";
        }
        if (!state.hasDeadline) {
            return sep + "^today | ^tomorrow | ^fri | ^3d | #skill | &arc";
        }
        if (!state.hasSkill) {
            return sep + "#skill | &arc";
        }
        if (!state.hasArc) {
            return sep + "&arc";
        }
        return "";
    }

    function applyTabCompletion() {
        const raw = taskInput.text;
        if (raw.trim().length === 0) {
            return;
        }

        const state = analyzeInput(raw);
        const active = state.activeToken;
        const lower = active.toLowerCase();

        function replaceActiveToken(replacement) {
            const prefixLen = raw.length - active.length;
            taskInput.text = raw.slice(0, prefixLen) + replacement;
            taskInput.cursorPosition = taskInput.text.length;
        }

        function cycleOrComplete(options) {
            const idx = options.indexOf(lower);
            if (idx !== -1) {
                replaceActiveToken(options[(idx + 1) % options.length]);
                return true;
            }
            const match = firstMatch(lower, options, options[0]);
            replaceActiveToken(match);
            return true;
        }

        if (lower.startsWith("@")) {
            cycleOrComplete(win.categoryOptions);
            return;
        }
        if (lower.startsWith("!")) {
            cycleOrComplete(win.difficultyOptions);
            return;
        }
        if (lower.startsWith("~")) {
            cycleOrComplete(win.timeOptions);
            return;
        }
        if (lower.startsWith("^")) {
            cycleOrComplete(win.deadlineOptions);
            return;
        }
        if (lower.startsWith("#")) {
            if (lower === "#") {
                replaceActiveToken("#skill");
            } else {
                for (let i = 0; i < backend.skills.length; ++i) {
                    const candidate = "#" + backend.skills[i].name.toLowerCase();
                    if (candidate.startsWith(lower)) {
                        replaceActiveToken(candidate);
                        return;
                    }
                }
            }
            return;
        }
        if (lower.startsWith("&")) {
            if (backend.questArcs.length > 0) {
                for (let i = 0; i < backend.questArcs.length; ++i) {
                    const slug = "&" + backend.questArcs[i].title.replace(/\s+/g, "-");
                    if (slug.toLowerCase().startsWith(lower)) {
                        replaceActiveToken(slug);
                        return;
                    }
                }
            }
            if (lower === "&") {
                replaceActiveToken("&main-arc");
            }
            return;
        }

        const sep = state.endsWithSpace ? "" : " ";
        if (!state.hasCategory) {
            taskInput.text = raw + sep + "@academics";
        } else if (!state.hasDifficulty) {
            taskInput.text = raw + sep + "!med";
        } else if (!state.hasTime) {
            const suggested = backend.suggestedMinutesFor(state.categoryId, state.difficulty);
            taskInput.text = raw + sep + (suggested > 0 ? ("~" + suggested + "m") : "~30m");
        } else if (!state.hasDeadline) {
            taskInput.text = raw + sep + "^today";
        } else if (!state.hasSkill) {
            taskInput.text = raw + sep + "#skill";
        } else if (!state.hasArc) {
            const defaultArc = backend.questArcs.length > 0
                ? ("&" + backend.questArcs[0].title.replace(/\s+/g, "-"))
                : "&main-arc";
            taskInput.text = raw + sep + defaultArc;
        }
        taskInput.cursorPosition = taskInput.text.length;
    }

    Shortcut {
        sequence: "?"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.focusPromptTaskId < 0
        onActivated: win.helpVisible = !win.helpVisible
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.focusPromptTaskId > 0) {
                win.focusPromptTaskId = -1;
            } else if (win.reviewVisible) {
                win.reviewVisible = false;
            } else if (win.questsVisible) {
                win.questsVisible = false;
            } else if (win.dhyanaVisible) {
                win.dhyanaVisible = false;
            } else if (win.helpVisible) {
                win.helpVisible = false;
            } else if (win.inputFocused) {
                taskInput.focus = false;
                customMinutesInput.focus = false;
                newArcInput.focus = false;
                reflectionInput.focus = false;
                perkSkillInput.focus = false;
                perkRewardInput.focus = false;
            }
        }
    }
    Shortcut {
        sequence: "W"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && win.focusPromptTaskId < 0
        onActivated: win.reviewVisible = !win.reviewVisible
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
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.startSelectedQuestSession()
    }
    Shortcut {
        sequence: "P"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && win.focusPromptTaskId < 0
        onActivated: backend.togglePauseSession()
    }
    Shortcut {
        sequence: "F"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && win.focusPromptTaskId < 0
        onActivated: win.dhyanaVisible = !win.dhyanaVisible
    }
    Shortcut {
        sequence: "M"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && win.focusPromptTaskId < 0
        onActivated: win.questsVisible = !win.questsVisible
    }
    Shortcut {
        sequence: "Y"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && win.focusPromptTaskId < 0 && backend.directorOffers.length > 0
        onActivated: backend.acceptDirectorOffer(0)
    }
    Shortcut {
        sequence: "N"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && win.focusPromptTaskId < 0 && backend.directorOffers.length > 0
        onActivated: backend.dismissDirectorOffer(0)
    }
    Shortcut {
        sequence: "B"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.claimSelectedPartialCredit()
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: Qt.quit()
    }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: win.requestCompleteSelected()
    }
    Shortcut {
        sequence: "C"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: win.requestCompleteSelected()
    }
    Shortcut {
        sequence: "A"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: taskInput.forceActiveFocus()
    }
    Shortcut {
        sequence: "/"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: taskInput.forceActiveFocus()
    }
    Shortcut {
        sequence: "D"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.deleteSelectedTask()
    }
    Shortcut {
        sequence: "Delete"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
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
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.undoLastEvent()
    }
    Shortcut {
        sequence: "Shift+R"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.toggleRestDay()
    }
    Shortcut {
        sequence: "R"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.refresh()
    }
    Shortcut {
        sequence: "Down"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.selectNext()
    }
    Shortcut {
        sequence: "J"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.selectNext()
    }
    Shortcut {
        sequence: "Up"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.selectPrevious()
    }
    Shortcut {
        sequence: "K"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && !win.helpVisible && !win.dhyanaVisible && !win.questsVisible && win.focusPromptTaskId < 0
        onActivated: backend.selectPrevious()
    }

    // Dhyana Cliamp Audio Sanctum Seek & Transport Shortcuts
    Shortcut {
        sequence: "Left"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.dhyanaVisible && win.dhyanaTab === "audio" && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(-5)
    }
    Shortcut {
        sequence: "Right"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.dhyanaVisible && win.dhyanaTab === "audio" && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(5)
    }
    Shortcut {
        sequence: "Shift+Left"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.dhyanaVisible && win.dhyanaTab === "audio" && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(-15)
    }
    Shortcut {
        sequence: "Shift+Right"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.dhyanaVisible && win.dhyanaTab === "audio" && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampSeekRelative(15)
    }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.dhyanaVisible && win.dhyanaTab === "audio" && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampTogglePlay()
    }
    Shortcut {
        sequence: "N"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.dhyanaVisible && win.dhyanaTab === "audio" && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampNext()
    }
    Shortcut {
        sequence: "P"
        context: Qt.ApplicationShortcut
        enabled: !win.inputFocused && win.dhyanaVisible && win.dhyanaTab === "audio" && backend.activeAudioApp === "cliamp"
        onActivated: backend.cliampPrev()
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: win.width < 980 ? 14 : 20
            spacing: win.width < 980 ? 12 : 16

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: win.width < 980 ? 14 : 18

                // Left Sidebar: Player Status, Attributes, and Skills
                Rectangle {
                    Layout.preferredWidth: win.width < 980 ? 250 : 300
                    Layout.minimumWidth: 230
                    Layout.fillHeight: true
                    color: "#16161a"
                    radius: theme.radius
                    border.color: "#272730"
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: win.width < 980 ? 14 : 18
                        spacing: 12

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
                            spacing: 5

                            Repeater {
                                model: backend.attributes
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 26
                                    color: "#1c1c22"
                                    radius: Math.min(4, theme.radius)

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 6

                                        Text {
                                            textFormat: Text.PlainText
                                            text: modelData.name
                                            color: "#b4b4c0"
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignRight
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: modelData.effect || ""
                                            color: "#6e6e7c"
                                            font.pixelSize: 11
                                        }

                                        Text {
                                            Layout.minimumWidth: 22
                                            horizontalAlignment: Text.AlignRight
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
                                height: (modelData.perkSummary && modelData.perkSummary.length > 0) ? 44 : 28

                                Rectangle {
                                    anchors.fill: parent
                                    color: "#1c1c22"
                                    radius: Math.min(4, theme.radius)

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        anchors.topMargin: 4
                                        anchors.bottomMargin: 4
                                        spacing: 2

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Text {
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: "#" + modelData.name + (modelData.isRusty ? " [RUSTY +10%]" : "")
                                                color: modelData.isRusty ? "#ffaa5c" : "#d4d4dc"
                                                font.pixelSize: 12
                                                font.bold: modelData.isRusty === true
                                            }

                                            Text {
                                                textFormat: Text.PlainText
                                                text: qsTr("Lv.%1 (%2 XP)").arg(win.fmtInt(modelData.level)).arg(win.fmtInt(modelData.xp))
                                                color: "#8e8e98"
                                                font.pixelSize: 11
                                            }
                                        }

                                        Text {
                                            visible: modelData.perkSummary !== undefined && modelData.perkSummary.length > 0
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: modelData.perkSummary || ""
                                            color: theme.accent
                                            font.pixelSize: 10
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
                                color: "#585864"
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
                    spacing: win.width < 980 ? 10 : 14

                    // Header Row
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: win.width < 980 ? 6 : 10

                        Text {
                            Layout.minimumWidth: 0
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: qsTr("Active Quests")
                            color: "#f4f4f6"
                            font.pixelSize: win.width < 980 ? 18 : 22
                            font.bold: true
                        }

                        Rectangle {
                            Layout.preferredHeight: 26
                            Layout.preferredWidth: countLabel.implicitWidth + 14
                            color: "#1e1e26"
                            radius: Math.min(4, theme.radius)
                            border.color: "#2c2c38"
                            border.width: 1

                            Text {
                                id: countLabel
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: (translator.language, qsTr("%n quests", "", backend.taskCount))
                                color: theme.accent
                                font.pixelSize: 12
                                font.bold: true
                            }
                        }

                        Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                        Button {
                            focusPolicy: Qt.NoFocus
                            leftPadding: win.width < 980 ? 8 : 12
                            rightPadding: win.width < 980 ? 8 : 12
                            implicitWidth: Math.max(32, contentItem.implicitWidth + leftPadding + rightPadding)
                            text: qsTr("Arcs / Director")
                            onClicked: win.questsVisible = !win.questsVisible
                        }

                        Button {
                            focusPolicy: Qt.NoFocus
                            leftPadding: win.width < 980 ? 8 : 12
                            rightPadding: win.width < 980 ? 8 : 12
                            implicitWidth: Math.max(32, contentItem.implicitWidth + leftPadding + rightPadding)
                            text: backend.dhyanaActive
                                  ? (backend.dhyanaPaused
                                     ? ("⏸ " + backend.dhyanaFormattedTime)
                                     : ("● " + backend.dhyanaFormattedTime))
                                  : qsTr("Dhyana")
                            onClicked: win.dhyanaVisible = !win.dhyanaVisible
                        }

                        Button {
                            focusPolicy: Qt.NoFocus
                            leftPadding: win.width < 980 ? 8 : 12
                            rightPadding: win.width < 980 ? 8 : 12
                            implicitWidth: Math.max(32, contentItem.implicitWidth + leftPadding + rightPadding)
                            text: qsTr("Review")
                            onClicked: win.reviewVisible = !win.reviewVisible
                        }

                        Button {
                            focusPolicy: Qt.NoFocus
                            leftPadding: win.width < 980 ? 8 : 12
                            rightPadding: win.width < 980 ? 8 : 12
                            implicitWidth: Math.max(32, contentItem.implicitWidth + leftPadding + rightPadding)
                            text: qsTr("Complete")
                            enabled: backend.selectedIndex >= 0
                            onClicked: win.requestCompleteSelected()
                        }

                        Button {
                            focusPolicy: Qt.NoFocus
                            leftPadding: win.width < 980 ? 8 : 12
                            rightPadding: win.width < 980 ? 8 : 12
                            implicitWidth: Math.max(32, contentItem.implicitWidth + leftPadding + rightPadding)
                            text: qsTr("Undo")
                            onClicked: backend.undoLastEvent()
                        }

                        Button {
                            focusPolicy: Qt.NoFocus
                            leftPadding: 8
                            rightPadding: 8
                            implicitWidth: Math.max(30, contentItem.implicitWidth + leftPadding + rightPadding)
                            text: "?"
                            onClicked: win.helpVisible = !win.helpVisible
                        }
                    }

                    // Quick-Add Bar with Inline Ghost Autocomplete
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: 62
                        color: "#16161a"
                        radius: theme.radius
                        border.color: taskInput.activeFocus ? theme.accent : "#272730"
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 14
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
                                    color: "#f4f4f6"
                                    selectionColor: theme.accent
                                    selectedTextColor: theme.accentForeground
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
                                    color: "#6c6c7a"
                                    text: win.computeGhostText(taskInput.text)
                                }
                            }

                            Button {
                                focusPolicy: Qt.NoFocus
                                leftPadding: 14
                                rightPadding: 14
                                implicitWidth: Math.max(48, contentItem.implicitWidth + leftPadding + rightPadding)
                                text: qsTr("Add Quest")
                                highlighted: true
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
                                  ? ("⏱ " + parent.historyHint + "  •  " + qsTr("Press Tab to use suggested time"))
                                  : (backend.capacityHint.length > 0
                                     ? ("⚡ " + backend.capacityHint)
                                     : qsTr("Tab Autocomplete  •  @category  •  !easy !med !hard !epic  •  ~30m ~1h  •  ^today ^fri  •  #skill  •  &arc"))
                            color: parent.historyHint.length > 0
                                   ? theme.accent
                                   : (backend.capacityHint.length > 0 ? "#ffaa5c" : "#767682")
                            font.pixelSize: 11
                            font.bold: parent.historyHint.length > 0 || backend.capacityHint.length > 0
                        }
                    }

                    // Phase 2: Single-Row Main Quest & System Director Strip
                    Rectangle {
                        objectName: "directorStrip"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: 36
                        color: "#16161a"
                        radius: Math.min(4, theme.radius)
                        border.color: backend.directorOffers.length > 0 ? "#323244" : "#272730"
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 10
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.alignment: Qt.AlignVCenter
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: backend.questStripSummary
                                color: "#d4d4dc"
                                font.pixelSize: 12
                                font.bold: true

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.questsVisible = !win.questsVisible
                                }
                            }

                            Rectangle {
                                visible: backend.directorOffers.length > 0
                                Layout.alignment: Qt.AlignVCenter
                                Layout.preferredHeight: 24
                                Layout.preferredWidth: stripAcceptText.implicitWidth + 18
                                color: stripAcceptArea.containsMouse ? theme.accent : "#22222c"
                                radius: Math.min(4, theme.radius)
                                border.color: theme.accent
                                border.width: 1

                                Text {
                                    id: stripAcceptText
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: qsTr("[Y] Accept")
                                    color: stripAcceptArea.containsMouse ? theme.accentForeground : theme.accent
                                    font.pixelSize: 11
                                    font.bold: true
                                }

                                MouseArea {
                                    id: stripAcceptArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.acceptDirectorOffer(0)
                                }
                            }

                            Rectangle {
                                visible: backend.directorOffers.length > 0
                                Layout.alignment: Qt.AlignVCenter
                                Layout.preferredHeight: 24
                                Layout.preferredWidth: stripDismissText.implicitWidth + 18
                                color: stripDismissArea.containsMouse ? "#282834" : "#1c1c24"
                                radius: Math.min(4, theme.radius)
                                border.color: stripDismissArea.containsMouse ? "#4a4a5a" : "#2c2c38"
                                border.width: 1

                                Text {
                                    id: stripDismissText
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: qsTr("[N] Dismiss")
                                    color: stripDismissArea.containsMouse ? "#f4f4f6" : "#b4b4c0"
                                    font.pixelSize: 11
                                    font.bold: true
                                }

                                MouseArea {
                                    id: stripDismissArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.dismissDirectorOffer(0)
                                }
                            }
                        }
                    }

                    // Active Quests List
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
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
                                        onDoubleClicked: win.requestCompleteTask(modelData.id)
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
                                                onClicked: win.requestCompleteTask(modelData.id)
                                            }
                                        }

                                        // Title and Metadata
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            spacing: 4

                                            Text {
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: modelData.title
                                                color: "#f4f4f6"
                                                font.pixelSize: 15
                                                font.bold: true
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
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
                                                    visible: modelData.isTiming || (modelData.trackedLabel || "").length > 0
                                                    textFormat: Text.PlainText
                                                    text: "•"
                                                    color: "#585864"
                                                    font.pixelSize: 12
                                                }

                                                Text {
                                                    visible: modelData.isTiming || (modelData.trackedLabel || "").length > 0
                                                    textFormat: Text.PlainText
                                                    text: modelData.isTiming
                                                          ? ((backend.dhyanaPaused ? "⏸ " : "● ") + backend.dhyanaFormattedTime)
                                                          : ("⏱ " + (modelData.trackedLabel || ""))
                                                    color: modelData.isTiming
                                                           ? (backend.dhyanaOvertime ? "#ffaa5c" : theme.accent)
                                                           : "#b4b4c0"
                                                    font.pixelSize: 12
                                                    font.bold: modelData.isTiming
                                                }

                                                Text {
                                                    visible: (modelData.deadlineLabel || "").length > 0
                                                    textFormat: Text.PlainText
                                                    text: "•"
                                                    color: "#585864"
                                                    font.pixelSize: 12
                                                }

                                                Text {
                                                    visible: (modelData.deadlineLabel || "").length > 0
                                                    textFormat: Text.PlainText
                                                    text: modelData.deadlineLabel || ""
                                                    color: (modelData.deadlineLabel || "").startsWith("Late")
                                                           ? "#ff7b7b"
                                                           : ((modelData.deadlineLabel || "") === "Today" ? theme.accent : "#d4d4dc")
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                }

                                                Text {
                                                    visible: (modelData.questTitle || "").length > 0
                                                    textFormat: Text.PlainText
                                                    text: "•"
                                                    color: "#585864"
                                                    font.pixelSize: 12
                                                }

                                                Text {
                                                    visible: (modelData.questTitle || "").length > 0
                                                    textFormat: Text.PlainText
                                                    text: "&" + (modelData.questTitle || "")
                                                    color: theme.accent
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                }

                                                Text {
                                                    visible: (modelData.source || "user") === "director"
                                                    textFormat: Text.PlainText
                                                    text: "• [SYSTEM]"
                                                    color: "#ffaa5c"
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                }

                                                Text {
                                                    visible: modelData.skills.length > 0
                                                    textFormat: Text.PlainText
                                                    text: "•"
                                                    color: "#585864"
                                                    font.pixelSize: 12
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    Layout.minimumWidth: 0
                                                    visible: modelData.skills.length > 0
                                                    elide: Text.ElideRight
                                                    textFormat: Text.PlainText
                                                    text: modelData.skills
                                                    color: "#8e8e98"
                                                    font.pixelSize: 12
                                                }

                                                Item {
                                                    Layout.fillWidth: true
                                                    Layout.minimumWidth: 0
                                                    visible: modelData.skills.length === 0
                                                }
                                            }
                                        }

                                        // Bank Partial XP Button (when unfinished quest has unbanked tracked time)
                                        Button {
                                            visible: (modelData.unbankedPartialXp || 0) > 0
                                            focusPolicy: Qt.NoFocus
                                            flat: true
                                            text: qsTr("Bank +%1 XP [B]").arg(win.fmtInt(modelData.unbankedPartialXp || 0))
                                            onClicked: backend.claimPartialCredit(modelData.id)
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
                                            focusPolicy: Qt.NoFocus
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
                            width: parent.width - 32
                            anchors.centerIn: parent
                            visible: backend.taskCount === 0
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                textFormat: Text.PlainText
                                text: qsTr("No active quests")
                                color: "#d4d4dc"
                                font.pixelSize: 18
                                font.bold: true
                            }

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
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
                Layout.minimumWidth: 0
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

                    Rectangle {
                        Layout.preferredHeight: 22
                        Layout.preferredWidth: rhythmLabel.implicitWidth + 14
                        color: backend.todayIsRest ? "#232a36" : "#22222c"
                        radius: Math.min(4, theme.radius)
                        border.color: backend.comebackActive ? theme.accent : "#323240"
                        border.width: 1

                        Text {
                            id: rhythmLabel
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: backend.todayIsRest
                                  ? qsTr("Rhythm %1/7 · Rest").arg(win.fmtInt(backend.rhythmDays))
                                  : (backend.comebackActive
                                     ? qsTr("Rhythm %1/7 · Comeback").arg(win.fmtInt(backend.rhythmDays))
                                     : qsTr("Rhythm %1/7").arg(win.fmtInt(backend.rhythmDays)))
                            color: backend.comebackActive ? theme.accent : "#d4d4dc"
                            font.pixelSize: 11
                            font.bold: true
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.toggleRestDay()
                        }
                    }

                    // Active Dhyana Session Pill
                    Rectangle {
                        visible: backend.dhyanaActive
                        Layout.preferredHeight: 22
                        Layout.preferredWidth: dhyanaPillText.implicitWidth + 14
                        color: "#22222c"
                        radius: Math.min(4, theme.radius)
                        border.color: backend.dhyanaOvertime ? "#ffaa5c" : theme.accent
                        border.width: 1

                        Text {
                            id: dhyanaPillText
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: (backend.dhyanaPaused ? "⏸ " : "● ")
                                  + backend.dhyanaTaskTitle + "  " + backend.dhyanaFormattedTime
                            color: backend.dhyanaOvertime ? "#ffaa5c" : theme.accent
                            font.pixelSize: 11
                            font.bold: true
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.togglePauseSession()
                        }
                    }

                    // Active Audio Sanctum Pill (Cliamp / Blanket)
                    Rectangle {
                        visible: backend.audioSummaryLabel.length > 0
                        Layout.preferredHeight: 22
                        Layout.preferredWidth: Math.min(260, audioPillText.implicitWidth + 14)
                        color: "#22222c"
                        radius: Math.min(4, theme.radius)
                        border.color: theme.accent
                        border.width: 1

                        Text {
                            id: audioPillText
                            width: parent.width - 14
                            anchors.centerIn: parent
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: backend.audioSummaryLabel
                            color: theme.accent
                            font.pixelSize: 11
                            font.bold: true
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                win.dhyanaTab = "audio";
                                win.dhyanaVisible = true;
                            }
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
                        color: backend.errorMessage.length > 0 ? "#ff6b6b" : "#a8a8b4"
                        font.pixelSize: 12
                    }

                    Text {
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: parent.width * 0.56
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: qsTr("A Add  •  Enter Focus  •  Space Complete  •  B Bank XP  •  M Arcs/Director  •  F Dhyana  •  W Review  •  Shift+R Rest  •  ? Help")
                        color: "#767682"
                        font.pixelSize: 12
                    }
                }
            }
        }

        // Dhyana Time Ledger, Stopwatch & Dual Audio Sanctum Overlay (Cliamp + Blanket)
        Rectangle {
            anchors.fill: parent
            visible: win.dhyanaVisible
            color: "#cc09090c"

            MouseArea {
                anchors.fill: parent
                onClicked: win.dhyanaVisible = false
            }

            Rectangle {
                id: dhyanaCard
                width: Math.min(920, parent.width - 28)
                height: Math.min(680, parent.height - 24)
                anchors.centerIn: parent
                color: "#18181e"
                radius: theme.radius
                border.color: theme.accent
                border.width: 1
                clip: true

                MouseArea {
                    anchors.fill: parent
                }

                ColumnLayout {
                    id: dhyanaLayout
                    anchors.fill: parent
                    anchors.margins: 20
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
                            text: qsTr("Dhyana — Focus, Audio Sanctum & Time Ledger")
                            color: "#f4f4f6"
                            font.pixelSize: 17
                            font.bold: true
                        }

                        // Sync Audio with Dhyana Timer Toggle Pill
                        Rectangle {
                            Layout.preferredHeight: 28
                            Layout.preferredWidth: syncAudioText.implicitWidth + 18
                            color: backend.syncAudioWithDhyana ? theme.accent : "#1e1e26"
                            radius: Math.min(4, theme.radius)
                            border.color: backend.syncAudioWithDhyana ? theme.accent : "#2c2c38"
                            border.width: 1

                            Text {
                                id: syncAudioText
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: backend.syncAudioWithDhyana ? qsTr("● Timer-Audio Sync: ON") : qsTr("○ Timer-Audio Sync: OFF")
                                color: backend.syncAudioWithDhyana ? theme.accentForeground : "#b4b4c0"
                                font.pixelSize: 11
                                font.bold: true
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.syncAudioWithDhyana = !backend.syncAudioWithDhyana
                            }
                        }

                        Button {
                            focusPolicy: Qt.NoFocus
                            text: qsTr("Close")
                            onClicked: win.dhyanaVisible = false
                        }
                    }

                    // Compact Focus Timer & Transport Banner (Always Visible)
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 68
                        color: "#1e1e26"
                        radius: Math.min(4, theme.radius)
                        border.color: backend.dhyanaActive ? (backend.dhyanaOvertime ? "#ffaa5c" : theme.accent) : "#2c2c38"
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 2

                                Text {
                                    textFormat: Text.PlainText
                                    text: backend.dhyanaFormattedTime
                                    color: backend.dhyanaOvertime ? "#ffaa5c" : "#f4f4f6"
                                    font.pixelSize: 22
                                    font.bold: true
                                }

                                Text {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    elide: Text.ElideRight
                                    textFormat: Text.PlainText
                                    text: backend.dhyanaActive
                                          ? ((backend.dhyanaPaused ? qsTr("PAUSED · ") : (backend.dhyanaOvertime ? qsTr("OVERTIME · ") : qsTr("ACTIVE · ")))
                                             + backend.dhyanaTaskTitle)
                                          : qsTr("No active session — start focus timer:")
                                    color: backend.dhyanaActive ? theme.accent : "#8e8e98"
                                    font.pixelSize: 11
                                    font.bold: backend.dhyanaActive
                                }
                            }

                            Flow {
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 6

                                Button {
                                    focusPolicy: Qt.NoFocus
                                    text: qsTr("Focus Quest")
                                    enabled: backend.selectedIndex >= 0
                                    onClicked: backend.startSelectedQuestSession()
                                }
                                Button {
                                    focusPolicy: Qt.NoFocus
                                    text: qsTr("25m")
                                    onClicked: backend.startScreenSession("timed", 25, -1)
                                }
                                Button {
                                    focusPolicy: Qt.NoFocus
                                    text: qsTr("50m")
                                    onClicked: backend.startScreenSession("timed", 50, -1)
                                }
                                Button {
                                    focusPolicy: Qt.NoFocus
                                    text: qsTr("Endless")
                                    onClicked: backend.startScreenSession("endless", 0, -1)
                                }
                                Button {
                                    focusPolicy: Qt.NoFocus
                                    text: backend.dhyanaPaused ? qsTr("Resume") : qsTr("Pause")
                                    enabled: backend.dhyanaActive
                                    onClicked: backend.togglePauseSession()
                                }
                                Button {
                                    visible: backend.dhyanaActive && backend.dhyanaTaskId <= 0 && backend.selectedIndex >= 0
                                    focusPolicy: Qt.NoFocus
                                    text: qsTr("Stop & Assign")
                                    onClicked: backend.stopSession(backend.tasks[backend.selectedIndex].id)
                                }
                                Button {
                                    focusPolicy: Qt.NoFocus
                                    text: qsTr("Stop")
                                    enabled: backend.dhyanaActive
                                    onClicked: backend.stopSession()
                                }
                            }
                        }
                    }

                    // Primary Section Switcher: [ ♫ AUDIO SANCTUM (CLIAMP + BLANKET) ] vs [ ⏱ TIME LEDGER & BREAKDOWN ]
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            color: win.dhyanaTab === "audio" ? "#242432" : "#15151b"
                            radius: Math.min(4, theme.radius)
                            border.color: win.dhyanaTab === "audio" ? theme.accent : "#282834"
                            border.width: 1

                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 8

                                Text {
                                    textFormat: Text.PlainText
                                    text: qsTr("♫ AUDIO SANCTUM (CLIAMP + BLANKET)")
                                    color: win.dhyanaTab === "audio" ? theme.accent : "#a8a8b4"
                                    font.pixelSize: 12
                                    font.bold: true
                                }

                                Text {
                                    visible: backend.audioSummaryLabel.length > 0
                                    textFormat: Text.PlainText
                                    text: "•  " + backend.audioSummaryLabel
                                    color: "#f4f4f6"
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: 220
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.dhyanaTab = "audio"
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            color: win.dhyanaTab === "ledger" ? "#242432" : "#15151b"
                            radius: Math.min(4, theme.radius)
                            border.color: win.dhyanaTab === "ledger" ? theme.accent : "#282834"
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: qsTr("⏱ TIME LEDGER & QUEST BREAKDOWN (%1)").arg(win.fmtInt(backend.recentSessions.length))
                                color: win.dhyanaTab === "ledger" ? theme.accent : "#a8a8b4"
                                font.pixelSize: 12
                                font.bold: true
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.dhyanaTab = "ledger"
                            }
                        }
                    }

                    // =========================================================================
                    // TAB 1: DHYANA AUDIO SANCTUM (Native Dual GUI for CLIAMP + BLANKET)
                    // =========================================================================
                    ColumnLayout {
                        visible: win.dhyanaTab === "audio"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 10

                        // App Switcher Bar: [ CLIAMP PLAYER ] vs [ BLANKET AMBIENT ] (both show live status)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            // Cliamp App Card Button
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 46
                                color: backend.activeAudioApp === "cliamp" ? "#20202c" : "#14141a"
                                radius: Math.min(4, theme.radius)
                                border.color: backend.activeAudioApp === "cliamp" ? theme.accent : "#282834"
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
                                Layout.fillWidth: true
                                Layout.preferredHeight: 122
                                color: "#14141a"
                                radius: Math.min(4, theme.radius)
                                border.color: backend.cliampState === "playing" ? theme.accent : "#282834"
                                border.width: 1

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
                                                text: qsTr("⏮ Prev")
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
                                                text: backend.cliampState === "playing" ? qsTr("⏸ Pause") : qsTr("▶ Play")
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
                                                text: qsTr("⏭ Next")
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
                                                text: qsTr("⏹ Stop")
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
                                        { id: "spotify", label: qsTr("● Spotify Playlists") },
                                        { id: "cliamp",  label: qsTr("📻 Cliamp Radio") },
                                        { id: "local",   label: qsTr("💾 Local / History") }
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
                                        text: backend.cliampLoading ? qsTr("⟳ Loading...") : qsTr("↻ Reload")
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

                                TextField {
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

                                Button {
                                    focusPolicy: Qt.NoFocus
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

                                        TextField {
                                            id: cliampPlaylistFilterInput
                                            Layout.fillWidth: true
                                            placeholderText: qsTr("Search playlists...")
                                            text: backend.cliampPlaylistFilter
                                            font.pixelSize: 12
                                            onTextEdited: backend.cliampPlaylistFilter = text
                                        }

                                        ListView {
                                            id: cliampPlaylistListView
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            clip: true
                                            spacing: 4
                                            model: backend.cliampPlaylists
                                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                            delegate: Rectangle {
                                                width: cliampPlaylistListView.width
                                                height: 40
                                                color: modelData.isSelected ? "#262638" : (plHover.containsMouse ? "#1e1e2a" : "#181820")
                                                radius: Math.min(4, theme.radius)
                                                border.color: modelData.isSelected ? theme.accent : "#24242e"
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
                                                    onClicked: backend.selectCliampPlaylist(modelData.id, modelData.name, modelData.provider, false)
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

                                            TextField {
                                                id: cliampTrackFilterInput
                                                Layout.fillWidth: true
                                                Layout.maximumWidth: 185
                                                Layout.minimumWidth: 100
                                                placeholderText: qsTr("Search songs / artists...")
                                                text: backend.cliampTrackFilter
                                                font.pixelSize: 12
                                                onTextEdited: backend.cliampTrackFilter = text
                                            }

                                            Button {
                                                focusPolicy: Qt.NoFocus
                                                enabled: backend.selectedCliampPlaylistId.length > 0 || backend.selectedCliampPlaylist.length > 0
                                                text: qsTr("▶ Play Playlist")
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
                                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                                delegate: Rectangle {
                                                    width: cliampTrackListView.width
                                                    height: 36
                                                    color: modelData.isPlaying ? "#242434" : (trackHover.containsMouse ? "#1e1e28" : "#181820")
                                                    radius: Math.min(4, theme.radius)
                                                    border.color: modelData.isPlaying ? theme.accent : "#24242e"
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
                                                        onClicked: backend.cliampPlayPlaylistTrack(
                                                            modelData.rawIndex !== undefined ? modelData.rawIndex : (modelData.index - 1),
                                                            modelData.path,
                                                            modelData.title,
                                                            modelData.artist
                                                        )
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

                                        Button {
                                            focusPolicy: Qt.NoFocus
                                            highlighted: backend.blanketPlaying
                                            text: backend.blanketPlaying ? qsTr("⏸ Pause Ambient") : qsTr("▶ Play Ambient")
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

                                        Button {
                                            focusPolicy: Qt.NoFocus
                                            flat: true
                                            text: qsTr("Reset All")
                                            onClicked: backend.blanketResetAll()
                                        }

                                        Button {
                                            focusPolicy: Qt.NoFocus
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

                                ListView {
                                    id: blanketSoundListView
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    clip: true
                                    spacing: 4
                                    model: backend.blanketSounds
                                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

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

                                    delegate: Rectangle {
                                        width: blanketSoundListView.width
                                        height: 36
                                        color: modelData.active ? "#20202c" : "#181820"
                                        radius: Math.min(4, theme.radius)
                                        border.color: modelData.active ? theme.accent : "#24242e"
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
                                                color: modelData.active ? theme.accent : "#22222c"
                                                border.color: modelData.active ? theme.accent : "#343442"
                                                border.width: 1

                                                Text {
                                                    anchors.centerIn: parent
                                                    textFormat: Text.PlainText
                                                    text: modelData.icon
                                                    font.pixelSize: 12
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
                                                Layout.preferredWidth: 120
                                                elide: Text.ElideRight
                                                textFormat: Text.PlainText
                                                text: modelData.title
                                                color: modelData.active ? "#f4f4f6" : "#a8a8b4"
                                                font.pixelSize: 13
                                                font.bold: modelData.active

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

                    // =========================================================================
                    // TAB 2: RECENT DHYANA LEDGER & PER-QUEST TIME BREAKDOWN
                    // =========================================================================
                    ColumnLayout {
                        visible: win.dhyanaTab === "ledger"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("RECENT DHYANA LEDGER")
                            color: "#8e8e98"
                            font.pixelSize: 11
                            font.bold: true
                            font.letterSpacing: 1.2
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: backend.recentSessions
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    color: "#1c1c22"
                                    radius: Math.min(4, theme.radius)

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 8

                                        Text {
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: modelData.taskTitle
                                            color: "#d4d4dc"
                                            font.pixelSize: 12
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: modelData.mode
                                            color: "#767682"
                                            font.pixelSize: 11
                                            font.bold: true
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: modelData.durationLabel
                                            color: theme.accent
                                            font.pixelSize: 12
                                            font.bold: true
                                        }

                                        Rectangle {
                                            Layout.alignment: Qt.AlignVCenter
                                            Layout.preferredHeight: 24
                                            Layout.preferredWidth: 38
                                            color: trimDownArea.containsMouse && trimDownArea.enabled ? "#282834" : "#16161c"
                                            radius: Math.min(4, theme.radius)
                                            border.color: trimDownArea.enabled ? "#2c2c38" : "#1e1e26"
                                            border.width: 1
                                            opacity: trimDownArea.enabled ? 1.0 : 0.4

                                            Text {
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: "-5m"
                                                color: "#d4d4dc"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }

                                            MouseArea {
                                                id: trimDownArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                enabled: (modelData.activeMinutes || 1) > 5
                                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                                onClicked: backend.trimSession(modelData.id, Math.max(1, (modelData.activeMinutes || 6) - 5))
                                            }
                                        }

                                        Rectangle {
                                            Layout.alignment: Qt.AlignVCenter
                                            Layout.preferredHeight: 24
                                            Layout.preferredWidth: 38
                                            color: trimUpArea.containsMouse ? "#282834" : "#16161c"
                                            radius: Math.min(4, theme.radius)
                                            border.color: "#2c2c38"
                                            border.width: 1

                                            Text {
                                                anchors.centerIn: parent
                                                textFormat: Text.PlainText
                                                text: "+5m"
                                                color: "#d4d4dc"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }

                                            MouseArea {
                                                id: trimUpArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: backend.trimSession(modelData.id, (modelData.activeMinutes || 1) + 5)
                                            }
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: backend.recentSessions.length === 0
                                textFormat: Text.PlainText
                                text: qsTr("No completed Dhyana sessions yet")
                                color: "#585864"
                                font.pixelSize: 12
                            }
                        }

                        Text {
                            textFormat: Text.PlainText
                            text: qsTr("PER-QUEST TIME BREAKDOWN")
                            color: "#8e8e98"
                            font.pixelSize: 11
                            font.bold: true
                            font.letterSpacing: 1.1
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: backend.questTimeBreakdown
                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 36
                                    color: "#1c1c22"
                                    radius: Math.min(4, theme.radius)

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 10

                                        Text {
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            text: modelData.title + (modelData.status === "completed" ? qsTr("  [Done]") : "")
                                            color: modelData.status === "completed" ? "#9a9aa6" : "#f4f4f6"
                                            font.pixelSize: 12
                                        }

                                        Text {
                                            textFormat: Text.PlainText
                                            text: qsTr("%1 sess • %2 / ~%3m")
                                                  .arg(win.fmtInt(modelData.sessionCount))
                                                  .arg(modelData.trackedLabel)
                                                  .arg(win.fmtInt(modelData.estimatedMinutes))
                                            color: theme.accent
                                            font.pixelSize: 11
                                            font.bold: true
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: backend.questTimeBreakdown.length === 0
                                textFormat: Text.PlainText
                                text: qsTr("No per-quest time logged yet")
                                color: "#585864"
                                font.pixelSize: 12
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }
                }
            }
        }

        // Phase 2: Main Quest Arcs & System Director Overlay (M)
        Rectangle {
            anchors.fill: parent
            visible: win.questsVisible
            color: "#cc09090c"

            MouseArea {
                anchors.fill: parent
                onClicked: win.questsVisible = false
            }

            Rectangle {
                width: Math.min(680, parent.width - 48)
                height: Math.min(questsOverlayLayout.implicitHeight + 48, parent.height - 32)
                anchors.centerIn: parent
                color: "#18181e"
                radius: theme.radius
                border.color: theme.accent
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
                        Button {
                            focusPolicy: Qt.NoFocus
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

                        Button {
                            focusPolicy: Qt.NoFocus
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

                        Button {
                            focusPolicy: Qt.NoFocus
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

                                        Button {
                                            focusPolicy: Qt.NoFocus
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
        Rectangle {
            anchors.fill: parent
            visible: win.focusPromptTaskId > 0
            color: "#cc09090c"

            MouseArea {
                anchors.fill: parent
                onClicked: win.focusPromptTaskId = -1
            }

            Rectangle {
                width: Math.min(540, parent.width - 48)
                height: Math.min(focusPromptLayout.implicitHeight + 48, parent.height - 32)
                anchors.centerIn: parent
                color: "#18181e"
                radius: theme.radius
                border.color: theme.accent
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

                        Button {
                            Layout.fillWidth: true
                            focusPolicy: Qt.NoFocus
                            highlighted: true
                            text: qsTr("[1] Focused (0% waste)")
                            onClicked: {
                                const tid = win.focusPromptTaskId;
                                win.focusPromptTaskId = -1;
                                backend.completeTaskWithFocus(tid, "tracked", 0);
                            }
                        }

                        Button {
                            Layout.fillWidth: true
                            focusPolicy: Qt.NoFocus
                            text: qsTr("[2] Mixed (25% waste)")
                            onClicked: {
                                const tid = win.focusPromptTaskId;
                                win.focusPromptTaskId = -1;
                                backend.completeTaskWithFocus(tid, "waste_pct", 25);
                            }
                        }

                        Button {
                            Layout.fillWidth: true
                            focusPolicy: Qt.NoFocus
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

                        Button {
                            focusPolicy: Qt.NoFocus
                            text: qsTr("Cancel")
                            onClicked: win.focusPromptTaskId = -1
                        }
                    }
                }
            }
        }

        // Phase 3: Weekly Review, Rank-Up Gate Trials & Skill Mastery Perks Overlay (W)
        Rectangle {
            objectName: "reviewOverlay"
            anchors.fill: parent
            visible: win.reviewVisible
            color: "#cc09090c"

            MouseArea {
                anchors.fill: parent
                onClicked: win.reviewVisible = false
            }

            Rectangle {
                width: Math.min(720, parent.width - 48)
                height: Math.min(reviewOverlayLayout.implicitHeight + 44, parent.height - 32)
                anchors.centerIn: parent
                color: "#18181e"
                radius: theme.radius
                border.color: theme.accent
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

                        Button {
                            focusPolicy: Qt.NoFocus
                            text: qsTr("Export Markdown")
                            onClicked: backend.exportMarkdownJournal("")
                        }

                        Button {
                            focusPolicy: Qt.NoFocus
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

                        Button {
                            focusPolicy: Qt.NoFocus
                            highlighted: !backend.weeklyReview.reflectionSubmitted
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
                            height: 36
                            color: "#1c1c24"
                            radius: Math.min(4, theme.radius)
                            border.color: modelData.eligible ? theme.accent : "#282834"
                            border.width: 1

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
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

                                Button {
                                    visible: modelData.eligible === true
                                    focusPolicy: Qt.NoFocus
                                    highlighted: true
                                    text: qsTr("Start Trial")
                                    onClicked: backend.startRankTrial(modelData.id)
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

                        Button {
                            focusPolicy: Qt.NoFocus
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

                        Button {
                            focusPolicy: Qt.NoFocus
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
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#cc09090c"

            MouseArea {
                anchors.fill: parent
                onClicked: win.helpVisible = false
            }

            Rectangle {
                width: Math.min(640, parent.width - 48)
                height: Math.min(helpLayout.implicitHeight + 48, parent.height - 32)
                anchors.centerIn: parent
                color: "#18181e"
                radius: theme.radius
                border.color: theme.accent
                border.width: 1
                clip: true

                MouseArea {
                    anchors.fill: parent
                }

                ColumnLayout {
                    id: helpLayout
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            text: qsTr("Keyboard Shortcuts & Quest Syntax")
                            color: "#f4f4f6"
                            font.pixelSize: 18
                            font.bold: true
                        }
                        Button {
                            focusPolicy: Qt.NoFocus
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
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Focus new quest input"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Tab"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Autocomplete or cycle @category, !difficulty, ~time, ^deadline, #skill, &arc"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Enter"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Start or pause/resume Dhyana focus timer on selected quest"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "P / F"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Pause/resume active timer (P) or open Dhyana Time Ledger (F)"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "M / Y / N"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Open Main Quest Arcs & Director (M), Accept offer (Y), Dismiss offer (N)"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "W"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Open Weekly Review, Rank-Up Gate Trials, Skill Perks & Markdown Export"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Space / C / B"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Complete selected quest (Space/C) or Bank partial XP from tracked time (B)"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Shift+R"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Toggle today as a Rest Day (preserves 7-day Rhythm)"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Up / Down / J / K"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Select previous or next quest"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "D / Delete"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Delete selected quest"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Ctrl+Z / U"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Undo last completed quest"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "R"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Refresh status and quests"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "?"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Toggle this help overlay"); color: "#d4d4dc"; font.pixelSize: 13 }

                        Text { textFormat: Text.PlainText; text: "Q"; color: theme.accent; font.bold: true; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: qsTr("Quit LevelUp"); color: "#d4d4dc"; font.pixelSize: 13 }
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
                        text: qsTr("Format: Title @category !difficulty ~time ^deadline #skill &arc\n• @academics (INT/FOCUS), @work (MASTERY/CREATIVITY), @health (VITALITY/STRENGTH), @personal (DISCIPLINE/CREATIVITY), @selfgrowth (WISDOM/FOCUS)\n• !easy (15 XP), !med (35 XP), !hard (75 XP), !epic (150 XP)\n• ~15m, ~30m, ~45m, ~1h, ~90m  •  ^today, ^tomorrow, ^fri, ^3d  •  &arc-name links to a Main Quest")
                        color: "#b4b4c0"
                        font.pixelSize: 12
                    }
                }
            }
        }
    }
}
