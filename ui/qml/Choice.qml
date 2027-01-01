import QtQuick
import Memorialise

// A row of options of which one is chosen. options: [{ text, value }]
Row {
    id: control
    property var options: []
    property var value
    signal chosen(var value)
    spacing: 6
    Repeater {
        model: control.options
        AppButton {
            required property var modelData
            text: modelData.text
            primary: modelData.value === control.value
            onClicked: control.chosen(modelData.value)
        }
    }
}
