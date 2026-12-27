// Liquid glass slider: a frosted track with a clear glass knob that you drag
// to the far end to unlock or sign in. It is the one main control of the screen.
import QtQuick 2.15

Item {
    id: root

    property string label: "Slide to unlock"
    property string busyLabel: "Signing in\u2026"
    property bool busy: false
    property bool interactive: true
    property real progress: 0.0          // 0.0 at the left end, 1.0 at the right end
    property real inset: 3
    property bool dragging: false
    property real grabOffset: 0

    readonly property real knobSize: height - 6
    readonly property real travel: Math.max(1, width - knobSize - inset * 2)

    signal completed()

    function reset() {
        dragging = false;
        progress = 0.0;
    }

    // Snap back or forward after release; direct while dragging.
    Behavior on progress {
        enabled: !root.dragging
        NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
    }

    // --- track shadow
    Rectangle {
        x: 0
        y: 7
        width: parent.width
        height: parent.height
        radius: height / 2
        color: "#000000"
        opacity: 0.28
    }

    // --- frosted track
    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        border.width: 1.2
        border.color: Qt.rgba(1, 1, 1, 0.32)
        gradient: Gradient {
            GradientStop { position: 0.00; color: Qt.rgba(1, 1, 1, 0.28) }
            GradientStop { position: 0.45; color: Qt.rgba(1, 1, 1, 0.13) }
            GradientStop { position: 1.00; color: Qt.rgba(1, 1, 1, 0.08) }
        }

        // Soft top sheen inside the track.
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1.4
            radius: height / 2
            gradient: Gradient {
                GradientStop { position: 0.00; color: Qt.rgba(1, 1, 1, 0.22) }
                GradientStop { position: 0.40; color: Qt.rgba(1, 1, 1, 0.03) }
                GradientStop { position: 1.00; color: Qt.rgba(1, 1, 1, 0.0) }
            }
        }

        // Filled part behind the knob.
        Rectangle {
            x: 0
            y: 0
            width: Math.min(parent.width, root.inset + root.knobSize / 2 + root.progress * root.travel)
            height: parent.height
            radius: height / 2
            visible: root.progress > 0.01
            gradient: Gradient {
                GradientStop { position: 0.00; color: Qt.rgba(1, 1, 1, 0.30) }
                GradientStop { position: 0.50; color: Qt.rgba(1, 1, 1, 0.16) }
                GradientStop { position: 1.00; color: Qt.rgba(1, 1, 1, 0.12) }
            }
        }

        // Hint text, fading as the knob moves.
        Text {
            anchors.centerIn: parent
            text: root.label
            color: Qt.rgba(1, 1, 1, 0.94)
            opacity: Math.max(0.0, 1.0 - root.progress * 2.2)
            visible: !root.busy && opacity > 0.02
            font.family: "Inter"
            font.pixelSize: 16
            font.weight: Font.DemiBold
            font.letterSpacing: 0.3
            style: Text.Raised
            styleColor: Qt.rgba(0, 0, 0, 0.40)
        }

        // Busy text while SDDM signs in.
        Text {
            anchors.centerIn: parent
            text: root.busyLabel
            color: Qt.rgba(1, 1, 1, 0.95)
            opacity: root.busy ? 1.0 : 0.0
            visible: opacity > 0.02
            font.family: "Inter"
            font.pixelSize: 16
            font.weight: Font.DemiBold
            font.letterSpacing: 0.3
            style: Text.Raised
            styleColor: Qt.rgba(0, 0, 0, 0.40)
            Behavior on opacity { NumberAnimation { duration: 160 } }
        }
    }

    // --- glass knob
    Item {
        id: knob
        x: root.inset + root.progress * root.travel
        y: 3
        width: root.knobSize
        height: root.knobSize

        // Shadow below the knob.
        Rectangle {
            anchors.fill: parent
            anchors.topMargin: 5
            anchors.bottomMargin: -6
            anchors.leftMargin: 1
            anchors.rightMargin: 1
            radius: width / 2
            color: "#000000"
            opacity: 0.34
        }

        // Clear glass body.
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            border.width: 1.6
            border.color: Qt.rgba(1, 1, 1, 0.82)
            gradient: Gradient {
                GradientStop { position: 0.00; color: Qt.rgba(1, 1, 1, 0.72) }
                GradientStop { position: 0.30; color: Qt.rgba(1, 1, 1, 0.34) }
                GradientStop { position: 0.65; color: Qt.rgba(0.88, 0.97, 0.94, 0.16) }
                GradientStop { position: 1.00; color: Qt.rgba(1, 1, 1, 0.40) }
            }
        }

        // Bright dome highlight at the top of the knob.
        Rectangle {
            x: width * 0.19
            y: height * 0.08
            width: width * 0.62
            height: height * 0.36
            radius: height / 2
            gradient: Gradient {
                GradientStop { position: 0.00; color: Qt.rgba(1, 1, 1, 0.72) }
                GradientStop { position: 0.60; color: Qt.rgba(1, 1, 1, 0.20) }
                GradientStop { position: 1.00; color: Qt.rgba(1, 1, 1, 0.0) }
            }
        }

        // Lower inner glow, like light trapped in the glass.
        Rectangle {
            x: width * 0.24
            y: height * 0.70
            width: width * 0.52
            height: height * 0.18
            radius: height / 2
            color: Qt.rgba(1, 1, 1, 0.20)
        }

        // Arrow inside the knob.
        IconGlyph {
            anchors.centerIn: parent
            width: Math.round(parent.width * 0.44)
            height: width
            name: "chevronRight"
            color: "#ffffff"
            opacityValue: root.busy ? 0.4 : 0.96
            strokeWidth: 2.4
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        enabled: root.interactive && !root.busy
        preventStealing: true

        onPressed: function(mouse) {
            var knobX = root.inset + root.progress * root.travel;
            if (mouse.x >= knobX - 10 && mouse.x <= knobX + root.knobSize + 10) {
                root.grabOffset = Math.max(0, Math.min(root.knobSize, mouse.x - knobX));
                root.dragging = true;
            }
        }
        onPositionChanged: function(mouse) {
            if (!root.dragging || !pressed)
                return;
            var nextX = Math.max(root.inset, Math.min(root.inset + root.travel, mouse.x - root.grabOffset));
            root.progress = (nextX - root.inset) / root.travel;
        }
        onReleased: {
            if (!root.dragging)
                return;
            root.dragging = false;
            if (root.progress >= 0.84) {
                root.progress = 1.0;
                if (root.interactive && !root.busy)
                    root.completed();
            } else {
                root.progress = 0.0;
            }
        }
        onCanceled: {
            root.dragging = false;
            root.progress = 0.0;
        }
    }
}
