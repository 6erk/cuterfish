// Frosted glass surface: floating shadow, tinted gradient, highlight and rim.
import QtQuick 2.15

Item {
    id: root

    property real cornerRadius: 24
    property real topAlpha: 0.28
    property real bottomAlpha: 0.10
    property bool shadow: true
    property real shadowOpacity: 0.24
    property bool hovered: false
    property bool down: false
    property bool accent: false
    property real borderAlpha: hovered ? 0.72 : 0.44
    property real borderWidth: 1.2
    default property alias content: contentArea.data

    Rectangle {
        id: shadowRect
        visible: root.shadow
        anchors.fill: parent
        anchors.topMargin: 12
        anchors.bottomMargin: -12
        anchors.leftMargin: -2
        anchors.rightMargin: -2
        radius: root.cornerRadius + 3
        color: "#000000"
        opacity: root.shadowOpacity
    }

    Rectangle {
        id: surface
        anchors.fill: parent
        radius: root.cornerRadius
        border.width: root.borderWidth
        border.color: Qt.rgba(1, 1, 1, root.borderAlpha)
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: root.accent
                       ? (root.down ? "#3b86f4" : (root.hovered ? "#62a6ff" : "#4d96fb"))
                       : Qt.rgba(1, 1, 1, root.topAlpha + (root.hovered ? 0.07 : 0) + (root.down ? -0.04 : 0))
            }
            GradientStop {
                position: 0.50
                color: root.accent
                       ? (root.down ? "#2569d9" : "#2f7cf6")
                       : Qt.rgba(1, 1, 1, root.bottomAlpha + (root.topAlpha - root.bottomAlpha) * 0.42)
            }
            GradientStop {
                position: 1.0
                color: root.accent
                       ? (root.down ? "#1e59c0" : "#2362d8")
                       : Qt.rgba(1, 1, 1, root.bottomAlpha + (root.hovered ? 0.03 : 0))
            }
        }
    }

    // Inner specular sheet: concentrated in the top third, like light through glass.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 1.2
        radius: Math.max(0, root.cornerRadius - 1.2)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, root.accent ? 0.36 : 0.26) }
            GradientStop { position: 0.38; color: Qt.rgba(1, 1, 1, 0.035) }
            GradientStop { position: 0.88; color: Qt.rgba(1, 1, 1, 0.0) }
            GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, root.accent ? 0.12 : 0.07) }
        }
    }

    Item {
        id: contentArea
        anchors.fill: parent
    }
}
