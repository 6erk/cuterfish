#!/usr/bin/env python3
"""Build the CutefishGlass Kvantum themes from the installed KvMojave bases.

--variant light builds CutefishGlass from KvMojaveLight, --variant dark builds
CutefishGlassDark from KvMojave. Only colours and a few glass options are
changed. The base artwork ships with the kvantum package (GPL-3.0-or-later);
nothing from it is stored in this repo.
"""
from __future__ import annotations

import argparse
import colorsys
import re
from pathlib import Path

HEX = re.compile(r"#[0-9a-fA-F]{3}(?:[0-9a-fA-F]{3})?\b")

# The accent colours, in the order of the Appearance AccentColor setting
# (cutefish-toolkit src/ui/theme.h). The suffix names the installed Kvantum
# theme: the default blue keeps the plain CutefishGlass/CutefishGlassDark name,
# every other accent has its own copy of both variants.
ACCENTS = [
    ("blue", "#1a76ff", ""),
    ("red", "#ff5c6d", "Red"),
    ("green", "#35bf56", "Green"),
    ("purple", "#8266ff", "Purple"),
    ("pink", "#ca64ac", "Pink"),
    ("orange", "#fea042", "Orange"),
    ("grey", "#4f596b", "Grey"),
]


def clamp(value: float) -> int:
    return max(0, min(255, round(value)))


def parse_hex(value: str) -> tuple[int, int, int]:
    h = value.lstrip("#").lower()
    if len(h) == 3:
        h = "".join(c * 2 for c in h)
    return int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)


def to_hex(r: float, g: float, b: float) -> str:
    return f"#{clamp(r):02x}{clamp(g):02x}{clamp(b):02x}"


def mix(first: str, second: str, amount: float) -> str:
    r1, g1, b1 = parse_hex(first)
    r2, g2, b2 = parse_hex(second)
    return to_hex(r1 + (r2 - r1) * amount, g1 + (g2 - g1) * amount,
                  b1 + (b2 - b1) * amount)


def accent_tones(accent: str, dark: bool) -> dict[str, str]:
    """Cutefish accent, hover, pressed and inactive variants."""
    return {
        "accent": accent,
        "hover": mix(accent, "#ffffff", 0.14 if dark else 0.12),
        "pressed": mix(accent, "#000000", 0.18),
        "inactive": mix(accent, "#ffffff", 0.28 if dark else 0.35),
    }


# Cutefish's neutral ramp for the light theme: surfaces near the top, text
# near the bottom. The KvMojave base is a macOS grey-on-grey theme; its greys
# are mapped onto the Cutefish palette instead of being left as warm greys.
LIGHT_NEUTRALS = [
    (0.00, "#000000"),
    (0.08, "#101114"),
    (0.20, "#2b2e36"),
    (0.32, "#454a57"),
    (0.42, "#5c6373"),
    (0.55, "#7f8697"),
    (0.66, "#a3a9b7"),
    (0.74, "#bcc2cd"),
    (0.80, "#cfd4dd"),
    (0.85, "#dde1e8"),
    (0.89, "#e9ecf1"),
    (0.94, "#f2f4f5"),
    (0.97, "#f7f8fb"),
    (1.00, "#ffffff"),
]


def light_neutral(r: float, g: float, b: float) -> tuple[int, int, int]:
    lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255.0
    for i in range(1, len(LIGHT_NEUTRALS)):
        t0, c0 = LIGHT_NEUTRALS[i - 1]
        t1, c1 = LIGHT_NEUTRALS[i]
        if lum <= t1:
            t = 0.0 if t1 == t0 else (lum - t0) / (t1 - t0)
            r0, g0, b0 = parse_hex(c0)
            r1_, g1_, b1_ = parse_hex(c1)
            return clamp(r0 + (r1_ - r0) * t), clamp(g0 + (g1_ - g0) * t), clamp(
                b0 + (b1_ - b0) * t)
    return 255, 255, 255


def dark_neutral(r: float, g: float, b: float) -> tuple[int, int, int]:
    # Keep the luminance of the dark base, remove its warm grey tint so the
    # surfaces become Cutefish's neutral graphite.
    lum = 0.299 * r + 0.587 * g + 0.114 * b
    return clamp(lum * 0.985), clamp(lum * 0.985), clamp(lum * 0.990 + 1)


