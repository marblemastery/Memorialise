import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Memorialise

Flickable {
    id: page
    contentHeight: column.implicitHeight + 56
    clip: true

    component Setting: ColumnLayout {
        property string title
        property string hint
        spacing: 6
        Layout.fillWidth: true
        Text { text: parent.title; color: Theme.text; font.pixelSize: 15; font.weight: Font.DemiBold }
        Text { visible: text !== ""; text: parent.hint; color: Theme.muted; font.pixelSize: 13; wrapMode: Text.Wrap; Layout.fillWidth: true; Layout.bottomMargin: 4 }
    }

    ColumnLayout {
        id: column
        x: 28; y: 28
        width: Math.min(page.width - 56, 680)
        spacing: 26

        Text { text: qsTr("Settings"); color: Theme.text; font.pixelSize: 26; font.weight: Font.Bold }

        Setting {
            title: qsTr("Disk limit")
            hint: qsTr("Above the limit, the oldest sessions are deleted for good. Shots are never deleted. 0 means no limit.")
            RowLayout {
                spacing: 12
                LimitField { id: limit; value: backend.settings.limitGb }
                AppButton {
                    text: qsTr("Set limit")
                    enabled: limit.value !== backend.settings.limitGb
                    onClicked: backend.save({ limitGb: limit.value })
                }
            }
            Text {
                visible: limit.value > 0 && library.totalSize > limit.value * 1e9
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.recording
                font.pixelSize: 13
                text: qsTr("Recordings already use %1. Sessions above this limit will be deleted.").arg(Theme.size(library.totalSize))
            }
        }
        Setting {
            title: qsTr("Resolution")
            hint: qsTr("A lower resolution takes less space. Small windows are never enlarged.")
            Choice {
                options: [{ text: qsTr("As in the game"), value: 0 }].concat([1440, 1080, 720, 480].map(h => ({ text: h + "p", value: h })))
                value: backend.settings.maxHeight
                onChosen: value => backend.save({ maxHeight: value })
            }
        }
        Setting {
            title: qsTr("Frames per second")
            Choice {
                options: [30, 60, 120].map(n => ({ text: String(n), value: n }))
                value: backend.settings.fps
                onChosen: value => backend.save({ fps: value })
            }
        }
        Setting {
            title: qsTr("Shot length")
            hint: qsTr("How much of the game a shot saves when you press the shortcut.")
            Choice {
                options: [15, 30, 60, 120, 300].map(s => ({ text: s < 60 ? s + " s" : s / 60 + " min", value: s }))
                value: backend.settings.replaySeconds
                onChosen: value => backend.save({ replaySeconds: value })
            }
        }
        Setting {
            title: qsTr("Microphone")
            Choice {
                options: [{ text: qsTr("Record"), value: true }, { text: qsTr("Do not record"), value: false }]
                value: backend.settings.microphone
                onChosen: value => backend.save({ microphone: value })
            }
        }
        Setting {
            title: qsTr("Language")
            Choice {
                options: [{ text: qsTr("System"), value: "" }, { text: "Polski", value: "pl" }, { text: "English", value: "en" }]
                value: backend.settings.language
                onChosen: value => backend.save({ language: value })
            }
        }
        Text {
            Layout.fillWidth: true
            text: qsTr("Changes apply from the next recording. Recordings are saved in %1.").arg(backend.settings.outputDir)
            color: Theme.muted; font.pixelSize: 13; wrapMode: Text.Wrap
        }
    }
}
