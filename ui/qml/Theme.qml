pragma Singleton
import QtQuick

QtObject {
    readonly property color background: "#0f1115"
    readonly property color sidebar: "#14171d"
    readonly property color surface: "#1b1f27"
    readonly property color raised: "#262b36"
    readonly property color line: "#2c323e"
    readonly property color text: "#eceff4"
    readonly property color muted: "#929bab"
    readonly property color accent: "#f5a524" // shots and the selected part
    readonly property color accentText: "#1a1204"
    readonly property color recording: "#f0484f"
    readonly property int radius: 10

    function duration(ms) {
        const total = Math.max(0, Math.floor(ms / 1000))
        const h = Math.floor(total / 3600), m = Math.floor(total / 60) % 60, s = total % 60
        const two = n => String(n).padStart(2, "0")
        return h > 0 ? h + ":" + two(m) + ":" + two(s) : m + ":" + two(s)
    }
    function date(time) {
        return time.toLocaleString(Qt.locale(qsTr("en_GB", "locale for dates")), "d MMM yyyy, hh:mm")
    }
    function size(bytes) {
        return bytes >= 1e9 ? (bytes / 1e9).toFixed(1) + " GB" : Math.max(1, Math.round(bytes / 1e6)) + " MB"
    }
}
