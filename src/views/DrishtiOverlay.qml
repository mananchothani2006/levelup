import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Rectangle {
    required property var win
    property alias drishtiFilterInput: drishtiFilterInput
    property alias drishtiNameInput: drishtiNameInput
    property alias drishtiQueryInput: drishtiQueryInput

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
