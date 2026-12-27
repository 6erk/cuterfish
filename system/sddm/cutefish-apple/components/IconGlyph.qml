// Crisp 24x24 line icons drawn on Canvas so the login screen does not depend
// on an icon theme being installed.
import QtQuick 2.15

Canvas {
    id: canvas

    property string name: "power"
    property string color: "#ffffff"
    property real opacityValue: 1.0
    property real strokeWidth: 1.8
    property real strokeAlpha: 1.0

    onNameChanged: requestPaint()
    onColorChanged: requestPaint()
    onOpacityValueChanged: requestPaint()
    onStrokeWidthChanged: requestPaint()
    onStrokeAlphaChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        var ctx = getContext("2d");
        ctx.clearRect(0, 0, width, height);
        if (width <= 0 || height <= 0)
            return;
        var s = Math.min(width, height) / 24.0;
        ctx.save();
        ctx.translate((width - 24 * s) / 2.0, (height - 24 * s) / 2.0);
        ctx.scale(s, s);
        ctx.globalAlpha = Math.max(0, Math.min(1, opacityValue * strokeAlpha));
        ctx.strokeStyle = color;
        ctx.fillStyle = color;
        ctx.lineWidth = strokeWidth;
        ctx.lineCap = "round";
        ctx.lineJoin = "round";

        function line(x1, y1, x2, y2) {
            ctx.beginPath();
            ctx.moveTo(x1, y1);
            ctx.lineTo(x2, y2);
            ctx.stroke();
        }
        function arc(cx, cy, r, a0, a1) {
            ctx.beginPath();
            ctx.arc(cx, cy, r, a0, a1, false);
            ctx.stroke();
        }

        if (name === "power") {
            ctx.beginPath();
            ctx.arc(12, 13, 7.0, -Math.PI * 0.30, Math.PI * 1.30, false);
            ctx.stroke();
            line(12, 3.2, 12, 11.2);
        } else if (name === "restart") {
            ctx.beginPath();
            ctx.arc(12, 12, 7.6, -Math.PI * 0.32, Math.PI * 1.30, false);
            ctx.stroke();
            ctx.beginPath();
            ctx.moveTo(12.6, 1.7);
            ctx.lineTo(17.3, 4.9);
            ctx.lineTo(12.6, 8.1);
            ctx.stroke();
        } else if (name === "sleep") {
            ctx.beginPath();
            ctx.arc(12, 12, 8.0, -Math.PI * 0.35, Math.PI * 0.85, false);
            ctx.stroke();
            ctx.beginPath();
            ctx.moveTo(14.6, 4.2);
            ctx.quadraticCurveTo(16.0, 12.0, 10.2, 16.6);
            ctx.stroke();
            ctx.beginPath();
            ctx.moveTo(15.2, 17.5);
            ctx.lineTo(19.2, 17.5);
            ctx.moveTo(17.9, 15.0);
            ctx.lineTo(17.9, 20.0);
            ctx.stroke();
        } else if (name === "arrowRight") {
            line(4.5, 12, 19, 12);
            ctx.beginPath();
            ctx.moveTo(12.8, 5.8);
            ctx.lineTo(19, 12);
            ctx.lineTo(12.8, 18.2);
            ctx.stroke();
        } else if (name === "chevronLeft") {
            ctx.beginPath();
            ctx.moveTo(14.6, 5.6);
            ctx.lineTo(8.2, 12);
            ctx.lineTo(14.6, 18.4);
            ctx.stroke();
        } else if (name === "chevronRight") {
            ctx.beginPath();
            ctx.moveTo(9.4, 5.6);
            ctx.lineTo(15.8, 12);
            ctx.lineTo(9.4, 18.4);
            ctx.stroke();
        } else if (name === "chevronDown") {
            ctx.beginPath();
            ctx.moveTo(5.8, 9.2);
            ctx.lineTo(12, 15.4);
            ctx.lineTo(18.2, 9.2);
            ctx.stroke();
        } else if (name === "lock") {
            ctx.beginPath();
            ctx.arc(12, 10.2, 4.2, Math.PI, Math.PI * 2, false);
            ctx.stroke();
            ctx.beginPath();
            ctx.rect(5.6, 10.2, 12.8, 9.6);
            ctx.stroke();
            ctx.beginPath();
            ctx.arc(12, 14.8, 1.3, 0, Math.PI * 2);
            ctx.fill();
        } else if (name === "user") {
            ctx.beginPath();
            ctx.arc(12, 8.4, 3.8, 0, Math.PI * 2);
            ctx.stroke();
            ctx.beginPath();
            ctx.arc(12, 21.0, 7.2, Math.PI * 1.12, Math.PI * 1.88, false);
            ctx.stroke();
        } else if (name === "screen") {
            ctx.beginPath();
            ctx.rect(3.4, 4.8, 17.2, 11.8);
            ctx.stroke();
            line(9.0, 20.0, 15.0, 20.0);
            line(12.0, 16.6, 12.0, 20.0);
        } else if (name === "keyboard") {
            ctx.beginPath();
            ctx.rect(2.8, 6.6, 18.4, 11.0);
            ctx.stroke();
            for (var row = 0; row < 2; ++row) {
                for (var col = 0; col < 5; ++col) {
                    ctx.beginPath();
                    ctx.arc(6.4 + col * 2.8, 10.2 + row * 3.1, 0.75, 0, Math.PI * 2);
                    ctx.fill();
                }
            }
            line(8.0, 15.6, 16.0, 15.6);
        } else if (name === "capslock") {
            ctx.beginPath();
            ctx.moveTo(12, 4.6);
            ctx.lineTo(18.0, 11.0);
            ctx.lineTo(14.4, 11.0);
            ctx.lineTo(14.4, 14.6);
            ctx.lineTo(9.6, 14.6);
            ctx.lineTo(9.6, 11.0);
            ctx.lineTo(6.0, 11.0);
            ctx.closePath();
            ctx.stroke();
            line(8.4, 19.2, 15.6, 19.2);
        } else if (name === "check") {
            ctx.beginPath();
            ctx.moveTo(4.8, 12.4);
            ctx.lineTo(9.8, 17.4);
            ctx.lineTo(19.2, 6.8);
            ctx.stroke();
        } else if (name === "warning") {
            ctx.beginPath();
            ctx.moveTo(12, 3.4);
            ctx.lineTo(21.0, 19.4);
            ctx.lineTo(3.0, 19.4);
            ctx.closePath();
            ctx.stroke();
            line(12, 9.0, 12, 14.0);
            ctx.beginPath();
            ctx.arc(12, 16.6, 0.8, 0, Math.PI * 2);
            ctx.fill();
        } else if (name === "eye") {
            ctx.beginPath();
            ctx.moveTo(2.8, 12);
            ctx.quadraticCurveTo(12, 4.0, 21.2, 12);
            ctx.quadraticCurveTo(12, 20.0, 2.8, 12);
            ctx.closePath();
            ctx.stroke();
            ctx.beginPath();
            ctx.arc(12, 12, 2.8, 0, Math.PI * 2);
            ctx.stroke();
        } else if (name === "eyeOff") {
            ctx.beginPath();
            ctx.moveTo(2.8, 12);
            ctx.quadraticCurveTo(12, 4.0, 21.2, 12);
            ctx.quadraticCurveTo(12, 20.0, 2.8, 12);
            ctx.closePath();
            ctx.stroke();
            ctx.beginPath();
            ctx.arc(12, 12, 2.8, 0, Math.PI * 2);
            ctx.stroke();
            line(4.0, 4.0, 20.0, 20.0);
        }
        ctx.restore();
    }
}