BLUE_PRESSED = {"#295e9f", "#245fc4"}
BLUE_HOVER = {"#77aff1", "#3daee9", "#31a7e8"}
STATUS_COLORS = {
    "#f35059": "#ff453a",
    "#dea708": "#ff9f0a",
    "#17cf33": "#34c759",
}


def recolour(match: re.Match[str], dark: bool, tones: dict[str, str]) -> str:
    original = match.group(0)
    key = original.lower()
    if len(key) == 4:
        key = "#" + "".join(c * 2 for c in key[1:])
    r, g, b = parse_hex(key)
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    if max(r, g, b) - min(r, g, b) <= 18:
        nr, ng, nb = dark_neutral(r, g, b) if dark else light_neutral(r, g, b)
        return to_hex(nr, ng, nb)
    if key == "#b74aff":
        # KvMojave uses this purple as an invisible shadow-hint colour.
        return "#000000"
    if key in STATUS_COLORS:
        return STATUS_COLORS[key]
    if 0.50 <= h <= 0.82 and s >= 0.20:
        # Every blue, cyan and violet accent in the base becomes the Cutefish
        # accent family, so Qt selections follow the system accent colour.
        if key in BLUE_PRESSED:
            return tones["pressed"]
        if key in BLUE_HOVER:
            return tones["hover"]
        return tones["accent"]
    return to_hex(r, g, b)


# Cutefish's window-control design (cutefish-toolkit/data/icons/
# window-control-*.svg, 14 px glyphs on 22 px glass discs drawn by
# cutefish-toolkit/src/ui/window_controls.cpp). Kvantum draws the titlebar
# buttons of MDI subwindows, dock titles and Qt client-side titlebars from the
# TitleBar indicator elements (mdi-close-normal, mdi-minimize-normal, ...).
# The KvMojave bases fill them with coloured macOS traffic-light dots; replace
# them with the Cutefish plate and glyph so Kvantum-drawn buttons are the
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
_PLATE_STOPS = {
    "light": {
        "sheen": (0.04, 0.20, 0.04),
        "lift": 0.32,
        "rim": ((0, 1), (0.035, 1), (0.07, 0.5), (0.12, 0.25), (0.25, 0),
                (0.85, 0), (0.93, 0.3), (0.955, 0.6), (0.97, 1), (1, 1)),
        "rimline": ((0, 0.10), (0.5, 0.32), (1, 0.14)),
    },
    "dark": {
        "sheen": (0.010, 0.050, 0.010),
        "lift": 0.08,
        "rim": ((0, 0.28), (0.035, 0.28), (0.07, 0.14), (0.12, 0.05), (0.25, 0),
                (0.85, 0), (0.93, 0.05), (0.955, 0.14), (0.97, 0.28), (1, 0.28)),
        "rimline": ((0, 0.0), (0.5, 0.33), (1, 0.0)),
    },
}


def plate_gradient(variant: str) -> str:
    stops = _PLATE_STOPS[variant]
    sheen = stops["sheen"]
    rim = "\n".join(
        f'<stop offset="{off:g}" stop-color="#ffffff" stop-opacity="{op:g}"/>'
        for off, op in stops["rim"]
    )
    rimline = "\n".join(
        f'<stop offset="{off:g}" stop-color="#000000" stop-opacity="{op:g}"/>'
        for off, op in stops["rimline"]
    )
    return f"""<defs>
<linearGradient id="cf-plate-sheen" x1="0" y1="0" x2="1" y2="0">
<stop offset="0" stop-color="#ffffff" stop-opacity="{sheen[0]:g}"/>
<stop offset="0.5" stop-color="#ffffff" stop-opacity="{sheen[1]:g}"/>
<stop offset="1" stop-color="#ffffff" stop-opacity="{sheen[2]:g}"/>
</linearGradient>
<linearGradient id="cf-plate-lift" x1="0" y1="0" x2="0" y2="1">
<stop offset="0.3" stop-color="#ffffff" stop-opacity="0"/>
<stop offset="0.75" stop-color="#ffffff" stop-opacity="{stops['lift']:g}"/>
</linearGradient>
<linearGradient id="cf-plate-rim" x1="0" y1="0" x2="0" y2="1">
{rim}
</linearGradient>
<linearGradient id="cf-plate-rimline" x1="0" y1="0" x2="0" y2="1">
{rimline}
</linearGradient>
</defs>"""


