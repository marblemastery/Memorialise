import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtMultimedia
import Memorialise

Item {
    id: page
    property var recording
    signal closed()

    // A session has several files when the game window changed its size. Each is played and cut on its own.
    property int part: 0
    readonly property var file: recording.parts[part]

    property real from: 0
    property real to: 0
    readonly property real length: player.duration > 0 ? player.duration : file.duration
    property string message: ""
    property string resultFile: ""

    onLengthChanged: if (to === 0 || to > length) to = length
    Component.onCompleted: { to = length; player.play(); forceActiveFocus() }

    function openPart(index) {
        part = index
        from = 0
        to = file.duration
        player.play()
    }
    function toggle() {
        if (player.playbackState === MediaPlayer.PlayingState) player.pause()
        else player.play()
    }
    Keys.onSpacePressed: toggle()
    Keys.onLeftPressed: player.position = Math.max(0, player.position - 5000)
    Keys.onRightPressed: player.position = Math.min(length, player.position + 5000)
    Keys.onEscapePressed: page.closed()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_I) from = Math.min(player.position, to - 100)
        else if (event.key === Qt.Key_O) to = Math.max(player.position, from + 100)
    }

    MediaPlayer {
        id: player
        source: page.file.url
        audioOutput: AudioOutput { volume: volume.value }
        videoOutput: video
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.EndOfMedia && page.part + 1 < page.recording.parts.length)
                Qt.callLater(page.openPart, page.part + 1)
        }
        onErrorOccurred: (error, text) => page.message = text
    }
    Connections {
        target: library
        function onJobFinished(ok, file, message) {
            page.resultFile = file
            page.message = ok ? qsTr("Saved as %1").arg(file.split("/").pop()) : qsTr("Failed: %1").arg(message)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 14

        RowLayout {
            spacing: 14
            AppButton { text: "←"; Accessible.name: qsTr("Back"); onClicked: page.closed() }
            Column {
                Layout.fillWidth: true
                Text { width: parent.width; elide: Text.ElideRight; text: page.recording.gameName; color: Theme.text; font.pixelSize: 20; font.weight: Font.Bold }
                Text { text: Theme.date(page.recording.time); color: Theme.muted; font.pixelSize: 13 }
            }
            RowLayout {
                visible: page.recording.parts.length > 1
                spacing: 6
                AppButton { text: "‹"; Accessible.name: qsTr("Previous part"); enabled: page.part > 0; onClicked: page.openPart(page.part - 1) }
                Text {
                    text: qsTr("Part %1 of %2").arg(page.part + 1).arg(page.recording.parts.length)
                    color: Theme.text; font.pixelSize: 13
                }
                AppButton { text: "›"; Accessible.name: qsTr("Next part"); enabled: page.part + 1 < page.recording.parts.length; onClicked: page.openPart(page.part + 1) }
            }
            AppButton { text: qsTr("Show folder"); onClicked: library.showInFolder(page.file.path) }
            AppButton { text: qsTr("Delete"); danger: true; onClicked: confirmDelete.open() }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "black"
            radius: Theme.radius
            VideoOutput { id: video; anchors.fill: parent }
            TapHandler { onTapped: page.toggle() }
        }

        RowLayout {
            spacing: 14
            AppButton {
                Layout.preferredWidth: 92
                text: player.playbackState === MediaPlayer.PlayingState ? qsTr("Pause") : qsTr("Play")
                onClicked: page.toggle()
            }
            Text {
                text: Theme.duration(player.position) + " / " + Theme.duration(page.length)
                color: Theme.text; font.pixelSize: 14
            }
            Item { Layout.fillWidth: true }
            Text { visible: player.audioTracks.length > 1; text: qsTr("Listen to"); color: Theme.muted; font.pixelSize: 13 }
            Choice {
                visible: player.audioTracks.length > 1
                readonly property var names: player.audioTracks.length === 4
                    ? [qsTr("Mix"), qsTr("Game"), qsTr("Mic"), qsTr("Discord")]
                    : player.audioTracks.length === 3 ? [qsTr("Mix"), qsTr("Game"), qsTr("Discord")] : [] // microphone off
                options: player.audioTracks.map((track, i) => ({ text: names[i] || String(i + 1), value: i }))
                value: Math.max(0, player.activeAudioTrack)
                onChosen: value => player.activeAudioTrack = value
            }
            Slider { id: volume; focusPolicy: Qt.TabFocus; from: 0; to: 1; value: 0.8; Layout.preferredWidth: 110; Accessible.name: qsTr("Volume") }
        }

        // The accent frame is the part that will be saved.
        Item {
            id: timeline
            Layout.fillWidth: true
            height: 56
            readonly property real usable: width - 24
            function xOf(ms) { return 12 + (page.length > 0 ? ms / page.length * usable : 0) }
            function msAt(x) { return Math.max(0, Math.min(1, (x - 12) / usable)) * page.length }

            Rectangle { x: 12; width: timeline.usable; height: parent.height; radius: 8; color: Theme.surface }
            Rectangle {
                x: timeline.xOf(page.from); width: timeline.xOf(page.to) - x; height: parent.height
                color: "#33f5a524"; border.color: Theme.accent; border.width: 2
            }
            MouseArea {
                anchors.fill: parent
                function seek(mouse) { player.position = timeline.msAt(mouse.x) }
                onPressed: mouse => seek(mouse)
                onPositionChanged: mouse => seek(mouse)
            }
            Rectangle { x: timeline.xOf(player.position) - 1; width: 2; height: parent.height; color: Theme.text }
            Repeater {
                model: 2
                Rectangle {
                    id: handle
                    required property int index
                    readonly property bool start: index === 0
                    x: start ? timeline.xOf(page.from) - 12 : timeline.xOf(page.to)
                    width: 12; height: timeline.height; radius: 4
                    color: Theme.accent
                    Rectangle { anchors.centerIn: parent; width: 2; height: 18; color: Theme.accentText }
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -5
                        cursorShape: Qt.SizeHorCursor
                        preventStealing: true
                        onPositionChanged: mouse => {
                            const time = timeline.msAt(mapToItem(timeline, mouse.x, 0).x)
                            if (handle.start) page.from = Math.min(time, page.to - 500)
                            else page.to = Math.max(time, page.from + 500)
                            player.position = handle.start ? page.from : page.to
                        }
                    }
                }
            }
        }

        RowLayout {
            spacing: 12
            Text {
                text: qsTr("Selected: %1").arg(Theme.duration(page.to - page.from))
                color: Theme.text; font.pixelSize: 14
            }
            CheckBox {
                id: exact
                focusPolicy: Qt.TabFocus
                text: qsTr("Exact cut (slower)")
                indicator: Rectangle {
                    width: 20; height: 20; radius: 5; y: (exact.height - height) / 2
                    color: exact.checked ? Theme.accent : Theme.raised
                    border.color: exact.visualFocus ? Theme.text : Theme.line
                    Text { anchors.centerIn: parent; visible: exact.checked; text: "✓"; color: Theme.accentText; font.pixelSize: 14; font.weight: Font.Bold }
                }
                contentItem: Text { text: exact.text; color: Theme.muted; font.pixelSize: 13; leftPadding: exact.indicator.width + 8; verticalAlignment: Text.AlignVCenter }
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Without this, the clip can start up to 2 seconds early.")
            }
            Text {
                Layout.fillWidth: true
                text: library.working ? qsTr("Working…") : page.message
                color: Theme.muted; font.pixelSize: 13; elide: Text.ElideMiddle
                horizontalAlignment: Text.AlignRight
            }
            AppButton { visible: page.resultFile !== "" && !library.working; text: qsTr("Show file"); onClicked: library.showInFolder(page.resultFile) }
            AppButton { text: qsTr("Export for Discord"); enabled: !library.working; onClicked: exportPopup.open() }
            AppButton { text: qsTr("Save clip"); primary: true; enabled: !library.working; onClicked: library.trim(page.file.path, page.from, page.to, exact.checked) }
        }
    }

    Popup {
        id: exportPopup
        modal: true
        anchors.centerIn: parent
        width: 440
        padding: 24
        property int megabytes: 10
        background: Rectangle { color: Theme.surface; radius: 14; border.color: Theme.line }
        contentItem: ColumnLayout {
            spacing: 14
            Text { text: qsTr("Export for Discord"); color: Theme.text; font.pixelSize: 18; font.weight: Font.Bold }
            Text {
                Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.muted; font.pixelSize: 14
                text: qsTr("Saves the selected part as MP4 with all sound in one track. The picture gets simpler the longer the clip is.")
            }
            Choice {
                options: [10, 25, 50, 100].map(mb => ({ text: mb + " MB", value: mb }))
                value: exportPopup.megabytes
                onChosen: value => exportPopup.megabytes = value
            }
            AppButton {
                text: qsTr("Export"); primary: true
                onClicked: { library.exportForSharing(page.file.path, page.from, page.to, exportPopup.megabytes); exportPopup.close() }
            }
        }
    }
    Popup {
        id: confirmDelete
        modal: true
        anchors.centerIn: parent
        width: 400
        padding: 24
        background: Rectangle { color: Theme.surface; radius: 14; border.color: Theme.line }
        contentItem: ColumnLayout {
            spacing: 14
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Move this recording to the trash?"); color: Theme.text; font.pixelSize: 18; font.weight: Font.Bold }
            RowLayout {
                spacing: 10
                AppButton {
                    text: qsTr("Move to trash"); danger: true
                    onClicked: {
                        player.stop()
                        if (library.moveToTrash(page.recording.parts.map(p => p.path))) page.closed()
                        else { confirmDelete.close(); page.message = qsTr("The file could not be moved to the trash.") }
                    }
                }
                AppButton { text: qsTr("Cancel"); onClicked: confirmDelete.close() }
            }
        }
    }
}
