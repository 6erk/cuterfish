#!/usr/bin/env python3
"""Build the CutefishGlass Kvantum theme from the installed KvMojaveLight base.

Only colours and a few glass options are changed. The base artwork ships with
the kvantum package (GPL-3.0-or-later); nothing from it is stored in this repo.
"""
from __future__ import annotations

import argparse
import colorsys
import re
from pathlib import Path

HEX = re.compile(r"#[0-9a-fA-F]{6}\b")

GENERAL_COLORS = """[GeneralColors]
window.color=#eef3fa
inactive.window.color=#e9eef6
base.color=#ffffffd8
inactive.base.color=#f8fafde6
alt.base.color=#e6edf7
inactive.alt.base.color=#e2e9f2
button.color=#eef3fa
light.color=#ffffff
mid.light.color=#f5f8fd
dark.color=#bfcce0
mid.color=#d5deec
highlight.color=#2f7cf6
inactive.highlight.color=#7aa7f7
tooltip.base.color=#1b1f2a
text.color=#1b1f2a
inactive.text.color=#4b5565
window.text.color=#1b1f2a
inactive.window.text.color=#4b5565
button.text.color=#1b1f2a
disabled.text.color=#66708580
tooltip.text.color=#ffffff
highlight.text.color=#ffffff
inactive.highlight.text.color=#ffffff
link.color=#2f7cf6
link.visited.color=#5b6ec9
progress.indicator.text.color=#ffffff
"""


def clamp(value: float) -> int:
    return max(0, min(255, round(value)))


def cool_neutral(r: float, g: float, b: float) -> tuple[int, int, int]:
    # Keep the luminance and contrast, add a light blue-white tint like the
    # Cutefish surfaces (#eef3fa, #ffffff, #1b1f2a).
    return (
        clamp(r * 0.950 + 4),
        clamp(g * 0.960 + 7),
        clamp(b * 0.960 + 14 + r * 0.020),
    )


def accent_blue(r: int, g: int, b: int) -> tuple[int, int, int]:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    # Blue and violet-blue accents become the Cutefish accent family.
    if 0.52 <= h <= 0.80 and s >= 0.25:
        s = min(0.86, max(0.55, s * 0.90))
        rr, gg, bb = colorsys.hsv_to_rgb(217.0 / 360.0, s, min(1.0, max(0.35, v)))
        return clamp(rr * 255), clamp(gg * 255), clamp(bb * 255)
    return r, g, b


def recolour(match: re.Match[str]) -> str:
    hex_value = match.group(0)
    r, g, b = int(hex_value[1:3], 16), int(hex_value[3:5], 16), int(hex_value[5:7], 16)
    if max(r, g, b) - min(r, g, b) <= 16:
        nr, ng, nb = cool_neutral(r, g, b)
    else:
        nr, ng, nb = accent_blue(r, g, b)
    return f"#{nr:02x}{ng:02x}{nb:02x}"


# Cutefish's window-control design (cutefish-toolkit/data/icons/
# window-control-*.svg, 14 px glyphs on 22 px glass discs drawn by
# cutefish-toolkit/src/ui/window_controls.cpp). Kvantum draws the titlebar
# buttons of MDI subwindows, dock titles and Qt client-side titlebars from the
# TitleBar indicator elements (mdi-close-normal, mdi-minimize-normal, ...).
# KvMojaveLight fills them with coloured macOS traffic-light dots; replace them
# with the Cutefish light plate and glyph so Kvantum-drawn buttons are the
# Cutefish ones. The disc is the element's whole bounding box, like the dots
# it replaces, so Kvantum scales the button as one piece.
CUTEFISH_TITLEBAR_GLYPHS = {
    "close": ("M3.967 3.967L10.033 10.033M10.033 3.967L3.967 10.033", "1.12", True),
    "minimize": ("M3.267 6.4H10.733", "1.12", False),
    "maximize": ("M7.5 3.6H10.4V6.5M6.5 10.4H3.6V7.5", "1.12", True),
    "restore": ("M8.45 3.05V5.55H10.95M5.55 10.95V8.45H3.05", "1.2", True),
    # Cutefish has no shade button; a shade button rolls the window up like
    # minimize, so it gets the minimize glyph on a Cutefish plate.
    "shade": ("M3.267 6.4H10.733", "1.12", False),
}

