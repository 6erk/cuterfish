// Quiet plain-text control for the corners. No glass plate: just a glyph,
// a label and a shadow so the text stays readable over the wallpaper.
import QtQuick 2.15

Item {
    id: root

    property string label: ""
    property string icon: ""
    property bool showChevron: false
    property bool iconOnly: label.length === 0
    property real textSize: 13
    property real iconSize: 17
    property color textColor: "#ffffff"

    readonly property real labelWidth: metrics.advanceWidth
    width: iconOnly ? 36 : Math.ceil((icon.length > 0 ? iconSize + 7 : 0) + labelWidth + (showChevron ? 16 : 0))
    height: 36
    opacity: enabled ? 1.0 : 0.40
    signal clicked()

    TextMetrics {
        id: metrics
        font.family: "Inter"
        font.pixelSize: root.textSize
        font.weight: Font.DemiBold
        text: root.label
    }

    Row {
        anchors.centerIn: parent
        spacing: 7

        // Shadow glyph behind the icon.
        IconGlyph {
            visible: root.icon.length > 0
            x: 1
            y: 2
            anchors.verticalCenter: parent.verticalCenter
            width: root.iconSize
            height: root.iconSize
            name: root.icon
            color: "#000000"
            opacityValue: 0.42
            strokeWidth: 1.8
        }
        IconGlyph {
            visible: root.icon.length > 0
            anchors.verticalCenter: parent.verticalCenter
            width: root.iconSize
            height: root.iconSize
            name: root.icon
            color: root.textColor
            opacityValue: 0.94
            strokeWidth: 1.8
        }

        Text {
            visible: root.label.length > 0
            anchors.verticalCenter: parent.verticalCenter
            text: root.label
            color: root.textColor
            opacity: 0.94
            font.family: "Inter"
            font.pixelSize: root.textSize
            font.weight: Font.DemiBold
            style: Text.Raised
            styleColor: Qt.rgba(0, 0, 0, 0.50)
        }

        IconGlyph {
            visible: root.showChevron
            anchors.verticalCenter: parent.verticalCenter
            width: 12
            height: 12
            name: "chevronDown"
            color: root.textColor
            opacityValue: 0.70
            strokeWidth: 2.0
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: root.enabled
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
