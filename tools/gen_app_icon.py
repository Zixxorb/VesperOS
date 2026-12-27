#!/usr/bin/env python3
# The Vesper app's icon (app/assets/icon/): the Vesper mark from tools/gen_logo.py (its dark
# colours) over the evening of the boards' start screen and the app's home screen. icon.svg: the whole
# icon (iOS, older Android); foreground.svg: the mark alone, smaller, for Android's adaptive icons and
# notifications; background.svg: the evening alone (each phone crops it to its own shape). Then: rsvg-convert to PNG and `dart run flutter_launcher_icons`
# in app/ (see app/README.md).
import sys

out = sys.argv[1] if len(sys.argv) > 1 else "app/assets/icon"
def evening(k=1.0):  # sky, a few stars clear of the mark, two hills; k: drawn smaller about the middle (past the edges it goes on)
    import math
    def hill(base, h, ph, c):
        pts = " ".join(f"{x} {base - h * (math.sin(x / 1024 * 5 + ph) + 0.5 * math.sin(x / 1024 * 11 + ph * 2)):.1f}" for x in range(-512, 1537, 16))
        return f'<path d="M-512 1600 L{pts} L1536 1600 Z" fill="{c}"/>'
    stars = "".join(f'<circle cx="{x}" cy="{y}" r="{r}" fill="#FFFFFF" opacity="{o}"/>' for x, y, r, o in
                    [(330, 190, 6, .8), (520, 150, 5, .6), (700, 215, 7, .85), (215, 330, 5, .6), (820, 345, 6, .7), (180, 520, 6, .7),
                     (850, 560, 5, .6), (430, 235, 4, .5), (120, 170, 5, .6), (900, 130, 6, .7)])
    return (f'<g transform="translate({512 - 512 * k:.1f} {512 - 512 * k:.1f}) scale({k})">'
            '<defs><linearGradient id="e" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="0" y2="1024"><stop offset="0" stop-color="#0B0918"/>'
            '<stop offset="0.5" stop-color="#1F1840"/><stop offset="0.85" stop-color="#54418F"/></linearGradient></defs>'
            f'<rect x="-512" y="-512" width="2048" height="2048" fill="url(#e)"/>{stars}'
            + hill(800, 26, 1.2, "#1B1638") + hill(880, 20, 3.9, "#0D0A1C") + "</g>")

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
    back = evening() if bg else ""
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">{back}'
            f'<g transform="translate({tx:.2f} {ty:.2f}) scale({s:.4f})">{MARK}</g></svg>\n')

open(f"{out}/icon.svg", "w").write(svg(0.54, True))
open(f"{out}/foreground.svg", "w").write(svg(0.36, False))  # inside the adaptive icon's safe circle
open(f"{out}/background.svg", "w").write('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">' + evening(0.70) + "</svg>\n")