TITLEBAR_DOT = re.compile(r'<circle\b[^>]*\bid="mdi-(close|minimize|maximize|restore|shade)-normal"[^>]*/>')
TITLEBAR_DISABLED = re.compile(
    r'<use\b([^>]*?)\bid="mdi-(close|minimize|maximize|restore|shade)-disabled"'
)


def cutefish_indicator(name: str, cx: float, cy: float, variant: str) -> str:
    path, width, joins = CUTEFISH_TITLEBAR_GLYPHS[name]
    join = ' stroke-linejoin="round"' if joins else ""
    ink = "#ffffff" if variant == "dark" else "#0c0c0c"
    ink_opacity = "0.85" if variant == "dark" else "1"
    return (
        f'<g id="mdi-{name}-normal">\n'
        f'<circle cx="{cx:g}" cy="{cy:g}" r="11" fill="url(#cf-plate-sheen)"/>\n'
        f'<circle cx="{cx:g}" cy="{cy:g}" r="11" fill="url(#cf-plate-lift)"/>\n'
        f'<circle cx="{cx:g}" cy="{cy:g}" r="11" fill="url(#cf-plate-rim)"/>\n'
        f'<path d="M{cx - 11:g} {cy:g}a11 11 0 1 0 22 0a11 11 0 1 0-22 0Z '
        f'M{cx - 10.5:g} {cy:g}a10.5 10.5 0 1 0 21 0a10.5 10.5 0 1 0-21 0Z" '
        f'fill="url(#cf-plate-rimline)" fill-rule="evenodd"/>\n'
        f'<path d="{path}" transform="translate({cx - 7:g},{cy - 7:g})" fill="none" '
        f'stroke="{ink}" stroke-opacity="{ink_opacity}" stroke-width="{width}" '
        f'stroke-linecap="round"{join}/>\n'
        f'</g>'
    )


def use_cutefish_titlebar_buttons(svg: str, variant: str, base_name: str) -> str:
    # The bases fill the five mdi-* indicators with traffic-light dots and reuse
    # each one once for the disabled state. If a new base renames or drops
    # them, stop instead of silently keeping the old dots.
    expected = len(CUTEFISH_TITLEBAR_GLYPHS)
    normals = len(TITLEBAR_DOT.findall(svg))
    disableds = len(TITLEBAR_DISABLED.findall(svg))
    if normals != expected or disableds != expected:
        raise SystemExit(
            f"{base_name}.svg has {normals} mdi-*-normal indicators and {disableds} "
            f"mdi-*-disabled copies; expected {expected} of each. "
            "Update TITLEBAR_DOT and TITLEBAR_DISABLED in make-cutefish-glass.py for this base."
        )
    first = [True]
    gradient = plate_gradient(variant)

    def dot(match: re.Match[str]) -> str:
        tag = match.group(0)
        cx = float(re.search(r'\bcx="([-0-9.]+)"', tag).group(1))
        cy = float(re.search(r'\bcy="([-0-9.]+)"', tag).group(1))
        block = cutefish_indicator(match.group(1), cx, cy, variant)
        if first[0]:
            first[0] = False
            block = gradient + "\n" + block
        return block

    svg = TITLEBAR_DOT.sub(dot, svg)
    # The disabled copies reuse the normal elements; draw them dimmed (35%).
    svg = TITLEBAR_DISABLED.sub(r'<use\1opacity="0.35" id="mdi-\2-disabled"', svg)
    return svg


