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

HEX = re.compile(r"#[0-9a-fA-F]{6}\b")

# Cutefish light palette (cutefish-toolkit src/ui/theme.cpp, Theme::light):
# window #f5f6fa, base #ffffff, alternate #f2f4f5, text #323238, disabled
# #64646e, accent #1a76ff.
GENERAL_COLORS_LIGHT = """[GeneralColors]
window.color=#f5f6fa
inactive.window.color=#f1f3f8
base.color=#ffffff
inactive.base.color=#fafbfd
alt.base.color=#f2f4f5
inactive.alt.base.color=#eef0f3
button.color=#ffffff
light.color=#ffffff
mid.light.color=#f5f6fa
dark.color=#d3d7e0
mid.color=#e4e7ee
highlight.color=#1a76ff
inactive.highlight.color=#6ba5ff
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
link.color=#1a76ff
link.visited.color=#8266ff
progress.indicator.text.color=#ffffff
"""

# Cutefish dark palette (Theme::dark): window #1c1c1d, base #2c2c2d,
# alternate #3c3c3d, text #ffffff, disabled #888888, accent #1a76ff.
GENERAL_COLORS_DARK = """[GeneralColors]
window.color=#1c1c1d
inactive.window.color=#18181a
base.color=#2c2c2d
inactive.base.color=#272829
alt.base.color=#3c3c3d
inactive.alt.base.color=#353536
button.color=#2c2c2d
light.color=#4a4a4d
mid.light.color=#3c3c3d
dark.color=#141415
mid.color=#262628
highlight.color=#1a76ff
inactive.highlight.color=#4d8fe6
tooltip.base.color=#3c3c3d
text.color=#ffffff
inactive.text.color=#888888
window.text.color=#ffffff
inactive.window.text.color=#888888
button.text.color=#ffffff
disabled.text.color=#888888a0
tooltip.text.color=#ffffff
highlight.text.color=#ffffff
inactive.highlight.text.color=#ffffff
link.color=#1a76ff
link.visited.color=#8266ff
progress.indicator.text.color=#ffffff
"""


def clamp(value: float) -> int:
    return max(0, min(255, round(value)))


def cool_neutral(r: float, g: float, b: float) -> tuple[int, int, int]:
    # Light bases: keep the luminance and contrast, add the light blue-white
    # tint of Cutefish's light surfaces (#f5f6fa, #ffffff, #323238).
    return (
        clamp(r * 0.965 + 2),
        clamp(g * 0.970 + 3),
        clamp(b * 0.975 + 6),
    )


def dark_neutral(r: float, g: float, b: float) -> tuple[int, int, int]:
    # Dark bases: keep the luminance, remove the warm gray tint so the
    # surfaces become Cutefish's neutral graphite (#1c1c1d, #2c2c2d, #3c3c3d).
    lum = 0.299 * r + 0.587 * g + 0.114 * b
    return (
        clamp(lum * 0.985),
        clamp(lum * 0.985),
        clamp(lum * 0.990 + 1),
    )


def accent_blue(r: int, g: int, b: int) -> tuple[int, int, int]:
    h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    # Blue and violet-blue accents become the Cutefish accent family.
    if 0.52 <= h <= 0.80 and s >= 0.25:
        s = min(0.90, max(0.55, s * 0.90))
        rr, gg, bb = colorsys.hsv_to_rgb(217.0 / 360.0, s, min(1.0, max(0.35, v)))
        return clamp(rr * 255), clamp(gg * 255), clamp(bb * 255)
    return r, g, b


def recolour(match: re.Match[str], dark: bool) -> str:
    hex_value = match.group(0)
    r, g, b = int(hex_value[1:3], 16), int(hex_value[3:5], 16), int(hex_value[5:7], 16)
    if max(r, g, b) - min(r, g, b) <= 16:
        nr, ng, nb = dark_neutral(r, g, b) if dark else cool_neutral(r, g, b)
    else:
        nr, ng, nb = accent_blue(r, g, b)
    return f"#{nr:02x}{ng:02x}{nb:02x}"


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


