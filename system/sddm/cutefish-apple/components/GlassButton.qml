// Pill-shaped frosted button with an optional glyph, label and trailing chevron.
import QtQuick 2.15

Item {
    id: root

    property string label: ""
    property string icon: ""
    property bool circular: false
    property bool accent: false
    property bool showChevron: false
    property real buttonHeight: 40
    property color textColor: "#ffffff"
    readonly property real textWidth: labelMetrics.advanceWidth
    width: (circular || label.length === 0)
           ? buttonHeight
           : Math.ceil(30 + (icon.length > 0 ? 23 : 0) + textWidth + (showChevron ? 17 : 0))
    height: buttonHeight
    opacity: enabled ? 1.0 : 0.48
    scale: mouse.pressed ? 0.95 : (mouse.containsMouse && enabled ? 1.04 : 1.0)
    signal clicked()

    Behavior on scale {
        NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
    }

    TextMetrics {
        id: labelMetrics
        font.family: "Inter"
        font.pixelSize: 13
        font.weight: Font.DemiBold
        text: root.label
    }

    GlassPanel {
        anchors.fill: parent
        cornerRadius: root.height / 2
        topAlpha: root.accent ? 0.30 : 0.26
        bottomAlpha: root.accent ? 0.12 : 0.09
        shadow: true
        shadowOpacity: root.accent ? 0.30 : (mouse.containsMouse ? 0.24 : 0.18)
        hovered: mouse.containsMouse && root.enabled
        down: mouse.pressed && root.enabled
        accent: root.accent
        borderWidth: 1.1
        borderAlpha: mouse.containsMouse && root.enabled ? 0.76 : 0.44
    }

    Row {
        anchors.centerIn: parent
        spacing: 7

        IconGlyph {
            visible: root.icon.length > 0
            width: 17
            height: 17
            anchors.verticalCenter: parent.verticalCenter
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
            font.family: "Inter"
            font.pixelSize: 13
            font.weight: Font.DemiBold
            verticalAlignment: Text.AlignVCenter
        }

        IconGlyph {
            visible: root.showChevron
            width: 12
            height: 12
            anchors.verticalCenter: parent.verticalCenter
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