def cutefish_surfaces(svg: str, variant: str, tones: dict[str, str]) -> str:
    """Flat Cutefish surfaces and accent selection in the Kvantum SVG."""
    dark = variant == "dark"
    accent = tones["accent"]
    if dark:
        window, window_inactive = "#1c1c1d", "#18181a"
        menu = "#2c2c2d"
        field = "#3c3c3d"
        button, button_hover, button_pressed = "#3c3c3d", "#48484a", "#424244"
        tooltip = "#3c3c3d"
    else:
        window, window_inactive = "#f5f6fa", "#f1f3f8"
        menu = "#ffffff"
        field = "#f2f4f5"
        button, button_hover, button_pressed = "#f2f4f5", "#e3e6eb", "#d3d7de"
        tooltip = "#2c2c2d"

    def set_style_fill(element_id: str, color: str, drop_opacity: bool = False) -> None:
        nonlocal svg
        pattern = re.compile(r'<[^>]*\bid="' + re.escape(element_id) + r'"[^>]*>')

        def repl(match: re.Match[str]) -> str:
            tag = match.group(0)
            style = re.search(r'style="([^"]*)"', tag)
            if style:
                props = [p for p in style.group(1).split(';') if p and not p.startswith('fill:')]
                if drop_opacity:
                    props = [p for p in props if not p.strip().startswith('opacity:')]
                props.insert(0, f"fill:{color}")
                tag = tag[:style.start()] + f'style="{";".join(props)}"' + tag[style.end():]
            elif re.search(r'\bfill="[^"]*"', tag):
                tag = re.sub(r'\bfill="[^"]*"', f'fill="{color}"', tag, count=1)
            return tag

        svg = pattern.sub(repl, svg)

    # Opaque Cutefish window, dialog and menu surfaces (the base is a
    # translucent macOS grey gradient).
    for element_id, color in (
        ("window-normal", window),
        ("window-normal-inactive", window_inactive),
        ("dialog-normal", window),
        ("dialog-normal-inactive", window_inactive),
        ("menu-normal", menu),
        ("tooltip-normal", tooltip),
        ("lineedit-normal", field),
        ("lineedit-focused", field),
        ("le-focused", field),
    ):
        set_style_fill(element_id, color, drop_opacity=True)

    # Controls: Cutefish buttons and fields are flat AlternateBackground grey;
    # toggled buttons take the accent colour.
    for element_id, color in (
        ("btn-normal", button),
        ("tbutton-normal", button),
        ("button-normal", button),
        ("le-normal", field),
        ("btn-focused", button_hover),
        ("tbutton-focused", button_hover),
        ("button-focused", button_hover),
        ("btn-pressed", button_pressed),
        ("tbutton-pressed", button_pressed),
        ("button-pressed", button_pressed),
        ("btn-toggled", accent),
        ("tbutton-toggled", accent),
        ("button-toggled", accent),
    ):
        set_style_fill(element_id, color)

    # Item view selection and toggled rows: solid Cutefish accent capsule.
    svg = re.sub(
        r'(<path\b[^>]*?style=")([^"]*)("[^>]*\bid="itemview-(?:pressed|toggled)[^"]*")',
        lambda m: m.group(1) + re.sub(r'fill:[^;]+', f'fill:{accent}', m.group(2)) + m.group(3),
        svg,
    )
    return svg


