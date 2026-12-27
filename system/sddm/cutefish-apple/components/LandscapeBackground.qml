// Soft Big Sur-style dusk landscape painted natively on a Canvas: no external
// images, no graphical-effects modules, crisp at every login screen size.
import QtQuick 2.15

Canvas {
    id: canvas

    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        var w = width;
        var h = height;
        if (w <= 0 || h <= 0)
            return;
        var ctx = getContext("2d");
        ctx.clearRect(0, 0, w, h);

        // Dusk sky: deep indigo overhead, lavender mid-sky, warm apricot horizon.
        var sky = ctx.createLinearGradient(0, 0, 0, h);
        sky.addColorStop(0.00, "#071021");
        sky.addColorStop(0.22, "#132544");
        sky.addColorStop(0.44, "#33486f");
        sky.addColorStop(0.57, "#7f6e8f");
        sky.addColorStop(0.65, "#d7958f");
        sky.addColorStop(0.70, "#efb59b");
        sky.addColorStop(0.74, "#9b7689");
        sky.addColorStop(0.82, "#35425f");
        sky.addColorStop(1.00, "#0a1427");
        ctx.fillStyle = sky;
        ctx.fillRect(0, 0, w, h);

        // Low sun glow behind the far ridge.
        var sunX = w * 0.69;
        var sunY = h * 0.665;
        var sunR = Math.max(w, h) * 0.52;
        var glow = ctx.createRadialGradient(sunX, sunY, 0, sunX, sunY, sunR);
        glow.addColorStop(0.00, "rgba(255, 238, 214, 0.62)");
        glow.addColorStop(0.10, "rgba(255, 205, 170, 0.42)");
        glow.addColorStop(0.32, "rgba(244, 160, 146, 0.18)");
        glow.addColorStop(0.62, "rgba(175, 122, 150, 0.06)");
        glow.addColorStop(1.00, "rgba(80, 70, 120, 0)");
        ctx.fillStyle = glow;
        ctx.fillRect(0, 0, w, h);

        // A few soft bokeh orbs floating in the warm band.
        var seed = 19;
        function rnd() {
            seed = (seed * 9301 + 49297) % 233280;
            return seed / 233280;
        }
        for (var b = 0; b < 16; ++b) {
            var bx = w * (0.08 + rnd() * 0.84);
            var by = h * (0.46 + rnd() * 0.28);
            var br = h * (0.012 + rnd() * 0.060);
            var bg = ctx.createRadialGradient(bx, by, 0, bx, by, br);
            bg.addColorStop(0.0, "rgba(255, 226, 204, " + (0.05 + rnd() * 0.09).toFixed(3) + ")");
            bg.addColorStop(0.55, "rgba(255, 196, 164, 0.035)");
            bg.addColorStop(1.0, "rgba(255, 190, 160, 0)");
            ctx.fillStyle = bg;
            ctx.beginPath();
            ctx.arc(bx, by, br, 0, Math.PI * 2);
            ctx.fill();
        }

        function ridge(baseY, peaks, colorTop, colorBottom, alpha) {
            ctx.beginPath();
            ctx.moveTo(0, h);
            ctx.lineTo(0, baseY + peaks[0].y * h);
            for (var i = 0; i < peaks.length; ++i) {
                var p = peaks[i];
                var nx = (i + 1 < peaks.length) ? peaks[i + 1].x : 1.0;
                var ny = (i + 1 < peaks.length) ? peaks[i + 1].y : peaks[0].y;
                var cx = (p.x + nx) * 0.5 * w;
                ctx.quadraticCurveTo(cx, baseY + Math.min(p.y, ny) * h * 0.55,
                                     nx * w, baseY + ny * h);
            }
            ctx.lineTo(w, h);
            ctx.closePath();
            var g = ctx.createLinearGradient(0, baseY - h * 0.12, 0, baseY + h * 0.22);
            g.addColorStop(0, colorTop);
            g.addColorStop(1, colorBottom);
            ctx.globalAlpha = alpha;
            ctx.fillStyle = g;
            ctx.fill();
            ctx.globalAlpha = 1;
        }

        // Far range: hazy lilac-blue silhouettes.
        ridge(h * 0.695, [
            {x: 0.00, y: -0.050}, {x: 0.09, y: -0.085}, {x: 0.19, y: -0.042},
            {x: 0.30, y: -0.070}, {x: 0.41, y: -0.032}, {x: 0.53, y: -0.062},
            {x: 0.64, y: -0.028}, {x: 0.74, y: -0.050}, {x: 0.86, y: -0.022},
            {x: 0.95, y: -0.045}, {x: 1.00, y: -0.030}
        ], "#6d6988", "#8b7189", 0.62);

        // Middle range, darker, tucked under the glow.
        ridge(h * 0.745, [
            {x: 0.00, y: -0.035}, {x: 0.10, y: -0.090}, {x: 0.20, y: -0.050},
            {x: 0.31, y: -0.115}, {x: 0.42, y: -0.045}, {x: 0.52, y: -0.085},
            {x: 0.63, y: -0.035}, {x: 0.73, y: -0.075}, {x: 0.84, y: -0.035},
            {x: 0.93, y: -0.055}, {x: 1.00, y: -0.022}
        ], "#273759", "#364769", 0.92);

        // Valley mist between the ridges.
        var mist = ctx.createLinearGradient(0, h * 0.68, 0, h * 0.82);
        mist.addColorStop(0.0, "rgba(255, 205, 186, 0)");
        mist.addColorStop(0.42, "rgba(255, 205, 186, 0.18)");
        mist.addColorStop(1.0, "rgba(86, 98, 140, 0)");
        ctx.fillStyle = mist;
        ctx.fillRect(0, h * 0.68, w, h * 0.14);

        // Near shore: deep indigo hills and a quiet lake.
        ridge(h * 0.815, [
            {x: 0.00, y: -0.050}, {x: 0.08, y: -0.028}, {x: 0.17, y: -0.072},
            {x: 0.27, y: -0.040}, {x: 0.36, y: -0.020}, {x: 0.46, y: -0.048},
            {x: 0.58, y: -0.022}, {x: 0.69, y: -0.052}, {x: 0.80, y: -0.024},
            {x: 0.90, y: -0.062}, {x: 1.00, y: -0.030}
        ], "#14223d", "#0a1428", 0.96);

        // Still water at the bottom with a warm reflection path.
        var water = ctx.createLinearGradient(0, h * 0.82, 0, h);
        water.addColorStop(0.0, "rgba(11, 22, 43, 0.25)");
        water.addColorStop(0.35, "rgba(9, 19, 39, 0.82)");
        water.addColorStop(1.0, "rgba(5, 11, 24, 0.98)");
        ctx.fillStyle = water;
        ctx.fillRect(0, h * 0.82, w, h * 0.18);

        var shimmer = ctx.createLinearGradient(sunX - w * 0.08, 0, sunX + w * 0.08, 0);
        shimmer.addColorStop(0.0, "rgba(255, 208, 176, 0)");
        shimmer.addColorStop(0.5, "rgba(255, 214, 184, 0.20)");
        shimmer.addColorStop(1.0, "rgba(255, 208, 176, 0)");
        ctx.fillStyle = shimmer;
        for (var s = 0; s < 9; ++s) {
            var wy = h * (0.828 + s * 0.0165);
            var ww = w * (0.15 - s * 0.011) * (0.85 + (s % 3) * 0.1);
            var wx = sunX - ww * 0.5 + (s % 2 ? w * 0.008 : -w * 0.006);
            ctx.globalAlpha = 0.85 - s * 0.075;
            ctx.fillRect(wx, wy, ww, Math.max(1.5, h * 0.0035));
        }
        ctx.globalAlpha = 1;

        // Gentle vignette to frame the center login column.
        var vignette = ctx.createRadialGradient(w * 0.5, h * 0.5, Math.min(w, h) * 0.30,
                                                w * 0.5, h * 0.5, Math.max(w, h) * 0.78);
        vignette.addColorStop(0.0, "rgba(0, 0, 0, 0)");
        vignette.addColorStop(0.72, "rgba(0, 4, 14, 0.10)");
        vignette.addColorStop(1.0, "rgba(0, 4, 14, 0.48)");
        ctx.fillStyle = vignette;
        ctx.fillRect(0, 0, w, h);
    }
}
