import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

FocusScope {
    required property var win
    property alias cliampPlaylistFilterInput: cliampPlaylistFilterInput
    property alias cliampPlaylistListView: cliampPlaylistListView
    property alias cliampTrackFilterInput: cliampTrackFilterInput
    property alias cliampTrackListView: cliampTrackListView
    property alias cliampUriInput: cliampUriInput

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
