#!/usr/bin/env python3
# The Vesper app's icon (app/assets/icon/): the Vesper mark from tools/gen_logo.py (its dark
# colours) on the app's night background. icon.svg: the whole icon (iOS, older Android);
# foreground.svg: the mark alone, smaller, for Android's adaptive icons (each phone crops the
# background to its own shape). Then: rsvg-convert to PNG and `dart run flutter_launcher_icons`
# in app/ (see app/README.md).
import sys

out = sys.argv[1] if len(sys.argv) > 1 else "app/assets/icon"
BG = "#0E1020"
# the mark's drawing (gen_logo.py's, 240 x 200 units; it spans x 26-214, y 26-174)
MARK = ('<defs><mask id="s" maskUnits="userSpaceOnUse" x="0" y="0" width="240" height="200"><rect width="240" height="200" fill="white"/>'
        '<path d="M48 40 L90 40 L120 140 L150 40 L192 40 L138 160 L102 160 Z" fill="black" stroke="black" stroke-width="7" stroke-linejoin="round"/></mask>'
        '<mask id="l" maskUnits="userSpaceOnUse" x="0" y="0" width="240" height="200"><rect width="240" height="200" fill="white"/>'
        '<rect x="0" y="104" width="240" height="32" fill="black"/></mask></defs>'
        '<path d="M90 114 A30 30 0 0 1 150 114 Z" fill="#FF8FB1" mask="url(#s)"/>'
        '<path d="M48 40 L90 40 L120 140 L150 40 L192 40 L138 160 L102 160 Z" fill="#9B3D8F"/>'
        '<path d="M66 26 L26 26 L94 174 L146 174 L214 26 L174 26" fill="none" stroke="#B8E1FF" stroke-width="5" mask="url(#l)"/>'
        '<path d="M120 42 Q120 57 129 57 Q120 57 120 72 Q120 57 111 57 Q120 57 120 42 Z" fill="#F2A33A"/>')

def svg(width_frac, bg):
    s = 1024 * width_frac / 188.0          # the mark's 188 units across -> this share of 1024
    tx, ty = 512 - 120 * s, 512 - 100 * s  # its centre (120, 100) in the middle
    back = f'<rect width="1024" height="1024" fill="{bg}"/>' if bg else ""
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">{back}'
            f'<g transform="translate({tx:.2f} {ty:.2f}) scale({s:.4f})">{MARK}</g></svg>\n')

open(f"{out}/icon.svg", "w").write(svg(0.54, BG))
open(f"{out}/foreground.svg", "w").write(svg(0.36, None))  # inside the adaptive icon's safe circle
