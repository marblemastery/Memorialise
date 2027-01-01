import QtQuick
import QtQuick.Controls.Basic
import Memorialise

AbstractButton {
    id: control
    property bool current: false
    implicitHeight: 36
    leftPadding: 12
    rightPadding: 12
    contentItem: Text {
        text: control.text
        color: control.current ? Theme.text : Theme.muted
        font.pixelSize: 14
        font.weight: control.current ? Font.DemiBold : Font.Normal
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 8
        color: control.current ? Theme.raised : control.hovered ? Theme.surface : "transparent"
        border.width: control.visualFocus ? 2 : 0
        border.color: Theme.accent
    }
}