def config_overrides(dark: bool, tones: dict[str, str]) -> dict[str, dict[str, str]]:
    text = "#ffffff" if dark else "#323238"
    inactive = "#a0a0a3" if dark else "#64646e"
    accent = tones["accent"]
    return {
        "[%General]": {
            "translucent_windows": "false",
            "blurring": "false",
            "popup_blurring": "false",
            "reduce_window_opacity": "0",
            "reduce_menu_opacity": "0",
            "menu_shadow_depth": "12",
            "menu_blur_radius": "0",
            "tooltip_shadow_depth": "8",
            "scroll_width": "10",
            "slider_width": "4",
            "progressbar_thickness": "4",
            "layout_spacing": "4",
            "toolbar_interior_spacing": "4",
            "spread_menuitems": "true",
        },
        "[Hacks]": {
            "no_selection_tint": "false",
            "tint_on_mouseover": "0",
            "transparent_dolphin_view": "false",
            "transparent_pcmanfm_sidepane": "false",
            "transparent_pcmanfm_view": "false",
        },
        "[ItemView]": {
            "text.normal.color": text,
            "text.normal.inactive.color": inactive,
            "text.focus.color": "#ffffff",
            "text.press.color": "#ffffff",
            "text.toggle.color": "#ffffff",
            "text.toggle.inactive.color": "#ffffff",
            "frame.expansion": "0",
            "frame.left": "0",
            "frame.right": "0",
            "frame.top": "2",
            "frame.bottom": "2",
            "text.margin.left": "10",
            "text.margin.right": "10",
            "text.margin.top": "4",
            "text.margin.bottom": "4",
        },
        "[PanelButtonCommand]": {
            "frame.top": "3",
            "frame.bottom": "3",
            "frame.left": "3",
            "frame.right": "3",
            "text.normal.color": text,
            "text.normal.inactive.color": inactive,
            "text.focus.color": text,
            "text.press.color": text,
            "text.toggle.color": "#ffffff",
            "text.toggle.inactive.color": "#ffffff",
            "text.shadow": "false",
            "text.margin.top": "4",
            "text.margin.bottom": "4",
            "text.margin.left": "8",
            "text.margin.right": "8",
        },
        "[ToolbarButton]": {
            "text.normal.color": text,
            "text.normal.inactive.color": inactive,
            "text.focus.color": text,
            "text.press.color": text,
            "text.toggle.color": "#ffffff",
            "text.toggle.inactive.color": "#ffffff",
        },
        "[LineEdit]": {
            "text.normal.color": text,
            "text.normal.inactive.color": inactive,
            "text.focus.color": text,
            "text.press.color": text,
            "text.toggle.color": text,
        },
        "[TitleBar]": {
            "text.normal.color": inactive,
            "text.focus.color": text,
            "text.bold": "false",
            "text.italic": "false",
            "indicator.size": "12",
        },
        "[MenuItem]": {
            "text.normal.color": text,
            "text.focus.color": "#ffffff",
            "text.press.color": "#ffffff",
            "text.toggle.color": "#ffffff",
            "frame.top": "4",
            "frame.bottom": "4",
            "frame.left": "6",
            "frame.right": "6",
            "text.margin.left": "8",
            "text.margin.right": "8",
            "text.margin.top": "4",
            "text.margin.bottom": "4",
            "text.shadow.alpha": "0",
        },
        "[Menu]": {
            "frame.top": "6",
            "frame.bottom": "6",
            "frame.left": "6",
            "frame.right": "6",
            "text.normal.color": text,
            "frame.expansion": "0",
        },
        "[ScrollbarSlider]": {
            "frame.left": "2",
            "frame.right": "2",
            "frame.top": "2",
            "frame.bottom": "2",
            "indicator.element": "none",
            "indicator.size": "0",
        },
        "[ToolTip]": {
            "frame.top": "5",
            "frame.bottom": "5",
            "frame.left": "8",
            "frame.right": "8",
            "text.shadow": "0",
        },
    }


def general_colors(dark: bool, tones: dict[str, str]) -> str:
    accent = tones["accent"]
    inactive_accent = tones["inactive"]
    if dark:
        return f"""[GeneralColors]
window.color=#1c1c1d
inactive.window.color=#18181a
base.color=#2c2c2d
inactive.base.color=#272829
alt.base.color=#3c3c3d
inactive.alt.base.color=#353536
button.color=#3c3c3d
light.color=#4a4a4d
mid.light.color=#3c3c3d
dark.color=#141415
mid.color=#262628
highlight.color={accent}
inactive.highlight.color={inactive_accent}
tooltip.base.color=#3c3c3d
text.color=#ffffff
inactive.text.color=#a0a0a3
window.text.color=#ffffff
inactive.window.text.color=#a0a0a3
button.text.color=#ffffff
disabled.text.color=#888888a0
tooltip.text.color=#ffffff
highlight.text.color=#ffffff
inactive.highlight.text.color=#ffffff
link.color={accent}
link.visited.color=#8266ff
progress.indicator.text.color=#ffffff"""
    return f"""[GeneralColors]
window.color=#f5f6fa
inactive.window.color=#f1f3f8
base.color=#ffffff
inactive.base.color=#fafbfd
alt.base.color=#f2f4f5
inactive.alt.base.color=#eef0f3
button.color=#f2f4f5
light.color=#ffffff
mid.light.color=#f5f6fa
dark.color=#d3d7e0
mid.color=#e4e7ee
highlight.color={accent}
inactive.highlight.color={inactive_accent}
tooltip.base.color=#2c2c2d
text.color=#323238
inactive.text.color=#64646e
window.text.color=#323238
inactive.window.text.color=#64646e
button.text.color=#323238
disabled.text.color=#64646eb0
tooltip.text.color=#ffffff
highlight.text.color=#ffffff
inactive.highlight.text.color=#ffffff
link.color={accent}
link.visited.color=#8266ff
progress.indicator.text.color=#ffffff"""


