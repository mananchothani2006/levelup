import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

FocusScope {
    required property var win
    property var quickAddBar: null
    property var headerArcsBtn: null
    property var headerDhyanaBtn: null
    property var headerReviewBtn: null
    property var directorStripCard: null
    property var headerNadaBtn: null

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
