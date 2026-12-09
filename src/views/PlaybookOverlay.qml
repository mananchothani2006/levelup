import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

FocusScope {
    id: playbookOverlay
    required property var win
    property alias playbookSearchInput: playbookSearchInput
    property alias playbookTitleInput: playbookTitleInput
    property alias playbookBodyInput: playbookBodyInput
    property alias playbookSourceInput: playbookSourceInput
    property alias playbookMinsInput: playbookMinsInput

    anchors.fill: parent
    visible: win.playbookVisible
    focus: visible
    z: 185

    property string kindFilter: "all"       // "all" | "actionable" | "idea" | "pinned"
    property string situationFilter: ""     // "" | "Tamas" | "Rajas" | "Sattva" | "distraction"
    property bool showMuted: false
    property bool addFormVisible: false
    property string addKind: "actionable"
    property string addGuna: "Tamas"
    property var drawnCard: null            // non-null when in focused single-card draw mode

    readonly property var filteredEntries: {
        const list = backend.playbookEntries || [];
        const q = playbookSearchInput.text.trim().toLowerCase();
        const k = kindFilter;
        const sit = situationFilter.toLowerCase();
        let out = [];
        for (let i = 0; i < list.length; ++i) {
            const item = list[i];
            if (item.muted && !showMuted)
                continue;
            if (k === "actionable" && item.kind !== "actionable")
                continue;
            if (k === "idea" && item.kind !== "idea")
                continue;
            if (k === "pinned" && !item.pinned)
                continue;
            if (sit.length > 0) {
                const gunas = (item.gunas || []).join(" ").toLowerCase();
                const tags = (item.tags || []).join(" ").toLowerCase();
                if (gunas.indexOf(sit) < 0 && tags.indexOf(sit) < 0)
                    continue;
            }
            if (q.length > 0) {
                const hay = ((item.title || "") + " " + (item.body || "") + " " + (item.source || "") + " " + (item.tags || []).join(" ")).toLowerCase();
                if (hay.indexOf(q) < 0)
                    continue;
            }
            out.push(item);
        }
        return out;
    }

    function drawRandomCard() {
        const k = (kindFilter === "actionable" || kindFilter === "idea") ? kindFilter : "";
        const g = (situationFilter === "Tamas" || situationFilter === "Rajas" || situationFilter === "Sattva")
                  ? situationFilter
                  : (backend.gunaState === "Tamas" ? "Tamas" : "");
        const prevId = (drawnCard && drawnCard.id) ? drawnCard.id : "";
        const picked = backend.randomPlaybookTip(k, g, prevId);
        if (picked && picked.id) {
            drawnCard = picked;
        }
    }

    function refreshDrawnCard() {
        if (!drawnCard || !drawnCard.id)
            return;
        const list = backend.playbookEntries || [];
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === drawnCard.id) {
                drawnCard = list[i];
                return;
            }
        }
        drawnCard = null;
    }

    function quickActionLabel(item) {
        if (!item) return "";
        if (item.quickActionType === "dhyana" && item.quickActionMinutes > 0)
            return qsTr("Start %1m Dhyana").arg(item.quickActionMinutes);
        if (item.quickActionType === "quest" && (item.quickActionTemplate || "").length > 0)
            return qsTr("+ Add Quest");
        return "";
    }

    Connections {
        target: backend
        function onPlaybookChanged() {
            playbookOverlay.refreshDrawnCard();
        }
    }

    onVisibleChanged: {
        if (visible) {
            addFormVisible = false;
            drawnCard = null;
            playbookSearchInput.text = "";
            forceActiveFocus();
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Tokens.backdrop
    }

    MouseArea {
        anchors.fill: parent
        onClicked: win.closeAllOverlays()
    }

    Rectangle {
        width: Math.min(820, parent.width - 36)
        height: Math.min(620, parent.height - 44)
        anchors.centerIn: parent
        color: Tokens.surface
        radius: Tokens.r
        border.color: Tokens.border
        border.width: 1
        clip: true

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            // Header Row
            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 8

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 8
                        Text {
                            textFormat: Text.PlainText
                            text: Lore.t("playbook")
                            color: Tokens.text
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }
                        LuChip {
                            text: qsTr("%1 entries").arg(playbookOverlay.filteredEntries.length)
                            mono: true
                            textColor: Tokens.textMuted
                        }
                        LuChip {
                            visible: backend.gunaState === "Tamas"
                            text: qsTr("Tamas")
                            mono: true
                            textColor: Tokens.tamas
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: qsTr("Field manual for inertia, distraction & clarity — stay here instead of YouTube")
                        color: Tokens.textMuted
                        font.pixelSize: 12
                    }
                }

                LuButton {
                    primary: playbookOverlay.drawnCard !== null
                    text: playbookOverlay.drawnCard !== null ? qsTr("Draw Another") : qsTr("Draw Random")
                    onClicked: playbookOverlay.drawRandomCard()
                }

                LuGhostButton {
                    text: playbookOverlay.addFormVisible ? qsTr("Cancel") : qsTr("+ Add")
                    onClicked: {
                        playbookOverlay.addFormVisible = !playbookOverlay.addFormVisible;
                        if (playbookOverlay.addFormVisible) {
                            playbookOverlay.drawnCard = null;
                            playbookTitleInput.forceActiveFocus();
                        }
                    }
                }

                LuGhostButton {
                    text: qsTr("Esc")
                    onClicked: win.closeAllOverlays()
                }
            }

            // Inline Add Entry Form
            Rectangle {
                visible: playbookOverlay.addFormVisible
                Layout.fillWidth: true
                Layout.preferredHeight: addFormCol.implicitHeight + 20
                color: Tokens.raised
                radius: Tokens.r
                border.color: Tokens.border
                border.width: 1

                ColumnLayout {
                    id: addFormCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        LuButton {
                            primary: playbookOverlay.addKind === "actionable"
                            text: Lore.t("playbook_act")
                            onClicked: playbookOverlay.addKind = "actionable"
                        }
                        LuButton {
                            primary: playbookOverlay.addKind === "idea"
                            text: Lore.t("playbook_idea")
                            onClicked: playbookOverlay.addKind = "idea"
                        }

                        Item { Layout.fillWidth: true }

                        Repeater {
                            model: ["Tamas", "Rajas", "Sattva", "any"]
                            delegate: LuButton {
                                primary: playbookOverlay.addGuna === modelData
                                text: modelData === "any" ? qsTr("Any Guna") : modelData
                                onClicked: playbookOverlay.addGuna = modelData
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        LuField {
                            id: playbookTitleInput
                            Layout.fillWidth: true
                            placeholderText: qsTr("Short title (e.g., 5-Minute Ugly Draft)")
                        }
                        LuField {
                            id: playbookSourceInput
                            Layout.preferredWidth: 190
                            placeholderText: qsTr("Source (default: Personal)")
                        }
                        LuField {
                            id: playbookMinsInput
                            visible: playbookOverlay.addKind === "actionable"
                            Layout.preferredWidth: 96
                            placeholderText: qsTr("Timer (m)")
                            validator: IntValidator { bottom: 0; top: 180 }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        LuField {
                            id: playbookBodyInput
                            Layout.fillWidth: true
                            placeholderText: playbookOverlay.addKind === "actionable"
                                ? qsTr("Concrete 1–2 sentence protocol you can do right now...")
                                : qsTr("Quote, mental model, or perspective shift...")
                        }
                        LuButton {
                            primary: true
                            text: qsTr("Save")
                            enabled: playbookTitleInput.text.trim().length > 0 && playbookBodyInput.text.trim().length > 0
                            onClicked: {
                                const mins = parseInt(playbookMinsInput.text || "0", 10) || 0;
                                if (backend.addPlaybookEntry(
                                        playbookOverlay.addKind,
                                        playbookTitleInput.text,
                                        playbookBodyInput.text,
                                        playbookSourceInput.text,
                                        playbookOverlay.addGuna,
                                        "",
                                        mins,
                                        "")) {
                                    playbookTitleInput.text = "";
                                    playbookBodyInput.text = "";
                                    playbookSourceInput.text = "";
                                    playbookMinsInput.text = "";
                                    playbookOverlay.addFormVisible = false;
                                }
                            }
                        }
                    }
                }
            }

            // Filter Bar Row 1: Category Tabs + Search
            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 6

                Repeater {
                    model: [
                        { key: "all", label: qsTr("All") },
                        { key: "actionable", label: Lore.t("playbook_act") },
                        { key: "idea", label: Lore.t("playbook_idea") },
                        { key: "pinned", label: qsTr("Pinned") }
                    ]
                    delegate: LuButton {
                        primary: playbookOverlay.kindFilter === modelData.key
                        text: modelData.label
                        onClicked: {
                            playbookOverlay.kindFilter = modelData.key;
                            playbookOverlay.drawnCard = null;
                        }
                    }
                }

                Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                LuField {
                    id: playbookSearchInput
                    Layout.fillWidth: true
                    Layout.minimumWidth: 120
                    Layout.maximumWidth: 220
                    placeholderText: qsTr("Search...")
                    onTextChanged: if (text.length > 0) playbookOverlay.drawnCard = null
                }
            }

            // Filter Bar Row 2: Situation / Guna Chips
            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 6

                Text {
                    textFormat: Text.PlainText
                    text: qsTr("State:")
                    color: Tokens.textMuted
                    font.pixelSize: 11
                }

                Repeater {
                    model: [
                        { key: "", label: qsTr("Any") },
                        { key: "Tamas", label: qsTr("Tamas") },
                        { key: "distraction", label: qsTr("Distracted") },
                        { key: "overwhelmed", label: qsTr("Overwhelmed") },
                        { key: "Rajas", label: qsTr("Rajas") }
                    ]
                    delegate: LuButton {
                        implicitHeight: 24
                        primary: playbookOverlay.situationFilter === modelData.key
                        text: modelData.label
                        onClicked: {
                            playbookOverlay.situationFilter = modelData.key;
                            playbookOverlay.drawnCard = null;
                        }
                    }
                }

                Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }
            }

            // Focused Single-Card Draw View (anti-doomscroll mode)
            Rectangle {
                visible: playbookOverlay.drawnCard !== null
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: Tokens.raised
                radius: Tokens.r
                border.color: Tokens.accent
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 28
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        LuChip {
                            text: (playbookOverlay.drawnCard && playbookOverlay.drawnCard.kind === "actionable")
                                  ? Lore.t("playbook_act").toUpperCase()
                                  : Lore.t("playbook_idea").toUpperCase()
                            mono: true
                            textColor: (playbookOverlay.drawnCard && playbookOverlay.drawnCard.kind === "actionable")
                                       ? Tokens.accent : Tokens.textSecondary
                        }
                        LuChip {
                            visible: playbookOverlay.drawnCard && (playbookOverlay.drawnCard.source || "").length > 0
                            text: playbookOverlay.drawnCard ? (playbookOverlay.drawnCard.source || "") : ""
                            textColor: Tokens.textMuted
                        }
                        Item { Layout.fillWidth: true }
                        LuGhostButton {
                            text: qsTr("Back to List")
                            onClicked: playbookOverlay.drawnCard = null
                        }
                    }

                    Item { Layout.fillHeight: true }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: playbookOverlay.drawnCard ? (playbookOverlay.drawnCard.title || "") : ""
                        color: Tokens.text
                        font.pixelSize: 22
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: playbookOverlay.drawnCard ? (playbookOverlay.drawnCard.body || "") : ""
                        color: Tokens.textSecondary
                        font.pixelSize: 15
                        lineHeight: 1.45
                    }

                    Item { Layout.fillHeight: true }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        LuButton {
                            visible: playbookOverlay.quickActionLabel(playbookOverlay.drawnCard).length > 0
                            primary: true
                            text: playbookOverlay.quickActionLabel(playbookOverlay.drawnCard)
                            onClicked: {
                                if (playbookOverlay.drawnCard && backend.applyPlaybookQuickAction(playbookOverlay.drawnCard.id)) {
                                    win.closeAllOverlays();
                                }
                            }
                        }

                        LuButton {
                            text: qsTr("Draw Another")
                            onClicked: playbookOverlay.drawRandomCard()
                        }

                        Item { Layout.fillWidth: true }

                        LuGhostButton {
                            text: (playbookOverlay.drawnCard && playbookOverlay.drawnCard.pinned) ? qsTr("Unpin") : qsTr("Pin")
                            onClicked: if (playbookOverlay.drawnCard) backend.togglePinPlaybookEntry(playbookOverlay.drawnCard.id)
                        }

                        LuGhostButton {
                            text: qsTr("Mute")
                            onClicked: {
                                if (playbookOverlay.drawnCard) {
                                    backend.toggleMutePlaybookEntry(playbookOverlay.drawnCard.id);
                                    playbookOverlay.drawRandomCard();
                                }
                            }
                        }
                    }
                }
            }

            // Scrollable Card List
            ListView {
                id: playbookListView
                visible: playbookOverlay.drawnCard === null
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Layout.fillHeight: true
                clip: true
                spacing: 8
                model: playbookOverlay.filteredEntries
                ScrollBar.vertical: LuScrollBar {}

                delegate: Rectangle {
                    width: ListView.view.width - 12
                    height: cardCol.implicitHeight + 22
                    color: Tokens.raised
                    radius: Tokens.r
                    border.color: modelData.pinned ? Tokens.accent : Tokens.border
                    border.width: 1
                    opacity: modelData.muted ? 0.55 : 1.0

                    // 2px left accent rule for actionables vs muted for ideas
                    Rectangle {
                        width: 2
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.topMargin: 8
                        anchors.bottomMargin: 8
                        anchors.leftMargin: 6
                        radius: 1
                        color: modelData.kind === "actionable" ? Tokens.accent : Tokens.textMuted
                    }

                    ColumnLayout {
                        id: cardCol
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 12
                        anchors.topMargin: 10
                        anchors.bottomMargin: 10
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 8

                            LuChip {
                                text: modelData.kind === "actionable"
                                      ? Lore.t("playbook_act").toUpperCase()
                                      : Lore.t("playbook_idea").toUpperCase()
                                mono: true
                                textColor: modelData.kind === "actionable" ? Tokens.accent : Tokens.textMuted
                            }

                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: (modelData.pinned ? "★ " : "") + (modelData.title || "")
                                color: Tokens.text
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }

                            Text {
                                Layout.maximumWidth: 200
                                elide: Text.ElideRight
                                textFormat: Text.PlainText
                                text: modelData.source || ""
                                color: Tokens.textMuted
                                font.pixelSize: 11
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                            text: modelData.body || ""
                            color: Tokens.textSecondary
                            font.pixelSize: 13
                            lineHeight: 1.35
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 6

                            Repeater {
                                model: (modelData.gunas || []).concat(modelData.tags || []).slice(0, 3)
                                delegate: LuChip {
                                    text: modelData
                                    mono: true
                                    textColor: modelData === "Tamas" ? Tokens.tamas : Tokens.textMuted
                                }
                            }

                            Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

                            LuButton {
                                visible: playbookOverlay.quickActionLabel(modelData).length > 0
                                primary: true
                                text: playbookOverlay.quickActionLabel(modelData)
                                onClicked: {
                                    if (backend.applyPlaybookQuickAction(modelData.id)) {
                                        win.closeAllOverlays();
                                    }
                                }
                            }

                            LuGhostButton {
                                text: modelData.pinned ? qsTr("Unpin") : qsTr("Pin")
                                onClicked: backend.togglePinPlaybookEntry(modelData.id)
                            }

                            LuGhostButton {
                                text: modelData.muted ? qsTr("Unmute") : qsTr("Mute")
                                onClicked: backend.toggleMutePlaybookEntry(modelData.id)
                            }

                            LuGhostButton {
                                visible: modelData.custom === true
                                text: "×"
                                onClicked: backend.deletePlaybookEntry(modelData.id)
                            }
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: playbookOverlay.filteredEntries.length === 0
                    textFormat: Text.PlainText
                    text: qsTr("No Playbook entries match this filter")
                    color: Tokens.textMuted
                    font.pixelSize: 13
                }
            }

            // Footer hint row
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: backend.mounaEnabled
                          ? qsTr("Mouna active — Tamas dashboard nudges are silenced")
                          : qsTr("Tamas state surfaces a random tip on the dashboard automatically")
                    color: Tokens.textMuted
                    font.pixelSize: 11
                }
                LuGhostButton {
                    text: playbookOverlay.showMuted ? qsTr("Hide Muted") : qsTr("Show Muted")
                    onClicked: playbookOverlay.showMuted = !playbookOverlay.showMuted
                }
            }
        }
    }
}
