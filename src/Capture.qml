import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"
import "components/QuestSyntax.js" as QuestSyntax

ApplicationWindow {
    id: captureWin
    width: 620
    height: captureCard.implicitHeight
    visible: true
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    title: qsTr("LevelUp Capture")

    // Position bottom-center like a macOS dock / Spotlight bar
    x: Screen.desktopAvailableLeft + Math.round((Screen.desktopAvailableWidth - width) / 2)
    y: Screen.desktopAvailableTop + Screen.desktopAvailableHeight - height - 48

    property string mode: "add" // "add" | "log" | "focus"
    property bool _closing: false

    Component.onCompleted: {
        captureInput.forceActiveFocus();
    }

    onActiveChanged: {
        if (!active && !_closing) {
            closeCapture();
        }
    }

    function closeCapture() {
        if (_closing) return;
        _closing = true;
        Qt.quit();
    }

    function submit(overrideMode) {
        const m = overrideMode || mode;
        const spec = captureInput.text.trim();
        if (m === "focus" && spec.length === 0) {
            backend.startScreenSession("timed", 25, -1);
            closeCapture();
            return;
        }
        if (spec.length === 0) return;

        let ok = false;
        if (m === "log") {
            ok = backend.logCompletedTask(spec);
        } else if (m === "focus") {
            ok = backend.addTask(spec);
            if (ok && backend.tasks && backend.tasks.length > 0) {
                // Newly added task may be anywhere in urgency sort; find newest by highest id
                let newestId = -1;
                for (let i = 0; i < backend.tasks.length; i++) {
                    const tid = backend.tasks[i].id;
                    if (tid > newestId) newestId = tid;
                }
                if (newestId > 0)
                    backend.startQuestSession(newestId);
            }
        } else {
            ok = backend.addTask(spec);
        }

        if (ok)
            closeCapture();
    }

    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: captureWin.closeCapture()
    }

    Shortcut {
        sequence: "Ctrl+Return"
        context: Qt.ApplicationShortcut
        onActivated: captureWin.submit("log")
    }

    Shortcut {
        sequence: "Alt+Return"
        context: Qt.ApplicationShortcut
        onActivated: captureWin.submit("focus")
    }

    Rectangle {
        id: captureCard
        width: captureWin.width
        implicitHeight: captureCol.implicitHeight + 28
        color: Tokens.raised
        radius: Math.max(Tokens.r, 10)
        border.color: Tokens.accent
        border.width: 1

        ColumnLayout {
            id: captureCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 10

            // Spotlight Input Row
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    width: 28
                    height: 28
                    radius: 7
                    color: Tokens.surface
                    border.color: Tokens.border
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "⚡"
                        color: Tokens.accent
                        font.pixelSize: 14
                    }
                }

                Item {
                    Layout.fillWidth: true
                    implicitHeight: captureInput.implicitHeight

                    TextField {
                        id: captureInput
                        anchors.fill: parent
                        color: Tokens.text
                        font.pixelSize: 15
                        background: Item {}
                        onAccepted: captureWin.submit()
                        Keys.onTabPressed: function(event) {
                            event.accepted = true;
                            const next = QuestSyntax.applyTabCompletion(captureInput.text, backend, Lore.isFull);
                            if (next !== captureInput.text) {
                                captureInput.text = next;
                                captureInput.cursorPosition = captureInput.text.length;
                            }
                        }
                    }

                    Text {
                        id: captureGhost
                        anchors.verticalCenter: captureInput.verticalCenter
                        anchors.left: captureInput.left
                        anchors.leftMargin: captureInput.text.length === 0 ? 2 : Math.round(captureInput.cursorRectangle.x + 2)
                        anchors.right: parent.right
                        elide: Text.ElideRight
                        visible: text.length > 0 && (captureInput.text.length === 0 || captureInput.cursorPosition === captureInput.text.length) && captureInput.cursorRectangle.x < parent.width - 24
                        color: Tokens.textMuted
                        font: captureInput.font
                        text: QuestSyntax.computeGhostText(captureInput.text, backend, Lore.isFull, qsTr("Quest title..."))
                    }
                }

                LuGhostButton {
                    text: captureWin.mode === "add" ? qsTr("Add [↵]")
                         : (captureWin.mode === "log" ? qsTr("Log [↵]") : qsTr("Focus [↵]"))
                    onClicked: captureWin.submit()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Tokens.border
            }

            // Live Hint + Mode Pills
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: {
                        const hint = backend.suggestionHintForInput(captureInput.text);
                        if (hint && hint.length > 0)
                            return hint;
                        return qsTr("Enter: Add  ·  Ctrl+Enter: Log Done  ·  Alt+Enter: Add & Focus  ·  Esc: Close");
                    }
                    color: Tokens.textMuted
                    font.pixelSize: 11
                }

                LuGhostButton {
                    text: qsTr("Add")
                    onClicked: captureWin.mode = "add"
                }
                LuGhostButton {
                    text: qsTr("Log")
                    onClicked: captureWin.mode = "log"
                }
                LuGhostButton {
                    text: qsTr("Focus")
                    onClicked: captureWin.mode = "focus"
                }
            }
        }
    }
}