def write_config(base_config: Path, target: Path, general_colors: str, dark: bool,
                 tones: dict[str, str]) -> None:
    text = base_config.read_text(encoding="utf-8")
    lines = text.splitlines()
    overrides = config_overrides(dark, tones)
    sections: list[tuple[str, list[str]]] = []
    wrote_general_colors = False
    for line in lines:
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            if stripped == "[GeneralColors]":
                colors = [line for line in general_colors.rstrip("\n").splitlines()
                          if line.strip() != "[GeneralColors]"]
                sections.append((stripped, colors))
                wrote_general_colors = True
                continue
            sections.append((stripped, []))
            continue
        if not sections:
            sections.append(("", []))
        if sections[-1][0] == "[GeneralColors]":
            continue
        sections[-1][1].append(line)
    if not wrote_general_colors:
        colors = [line for line in general_colors.rstrip("\n").splitlines()
                  if line.strip() != "[GeneralColors]"]
        sections.append(("[GeneralColors]", colors))

    out: list[str] = []
    for name, section_lines in sections:
        if name in overrides:
            wanted = overrides[name]
            replaced: set[str] = set()
            new_lines: list[str] = []
            for line in section_lines:
                key = line.strip().split("=", 1)[0]
                if key in wanted:
                    if key not in replaced:
                        new_lines.append(f"{key}={wanted[key]}")
                        replaced.add(key)
                else:
                    new_lines.append(line)
            for key, value in wanted.items():
                if key not in replaced:
                    new_lines.append(f"{key}={value}")
            section_lines = new_lines
        if name == "[%General]":
            fixed: list[str] = []
            for line in section_lines:
                key = line.strip().split("=", 1)[0]
                if key == "author":
                    fixed.append("author=Cutefish Enhancements")
                elif key == "comment":
                    fixed.append("comment=Cutefish 1.0: flat surfaces, accent selection, Cutefish controls")
                else:
                    fixed.append(line)
            section_lines = fixed
        if name:
            out.append(name)
        out.extend(section_lines)
    target.write_text("\n".join(out) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--variant", choices=("light", "dark"), default="light")
    parser.add_argument("--base", type=Path, default=None)
    parser.add_argument("--accent", default="0",
                        help="Accent colour: index 0-6, name (blue, red, green, purple, pink, orange, grey) or hex")
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()

    dark = args.variant == "dark"
    base = args.base or Path("/usr/share/Kvantum/KvMojave" if dark else "/usr/share/Kvantum/KvMojaveLight")
    base_name = "KvMojave" if dark else "KvMojaveLight"
    accent_arg = args.accent.strip().lower()
    if accent_arg.isdigit() and 0 <= int(accent_arg) < len(ACCENTS):
        accent_key, accent_hex, suffix = ACCENTS[int(accent_arg)]
    else:
        found = next((a for a in ACCENTS if accent_arg in (a[0], a[1].lower())), None)
        if found:
            accent_key, accent_hex, suffix = found
        elif re.fullmatch(r"#[0-9a-f]{6}", accent_arg):
            accent_key, accent_hex, suffix = accent_arg, accent_arg, accent_arg[1:].upper()
        else:
            raise SystemExit(f"Unknown accent colour: {args.accent}")
    theme_name = ("CutefishGlassDark" if dark else "CutefishGlass") + suffix
    tones = accent_tones(accent_hex, dark)
    general = general_colors(dark, tones)
    svg = base / f"{base_name}.svg"
    config = base / f"{base_name}.kvconfig"
    if not svg.is_file() or not config.is_file():
        raise SystemExit(f"Kvantum base theme not found in {base}. Install the kvantum package first.")

    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    text = svg.read_text(encoding="utf-8")
    out_svg = out / f"{theme_name}.svg"
    # Recolour first, then put the Cutefish indicator drawing in with its
    # exact plate and ink colours.
    text = use_cutefish_titlebar_buttons(
        HEX.sub(lambda m: recolour(m, dark, tones), text), args.variant, base_name)
    text = cutefish_surfaces(text, args.variant, tones)
    out_svg.write_text(text, encoding="utf-8")
    write_config(config, out / f"{theme_name}.kvconfig", general, dark, tones)
    (out / "README.txt").write_text(
        f"{theme_name} for Kvantum, generated from the kvantum package's {base_name} base,\n"
        f"with the Cutefish {accent_key} accent.\n"
        "Rebuild with make-cutefish-glass.py after a kvantum update.\n",
        encoding="utf-8",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
