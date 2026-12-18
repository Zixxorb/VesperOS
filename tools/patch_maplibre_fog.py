#!/usr/bin/env python3
# Patches app/assets/map3d/maplibre-gl.js (MapLibre GL JS 5.24.1): the 3D ground's haze worked out
# per pixel. Run again after any MapLibre update (it says so if the shader has changed).
#
# Why: MapLibre works out the haze ("fog") depth once per mesh corner, from a camera whose near
# limit is kilometres out, and lets the GPU blend it across each triangle. At eye level a triangle
# under you has corners behind the camera, where that depth is meaningless (huge, or infinite),
# and the blend gave the ground at your feet haze far past 100%: pure colours (blue and black
# squares on the user's phone, 2026-12-17), worst while finer ground is still loading. The haze
# camera's own two values (its z and w) do blend exactly, so they go to the pixel as they are and
# the depth is worked out there, in full precision: nearer than the haze's start (or behind you)
# is no haze; past its end is full haze. Distant haze looks as before.
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "app/assets/map3d/maplibre-gl.js"
s = open(path, encoding="utf-8").read()
NOTE = "/* Vesper: the 3D ground's haze worked out per pixel (tools/patch_maplibre_fog.py) */\n"
if "v_fog_zw" in s:
    print("already patched")
    sys.exit(0)
a = s.find("terrain:Ut(")
b = s.find("terrainDepth:", a)
if not 0 < a < b:
    sys.exit("the terrain shader isn't where it was (MapLibre updated?): look again")
t = s[a:b]
reps = [
    ("in float v_fog_depth;", "in highp vec2 v_fog_zw;"),
    ("void main() {vec4 surface_color=texture(u_texture,",
     "void main() {highp float v_fog_depth=v_fog_zw.y>0.0 ? clamp(v_fog_zw.x/v_fog_zw.y*0.5+0.5,0.0,1.0) : 0.0;"
     "vec4 surface_color=texture(u_texture,"),
    ("out float v_fog_depth;", "out highp vec2 v_fog_zw;"),
    ("v_fog_depth=pos.z/pos.w*0.5+0.5;}", "v_fog_zw=pos.zw;}"),
]
for old, new in reps:
    if t.count(old) != 1:
        sys.exit("the terrain shader has changed (MapLibre updated?): look again at " + old)
    t = t.replace(old, new)
s = s[:a] + t + s[b:]
head = s.find("*/\n")
if not s.startswith("/**") or head < 0:
    sys.exit("no licence header at the top")
s = s[:head + 3] + NOTE + s[head + 3:]
open(path, "w", encoding="utf-8").write(s)
print("patched")