# The light plate of cutefish-toolkit/src/ui/window_controls.cpp
# (paintPlateBody): a horizontal sheen, a lift towards the bottom, the white
# rim light inside the top and bottom edges, and the half-pixel dark rim
# line that is darkest at the sides. No flat base disc.
CUTEFISH_PLATE_GRADIENT = """<defs>
<linearGradient id="cf-plate-sheen" x1="0" y1="0" x2="1" y2="0">
<stop offset="0" stop-color="#ffffff" stop-opacity="0.04"/>
<stop offset="0.5" stop-color="#ffffff" stop-opacity="0.2"/>
<stop offset="1" stop-color="#ffffff" stop-opacity="0.04"/>
</linearGradient>
<linearGradient id="cf-plate-lift" x1="0" y1="0" x2="0" y2="1">
<stop offset="0.3" stop-color="#ffffff" stop-opacity="0"/>
<stop offset="0.75" stop-color="#ffffff" stop-opacity="0.32"/>
</linearGradient>
<linearGradient id="cf-plate-rim" x1="0" y1="0" x2="0" y2="1">
<stop offset="0" stop-color="#ffffff" stop-opacity="1"/>
<stop offset="0.035" stop-color="#ffffff" stop-opacity="1"/>
<stop offset="0.07" stop-color="#ffffff" stop-opacity="0.5"/>
<stop offset="0.12" stop-color="#ffffff" stop-opacity="0.25"/>
<stop offset="0.25" stop-color="#ffffff" stop-opacity="0"/>
<stop offset="0.85" stop-color="#ffffff" stop-opacity="0"/>
<stop offset="0.93" stop-color="#ffffff" stop-opacity="0.3"/>
<stop offset="0.955" stop-color="#ffffff" stop-opacity="0.6"/>
<stop offset="0.97" stop-color="#ffffff" stop-opacity="1"/>
<stop offset="1" stop-color="#ffffff" stop-opacity="1"/>
</linearGradient>
<linearGradient id="cf-plate-rimline" x1="0" y1="0" x2="0" y2="1">
<stop offset="0" stop-color="#000000" stop-opacity="0.1"/>
<stop offset="0.5" stop-color="#000000" stop-opacity="0.32"/>
<stop offset="1" stop-color="#000000" stop-opacity="0.14"/>
</linearGradient>
</defs>"""

TITLEBAR_DOT = re.compile(r'<circle\b[^>]*\bid="mdi-(close|minimize|maximize|restore|shade)-normal"[^>]*/>')
TITLEBAR_DISABLED = re.compile(
    r'<use\b([^>]*?)\bid="mdi-(close|minimize|maximize|restore|shade)-disabled"'
)


def cutefish_indicator(name: str, cx: float, cy: float) -> str:
    path, width, joins = CUTEFISH_TITLEBAR_GLYPHS[name]
    join = ' stroke-linejoin="round"' if joins else ""
    return (
        f'<g id="mdi-{name}-normal">\n'
        f'<circle cx="{cx:g}" cy="{cy:g}" r="11" fill="url(#cf-plate-sheen)"/>\n'
        f'<circle cx="{cx:g}" cy="{cy:g}" r="11" fill="url(#cf-plate-lift)"/>\n'
        f'<circle cx="{cx:g}" cy="{cy:g}" r="11" fill="url(#cf-plate-rim)"/>\n'
        f'<path d="M{cx - 11:g} {cy:g}a11 11 0 1 0 22 0a11 11 0 1 0-22 0Z'
        f'M{cx - 10.5:g} {cy:g}a10.5 10.5 0 1 0 21 0a10.5 10.5 0 1 0-21 0Z" '
        f'fill="url(#cf-plate-rimline)" fill-rule="evenodd"/>\n'
        f'<path d="{path}" transform="translate({cx - 7:g},{cy - 7:g})" fill="none" '
        f'stroke="#0c0c0c" stroke-width="{width}" stroke-linecap="round"{join}/>\n'
        f'</g>'
    )


