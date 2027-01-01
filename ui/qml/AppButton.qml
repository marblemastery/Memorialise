import QtQuick
import QtQuick.Controls.Basic
import Memorialise

Button {
    id: control
    property bool primary: false
    property bool danger: false
    focusPolicy: Qt.TabFocus // a click leaves the keys, such as Space, to the page
    implicitHeight: 38
    leftPadding: 16
    rightPadding: 16
    opacity: enabled ? 1 : 0.45
    contentItem: Text {
        text: control.text
        color: control.primary ? Theme.accentText : control.danger ? Theme.recording : Theme.text
        font.pixelSize: 14
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 8
        color: control.primary ? (control.hovered ? Qt.lighter(Theme.accent, 1.1) : Theme.accent)
                               : control.hovered ? Qt.lighter(Theme.raised, 1.2) : Theme.raised
        border.width: control.visualFocus ? 2 : 0
        border.color: Theme.text
    }
}