def cutefish_surfaces(svg: str, variant: str) -> str:
    """Flat opaque Cutefish surfaces and accent selection in the Kvantum SVG."""
    dark = variant == "dark"
    accent = "#1a76ff"
    menu = "#3c3c3d" if dark else "#ffffff"
    lineedit = "#232324" if dark else "#ffffff"
    tooltip = "#3c3c3d" if dark else "#2c2c2d"

    def set_style_fill(element_id: str, color: str, drop_opacity: bool = False) -> None:
        nonlocal svg
        pattern = re.compile(r'<[^>]*\bid="' + re.escape(element_id) + r'"[^>]*>')

        def repl(match: re.Match[str]) -> str:
            tag = match.group(0)
            style = re.search(r'style="([^"]*)"', tag)
            if style:
                props = [p for p in style.group(1).split(';') if p and not p.startswith('fill:')]
                if drop_opacity:
                    props = [p for p in props if not p.startswith('opacity:')]
                props.insert(0, f"fill:{color}")
                tag = tag[:style.start()] + f'style="{";".join(props)}"' + tag[style.end():]
            elif re.search(r'\bfill="[^"]*"', tag):
                tag = re.sub(r'\bfill="[^"]*"', f'fill="{color}"', tag, count=1)
            return tag

        svg = pattern.sub(repl, svg)

    set_style_fill("menu-normal", menu, drop_opacity=True)
    set_style_fill("lineedit-normal", lineedit)
    set_style_fill("tooltip-normal", tooltip)
    # Item view selection and toggled rows: solid Cutefish accent capsule.
    svg = re.sub(
        r'(<path\b[^>]*?style=")([^"]*)("[^>]*\bid="itemview-(?:pressed|toggled)[^"]*")',
        lambda m: m.group(1) + re.sub(r'fill:[^;]+', f'fill:{accent}', m.group(2)) + m.group(3),
        svg,
    )
    return svg


def config_overrides(dark: bool) -> dict[str, dict[str, str]]:
    text = "#ffffff" if dark else "#323238"
    inactive = "#a0a0a3" if dark else "#64646e"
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
            "transparent_dolphin_view": "true",
            "transparent_pcmanfm_sidepane": "true",
            "transparent_pcmanfm_view": "true",
        },
        "[ItemView]": {
            "text.normal.color": "#ffffff",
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
            "text.press.color": "#ffffff",
            "text.toggle.color": "#ffffff",
            "text.shadow": "false",
            "text.margin.top": "4",
            "text.margin.bottom": "4",
            "text.margin.left": "8",
            "text.margin.right": "8",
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


def write_config(base_config: Path, target: Path, general_colors: str, dark: bool) -> None:
    text = base_config.read_text(encoding="utf-8")
    lines = text.splitlines()
    overrides = config_overrides(dark)
    sections: list[tuple[str, list[str]]] = []
    wrote_general_colors = False
    for line in lines:
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            if stripped == "[GeneralColors]":
                sections.append((stripped, general_colors.rstrip("\n").splitlines()))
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
        sections.append(("[GeneralColors]", general_colors.rstrip("\n").splitlines()))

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
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()

    dark = args.variant == "dark"
    base = args.base or Path("/usr/share/Kvantum/KvMojave" if dark else "/usr/share/Kvantum/KvMojaveLight")
    base_name = "KvMojave" if dark else "KvMojaveLight"
    theme_name = "CutefishGlassDark" if dark else "CutefishGlass"
    general_colors = GENERAL_COLORS_DARK if dark else GENERAL_COLORS_LIGHT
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
    text = use_cutefish_titlebar_buttons(HEX.sub(lambda m: recolour(m, dark), text), args.variant, base_name)
    text = cutefish_surfaces(text, args.variant)
    out_svg.write_text(text, encoding="utf-8")
    write_config(config, out / f"{theme_name}.kvconfig", general_colors, dark)
    (out / "README.txt").write_text(
        f"{theme_name} for Kvantum, generated from the kvantum package's {base_name} base.\n"
        "Rebuild with make-cutefish-glass.py after a kvantum update.\n",
        encoding="utf-8",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
