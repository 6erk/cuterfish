// Huge transparent liquid-glass clock for the lock screen.
// The digits are clear glass: the wallpaper shows through them. Layered
// translucent bands (thin rim, clear body, top gloss, lower reflection) make
// the glass depth without solid fills. Numeral size follows the clock width.
import QtQuick 2.15

Item {
    id: root

    property string clockFormat: "hh:mm"
    property bool showClock: true
    property date now: new Date()
    readonly property string timeText: Qt.formatTime(now, clockFormat)
    readonly property string dateText: root.formatDate(now)
    readonly property real stretch: 1.16

    visible: showClock

    Timer {
        interval: 500
        running: root.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: root.now = new Date()
    }

    function formatDate(d) {
        var days = ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"];
        var months = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"];
        return days[d.getDay()] + ", " + d.getDate() + " " + months[d.getMonth()];
    }

    TextMetrics {
        id: timeMetrics
        font.family: "Inter"
        font.weight: Font.Black
        font.pixelSize: 100
        font.letterSpacing: -2
        text: root.timeText
    }

    // Fit the glyphs to the clock width. Inter Black numerals are about 0.75 em
    // tall in ink; their top sits about 0.29 em below the line-box top.
    readonly property real pixelSize: Math.max(30, Math.floor(root.width / Math.max(0.5, timeMetrics.advanceWidth / 100.0)))
    readonly property real glyphHeight: Math.round(root.pixelSize * 0.75)
    readonly property real timeHeight: Math.round(root.glyphHeight * root.stretch)
    readonly property real inkTopOffset: root.pixelSize * 0.226
    readonly property real textY: Math.round((root.timeHeight - root.glyphHeight) / 2 - root.inkTopOffset)
    readonly property real dateSize: Math.round(Math.max(14, Math.min(22, root.width * 0.016)))
    readonly property real dateGap: Math.round(Math.max(6, root.pixelSize * 0.025))

    implicitHeight: Math.round(dateLabel.height + dateGap + timeHeight)
    height: implicitHeight

    Text {
        id: dateLabel
        anchors.horizontalCenter: parent.horizontalCenter
        y: 0
        text: root.dateText
        color: Qt.rgba(1, 1, 1, 0.94)
        font.family: "Inter"
        font.pixelSize: root.dateSize
        font.weight: Font.DemiBold
        font.letterSpacing: 0.4
        style: Text.Raised
        styleColor: Qt.rgba(0, 0, 0, 0.35)
    }

    // Glass numerals. Glyph ink fills the item: top at 0, bottom at height.
    Item {
        id: timeItem
        x: 0
        y: dateLabel.height + root.dateGap
        width: parent.width
        height: root.timeHeight
        transform: Scale {
            origin.x: timeItem.width / 2
            origin.y: timeItem.height / 2
            yScale: root.stretch
        }

        // Soft drop shadow that lifts the glass off the wallpaper.
        Text {
            x: 0
            y: root.textY + Math.max(4, Math.round(root.pixelSize * 0.030))
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.timeText
            color: "#000000"
            opacity: 0.26
            font.family: "Inter"
            font.weight: Font.Black
            font.pixelSize: root.pixelSize
            font.letterSpacing: -2
        }

        // Thin bright rim around each glyph.
        Text {
            x: 0
            y: root.textY
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.timeText
            color: "transparent"
            style: Text.Outline
            styleColor: Qt.rgba(1, 1, 1, 0.52)
            font.family: "Inter"
            font.weight: Font.Black
            font.pixelSize: root.pixelSize
            font.letterSpacing: -2
        }

        // Clear glass body: the wallpaper stays visible through the digits.
        Text {
            x: 0
            y: root.textY
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.timeText
            color: Qt.rgba(0.95, 1.0, 0.98, 0.15)
            font.family: "Inter"
            font.weight: Font.Black
            font.pixelSize: root.pixelSize
            font.letterSpacing: -2
        }

        // Upper gloss band: covers the top 46% of the digits.
        Item {
            x: 0
            y: 0
            width: parent.width
            height: Math.round(parent.height * 0.46)
            clip: true

            Text {
                x: 0
                y: root.textY - parent.y
                width: timeItem.width
                horizontalAlignment: Text.AlignHCenter
                text: root.timeText
                color: Qt.rgba(1, 1, 1, 0.24)
                font.family: "Inter"
                font.weight: Font.Black
                font.pixelSize: root.pixelSize
                font.letterSpacing: -2
            }
        }

        // Brighter lip at the very top of the gloss.
        Item {
            x: 0
            y: 0
            width: parent.width
            height: Math.round(parent.height * 0.15)
            clip: true

            Text {
                x: 0
                y: root.textY - parent.y
                width: timeItem.width
                horizontalAlignment: Text.AlignHCenter
                text: root.timeText
                color: Qt.rgba(1, 1, 1, 0.20)
                font.family: "Inter"
                font.weight: Font.Black
                font.pixelSize: root.pixelSize
                font.letterSpacing: -2
            }
        }

        // Faint reflected light along the bottom edge.
        Item {
            x: 0
            y: Math.round(parent.height * 0.82)
            width: parent.width
            height: parent.height - y
            clip: true

            Text {
                x: 0
                y: root.textY - parent.y
                width: timeItem.width
                horizontalAlignment: Text.AlignHCenter
                text: root.timeText
                color: Qt.rgba(0.92, 1.0, 0.97, 0.18)
                font.family: "Inter"
                font.weight: Font.Black
                font.pixelSize: root.pixelSize
                font.letterSpacing: -2
            }
        }
    }
}
