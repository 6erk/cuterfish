// RectangularShadow: soft shadow behind a rounded rectangle.
// Qt 6.9 added this type to QtQuick.Effects; Debian 13 ships Qt 6.8, where the
// greeter would fail with "RectangularShadow is not a type". This local
// component provides the same properties (radius, blur, spread, offset, color,
// opacity) with MultiEffect, so the login screen loads on Qt 6.8 too.
import QtQuick
import QtQuick.Effects

Item {
    id: root
    property real radius: 0
    property real blur: 20
    property real spread: 0
    property point offset: Qt.point(0, 0)
    property color color: "black"

    Rectangle {
        x: root.offset.x - root.spread
        y: root.offset.y - root.spread
        width: root.width + root.spread * 2
        height: root.height + root.spread * 2
        radius: Math.max(0, root.radius + root.spread)
        color: root.color
        opacity: root.opacity
        layer.enabled: true
        layer.effect: MultiEffect {
            blurEnabled: true
            blurMax: 48
            blur: Math.max(0, Math.min(1, root.blur / 48))
            autoPaddingEnabled: true
        }
    }
}
