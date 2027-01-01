import QtQuick
import QtQuick.Controls.Basic
import Memorialise

Item {
    id: page
    signal opened(var recording)

    Text {
        id: heading
        anchors { left: parent.left; top: parent.top; margins: 28 }
        text: library.game !== "" ? library.game : library.kind === "shot" ? qsTr("Shots")
            : library.kind === "session" ? qsTr("Sessions") : qsTr("All recordings")
        color: Theme.text
        font.pixelSize: 26
        font.weight: Font.Bold
    }

    GridView {
        id: grid
        anchors { left: parent.left; right: parent.right; top: heading.bottom; bottom: parent.bottom; leftMargin: 20; rightMargin: 12; topMargin: 16 }
        clip: true
        readonly property int columns: Math.max(1, Math.floor(width / 290))
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round((cellWidth - 16) * 9 / 16) + 76
        model: library
        ScrollBar.vertical: ScrollBar { }

        delegate: AbstractButton {
            id: card
            required property string path
            required property url url
            required property string gameName
            required property bool shot
            required property date time
            required property double size
            required property double duration
            required property url thumbnail
            required property var parts
            width: grid.cellWidth
            height: grid.cellHeight
            padding: 8
            Accessible.name: gameName + ", " + Theme.date(time)
            onClicked: page.opened({ gameName: gameName, time: time, parts: parts })

            contentItem: Column {
                spacing: 9
                Rectangle {
                    width: parent.width
                    height: Math.round(width * 9 / 16)
                    radius: Theme.radius
                    color: Theme.surface
                    border.width: card.hovered || card.visualFocus ? 2 : 0
                    border.color: Theme.accent
                    Image {
                        anchors.fill: parent
                        anchors.margins: 2
                        source: card.thumbnail
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                    Rectangle {
                        visible: card.shot
                        anchors { left: parent.left; top: parent.top; margins: 10 }
                        width: shotLabel.implicitWidth + 16; height: 24; radius: 6
                        color: Theme.accent
                        Text { id: shotLabel; anchors.centerIn: parent; text: qsTr("Shot"); color: Theme.accentText; font.pixelSize: 12; font.weight: Font.Bold }
                    }
                    Rectangle {
                        visible: card.duration > 0
                        anchors { right: parent.right; bottom: parent.bottom; margins: 10 }
                        width: length.implicitWidth + 14; height: 24; radius: 6
                        color: "#cc0f1115"
                        Text { id: length; anchors.centerIn: parent; text: Theme.duration(card.duration); color: Theme.text; font.pixelSize: 12; font.weight: Font.DemiBold }
                    }
                }
                Column {
                    width: parent.width
                    spacing: 3
                    Text { width: parent.width; text: card.gameName; color: Theme.text; font.pixelSize: 14; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    Text { text: Theme.date(card.time) + "  ·  " + Theme.size(card.size)
                                + (card.parts.length > 1 ? "  ·  " + qsTr("Parts: %1").arg(card.parts.length) : ""); color: Theme.muted; font.pixelSize: 12 }
                }
            }
        }
    }

    Text {
        visible: library.count === 0
        anchors.centerIn: parent
        width: 380
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: qsTr("Nothing here yet. Start a game and Memorialise records it.")
        color: Theme.muted
        font.pixelSize: 15
    }
}
