import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Memorialise

ApplicationWindow {
    id: window
    width: 1280
    height: 800
    minimumWidth: 1120
    minimumHeight: 600
    visible: true
    title: "Memorialise"
    color: Theme.background

    property string page: "library"
    property var current: null // the recording in the player

    function openRecording(recording) {
        current = recording
        page = "player"
    }
    function show(kind, game) {
        library.kind = kind
        library.game = game
        page = "library"
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 228
            color: Theme.sidebar

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 4

                Text {
                    text: "Memorialise"
                    color: Theme.text
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    Layout.leftMargin: 12
                    Layout.topMargin: 8
                    Layout.bottomMargin: 18
                }
                NavItem {
                    Layout.fillWidth: true
                    text: qsTr("All recordings")
                    current: window.page === "library" && library.kind === "" && library.game === ""
                    onClicked: window.show("", "")
                }
                NavItem {
                    Layout.fillWidth: true
                    text: qsTr("Sessions")
                    current: window.page === "library" && library.kind === "session"
                    onClicked: window.show("session", "")
                }
                NavItem {
                    Layout.fillWidth: true
                    text: qsTr("Shots")
                    current: window.page === "library" && library.kind === "shot"
                    onClicked: window.show("shot", "")
                }
                Text {
                    visible: library.games.length > 0
                    text: qsTr("Games")
                    color: Theme.muted
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    Layout.leftMargin: 12
                    Layout.topMargin: 20
                    Layout.bottomMargin: 2
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 2
                    model: library.games
                    delegate: NavItem {
                        required property string modelData
                        width: ListView.view.width
                        text: modelData
                        current: window.page === "library" && library.game === modelData
                        onClicked: window.show("", modelData)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: statusColumn.implicitHeight + 24
                    radius: Theme.radius
                    color: Theme.surface
                    ColumnLayout {
                        id: statusColumn
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
                        spacing: 8
                        RowLayout {
                            spacing: 8
                            Rectangle {
                                width: 9; height: 9; radius: 5
                                color: backend.status.startsWith("recording") ? Theme.recording
                                     : backend.status === "off" ? Theme.muted : Theme.accent
                            }
                            Text {
                                Layout.fillWidth: true
                                text: backend.status === "off" ? qsTr("Recorder is off")
                                    : backend.status.startsWith("recording") ? qsTr("Recording a game")
                                    : backend.status === "idle" ? qsTr("Waiting for a game") : qsTr("Game found")
                                color: Theme.text
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: backend.settings.limitGb > 0
                                ? qsTr("%1 of %2 GB used").arg(Theme.size(library.totalSize)).arg(backend.settings.limitGb)
                                : qsTr("%1 used, no limit").arg(Theme.size(library.totalSize))
                            color: Theme.muted
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                        Rectangle {
                            visible: backend.settings.limitGb > 0
                            Layout.fillWidth: true
                            height: 4; radius: 2
                            color: Theme.line
                            Rectangle {
                                height: 4; radius: 2
                                width: parent.width * Math.min(1, library.totalSize / (backend.settings.limitGb * 1e9))
                                color: Theme.accent
                            }
                        }
                        AppButton {
                            visible: backend.status === "off"
                            Layout.fillWidth: true
                            text: qsTr("Turn on")
                            onClicked: backend.startRecorder()
                        }
                    }
                }
                NavItem {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    text: qsTr("Settings")
                    current: window.page === "settings"
                    onClicked: window.page = "settings"
                }
            }
        }

        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            sourceComponent: window.page === "player" ? playerPage : window.page === "settings" ? settingsPage : libraryPage
        }
    }

    Component { id: libraryPage; LibraryPage { onOpened: recording => window.openRecording(recording) } }
    Component { id: playerPage; PlayerPage { recording: window.current; onClosed: window.page = "library" } }
    Component { id: settingsPage; SettingsPage { } }

    Timer {
        interval: 5000
        repeat: true
        running: window.visible && window.page === "library"
        onTriggered: library.refresh()
    }

    Popup {
        id: welcome
        modal: true
        closePolicy: Popup.NoAutoClose
        anchors.centerIn: parent
        width: 460
        padding: 28
        visible: backend.firstStart
        background: Rectangle { color: Theme.surface; radius: 14; border.color: Theme.line }
        contentItem: ColumnLayout {
            spacing: 14
            Text {
                text: qsTr("How much disk space may recordings use?")
                color: Theme.text; font.pixelSize: 20; font.weight: Font.Bold
                wrapMode: Text.Wrap; Layout.fillWidth: true
            }
            Text {
                text: qsTr("Above the limit, Memorialise deletes the oldest sessions for good. It never deletes shots.")
                color: Theme.muted; font.pixelSize: 14
                wrapMode: Text.Wrap; Layout.fillWidth: true
            }
            LimitField { id: welcomeLimit; value: backend.settings.limitGb > 0 ? backend.settings.limitGb : 50 }
            Text {
                visible: welcomeLimit.value > 0 && library.totalSize > welcomeLimit.value * 1e9
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.recording
                font.pixelSize: 13
                text: qsTr("Recordings already use %1. Sessions above this limit will be deleted.").arg(Theme.size(library.totalSize))
            }
            RowLayout {
                Layout.topMargin: 6
                spacing: 10
                AppButton { text: qsTr("Set limit"); primary: true; onClicked: backend.save({ limitGb: welcomeLimit.value }) }
                AppButton { text: qsTr("No limit"); onClicked: backend.save({ limitGb: 0 }) }
            }
        }
    }
}
