import QtQuick
import QtQuick.Controls.Basic
import Memorialise

Row {
    id: control
    property int value: 0
    spacing: 10
    TextField {
        width: 110
        height: 38
        text: control.value
        color: Theme.text
        font.pixelSize: 15
        inputMethodHints: Qt.ImhDigitsOnly
        validator: IntValidator { bottom: 0; top: 100000 }
        background: Rectangle { radius: 8; color: Theme.raised; border.color: parent.activeFocus ? Theme.accent : Theme.line }
        onTextEdited: if (acceptableInput) control.value = parseInt(text)
    }
    Text { text: "GB"; color: Theme.muted; font.pixelSize: 15; anchors.verticalCenter: parent.verticalCenter }
}