def use_cutefish_titlebar_buttons(svg: str) -> str:
    # The base fills the five mdi-* indicators with traffic-light dots and reuses
    # each one once for the disabled state. If a new KvMojaveLight base renames
    # or drops them, stop instead of silently keeping the old dots.
    expected = len(CUTEFISH_TITLEBAR_GLYPHS)
    normals = len(TITLEBAR_DOT.findall(svg))
    disableds = len(TITLEBAR_DISABLED.findall(svg))
    if normals != expected or disableds != expected:
        raise SystemExit(
            f"KvMojaveLight.svg has {normals} mdi-*-normal indicators and {disableds} "
            f"mdi-*-disabled copies; expected {expected} of each. "
            "Update TITLEBAR_DOT and TITLEBAR_DISABLED in make-cutefish-glass.py for this base."
        )
    first = [True]

    def dot(match: re.Match[str]) -> str:
        tag = match.group(0)
        cx = float(re.search(r'\bcx="([-0-9.]+)"', tag).group(1))
        cy = float(re.search(r'\bcy="([-0-9.]+)"', tag).group(1))
        block = cutefish_indicator(match.group(1), cx, cy)
        if first[0]:
            first[0] = False
            block = CUTEFISH_PLATE_GRADIENT + "\n" + block
        return block

    svg = TITLEBAR_DOT.sub(dot, svg)
    # The disabled copies reuse the normal elements; draw them dimmed (35%).
    svg = TITLEBAR_DISABLED.sub(r'<use\1opacity="0.35" id="mdi-\2-disabled"', svg)
    return svg


def write_config(base_config: Path, target: Path) -> None:
    text = base_config.read_text(encoding="utf-8")
    lines = text.splitlines()
    out: list[str] = []
    section = ""
    skip_general_colors = False
    for line in lines:
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            section = stripped
            if section == "[GeneralColors]":
                if not skip_general_colors:
                    out.append(GENERAL_COLORS.rstrip("\n"))
                    skip_general_colors = True
                continue
            out.append(line)
            continue
        if section == "[GeneralColors]":
            continue
        if section == "[%General]":
            key = stripped.split("=", 1)[0]
            if key == "author":
                out.append("author=Cutefish Enhancements")
                continue
            if key == "comment":
                out.append("comment=Cutefish 1.0 glass: cool surfaces, rounded controls, translucent panels")
                continue
            if key in {"translucent_windows", "blurring", "popup_blurring"}:
                out.append(f"{key}=true")
                continue
            if key in {"reduce_window_opacity", "reduce_menu_opacity"}:
                out.append(f"{key}=0")
                continue
        out.append(line)
    target.write_text("\n".join(out) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", default="/usr/share/Kvantum/KvMojaveLight", type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()

    base = args.base
    svg = base / "KvMojaveLight.svg"
    config = base / "KvMojaveLight.kvconfig"
    if not svg.is_file() or not config.is_file():
        raise SystemExit(f"Kvantum base theme not found in {base}. Install the kvantum package first.")

    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    text = svg.read_text(encoding="utf-8")
    out_svg = out / "CutefishGlass.svg"
    # Recolour first, then put the Cutefish indicator drawing in with its
    # exact plate and ink colours.
    text = use_cutefish_titlebar_buttons(HEX.sub(recolour, text))
    out_svg.write_text(text, encoding="utf-8")
    write_config(config, out / "CutefishGlass.kvconfig")
    (out / "README.txt").write_text(
        "CutefishGlass for Kvantum, generated from the kvantum package's KvMojaveLight base.\n"
        "Rebuild with make-cutefish-glass.py after a kvantum update.\n",
        encoding="utf-8",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
