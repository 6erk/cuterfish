// Large glassy clock card at the top of the login screen.
import QtQuick 2.15

Item {
    id: root

    property string clockFormat: "hh:mm"
    property bool showClock: true
    property date now: new Date()
    property string timeText: Qt.formatTime(now, clockFormat)
    property string dateText: Qt.formatDate(now, "dddd, d MMMM yyyy")
    visible: showClock

    Timer {
        interval: 500
        running: root.visible
        repeat: true
        triggeredOnStart: true
        onTriggered: root.now = new Date()
    }

    GlassPanel {
        anchors.fill: parent
        cornerRadius: 42
        topAlpha: 0.42
        bottomAlpha: 0.14
        shadow: true
        shadowOpacity: 0.32
        borderWidth: 1.3
        borderAlpha: 0.68
    }

    // Barely-there inner specular bloom, giving the face a thick glass depth.
    Rectangle {
        x: parent.width * 0.16
        y: 9
        width: parent.width * 0.68
        height: parent.height * 0.42
        radius: height / 2
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.15) }
            GradientStop { position: 0.55; color: Qt.rgba(1, 1, 1, 0.05) }
            GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.0) }
        }
    }

    // Bright lip along the top, dark thin bevel along the bottom.
    Rectangle {
        x: 38
        y: 7
        width: parent.width - 76
        height: 1.6
        radius: 0.8
        color: Qt.rgba(1, 1, 1, 0.55)
    }
    Rectangle {
        x: 42
        y: parent.height - 7
        width: parent.width - 84
        height: 1.2
        radius: 0.6
        color: Qt.rgba(0, 0, 0, 0.16)
    }

    Column {
        anchors.centerIn: parent
        width: parent.width
        spacing: 1

        Item {
            width: parent.width
            height: timeLabel.height

            Text {
                y: 3.0
                text: root.timeText
                color: Qt.rgba(0, 0, 0, 0.30)
                font.family: "Inter"
                font.pixelSize: timeLabel.font.pixelSize
                font.weight: Font.Light
                font.letterSpacing: 1.2
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.horizontalCenterOffset: 1.4
            }

            Text {
                id: timeLabel
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.timeText
                color: "#ffffff"
                font.family: "Inter"
                font.pixelSize: Math.round(Math.max(58, Math.min(84, root.height * 0.48)))
                font.weight: Font.Light
                font.letterSpacing: 1.2
            }
        }

        Item {
            width: parent.width
            height: dateLabel.height

            Text {
                y: 1.6
                text: root.dateText
                color: Qt.rgba(0, 0, 0, 0.30)
                font.family: "Inter"
                font.pixelSize: 15
                font.weight: Font.Medium
                font.letterSpacing: 0.5
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.horizontalCenterOffset: 1.0
            }

            Text {
                id: dateLabel
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.dateText
                color: Qt.rgba(1, 1, 1, 0.86)
                font.family: "Inter"
                font.pixelSize: 15
                font.weight: Font.Medium
                font.letterSpacing: 0.5
            }
        }
    }
}
