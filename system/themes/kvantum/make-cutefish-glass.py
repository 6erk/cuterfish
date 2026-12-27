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
    out_svg.write_text(HEX.sub(recolour, text), encoding="utf-8")
    write_config(config, out / "CutefishGlass.kvconfig")
    (out / "README.txt").write_text(
        "CutefishGlass for Kvantum, generated from the kvantum package's KvMojaveLight base.\n"
        "Rebuild with make-cutefish-glass.py after a kvantum update.\n",
        encoding="utf-8",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
