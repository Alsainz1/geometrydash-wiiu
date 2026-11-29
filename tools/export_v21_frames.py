"""Export the GD 2.1 frames this port uses from the player's copy of Geometry
Dash into assets/gfx/v21/, with the sprites_v21.t3s list build_assets.py
packs them from.

    python3 tools/export_v21_frames.py "/path/to/Geometry Dash/Resources"

The order is the sheet's: source/objects_v21.h numbers the textures from
V21_TEXTURE_START in this order, and spider_anim.inc's spider_part_tex points
at 5..13. Only add frames at the end.
"""
import sys
from pathlib import Path

import gdsheet
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
FRAMES = [
    "dropRing_01_001.png",          # 0  black orb (1330)
    "portal_17_back_001.png",       # 1  spider portal (1331)
    "portal_17_front_001.png",      # 2
    "bump_02_001.png",              # 3  red pad (1332)
    "ring_02_001.png",              # 4  red orb (1333)
    "spider_01_01_001.png",         # 5  the spider's parts
    "spider_01_01_2_001.png",       # 6
    "spider_01_01_extra_001.png",   # 7
    "spider_01_02_001.png",         # 8
    "spider_01_02_2_001.png",       # 9
    "spider_01_03_001.png",         # 10
    "spider_01_03_2_001.png",       # 11
    "spider_01_04_001.png",         # 12
    "spider_01_04_2_001.png",       # 13
    "dashRing_01_001.png",          # 14 dash orb (1704)
    "dashRing_02_001.png",          # 15 pink dash orb (1751)
    "block011_light_10_001.png",    # 16 (1376)
    "d_zag_01_001.png",             # 17 (1697)
    "fireball_01_001.png",          # 18 (1582)
    "fireball_02_001.png",          # 19 (1583)
    "bladeTrap02_001.png",          # 20 (1702)
] + [
    # 21-32: the dash's flame (graphics.c spawn_dash_fire), 33-44 its outline,
    # 45-53 the burst where a dash starts
    f"playerDash2_{i:03d}.png" for i in range(1, 13)
] + [f"playerDash2_outline_{i:03d}.png" for i in range(1, 13)
] + [f"playerDash2_boom2_{i:03d}.png" for i in range(1, 10)
] + [
    # 54-66: the bat (1584, GJBeast04): body, wing and eye, its big wing's
    # four flaps (04-07), and their glows
    "GJBeast04_01_glow_001.png", "GJBeast04_02_glow_001.png", "GJBeast04_04_glow_001.png",
    "GJBeast04_01_001.png", "GJBeast04_02_001.png", "GJBeast04_03_001.png", "GJBeast04_04_001.png",
    "GJBeast04_05_001.png", "GJBeast04_06_001.png", "GJBeast04_07_001.png",
    "GJBeast04_05_glow_001.png", "GJBeast04_06_glow_001.png", "GJBeast04_07_glow_001.png",
    # 67: the spider portal's icon
    "portal_17_extra_2_001.png",
    # 68-71: the spider's glow, its parts 1-4 (graphics.c SPIDER_GLOW_TEX)
    "spider_01_01_glow_001.png", "spider_01_02_glow_001.png",
    "spider_01_03_glow_001.png", "spider_01_04_glow_001.png",
    # 72-79: the spider's teleport streak (GJ_GameSheet04, graphics.c spawn_spider_dash)
] + [f"spiderDash_{i:03d}.png" for i in range(1, 9)] + [
    # 80-81: the custom (toggle) orb (1594) and its color layer
    "ring_custom_01_001.png", "ring_custom_01_color_001.png",
    # 82-83: the fireballs' color layers (their second color)
    "fireball_01_color_001.png", "fireball_02_color_001.png",
    # 84 on: the animated 2.1 objects' frames (mkanim_v21.py FRAME_ANIMS):
    # the waterfall, the lava top, the zigzag, the second fireball
] + [f"waterfallAnim_{i:03d}.png" for i in range(1, 11)] + [f"waterfallAnim_color_{i:03d}.png" for i in range(1, 11)] + [f"lava_top_{i:03d}.png" for i in range(1, 9)] + [f"d_zag_01_{i:03d}.png" for i in range(1, 4)] + [f"fireball_02_{i:03d}.png" for i in range(1, 4)] + [f"fireball_02_color_{i:03d}.png" for i in range(1, 4)] + [
    # the sparkles (1519): GD's starAnim, 11 frames
] + [f"starAnim_{i:03d}.png" for i in range(1, 12)
    # the collectible coin's spin (1614, FireSheet_01): 4 frames, their color
] + [f"smallCoin_{i:02d}_001.png" for i in range(1, 5)] + [f"smallCoin_{i:02d}_color_001.png" for i in range(1, 5)] + [
    # the 3D faces GD's code adds to the persp lines (mkobjects_v21.py PERSP)
    "persp_block011_01_001.png", "persp_block011_01_color_001.png",
    "persp_block011_01b_001.png", "persp_block011_01b_color_001.png",
    "persp_block011_02_001.png", "persp_block011_02_color_001.png",
    "persp_block011_03_001.png", "persp_block011_03_color_001.png",
    "persp_block013_06_001.png", "persp_block013_08_001.png",
    # the lava top's color layer (1591, 1593: the lava under its wave)
] + [f"lava_top_color_{i:03d}.png" for i in range(1, 9)]

# the spider portal's badge (removed, as all portals'): 1x1 blanks, so the
# sprites after them keep their numbers
BLANK = {"portal_17_extra_001.png", "portal_17_extra_2_001.png"}


def all_frames():
    """FRAMES, then the sprites of the objects tools/plan_level_objects.py
    planned (tools/v21_auto.json: each one's frame and _color layer), once
    each: the sheet's order, which mkobjects_v21.py numbers the textures by"""
    import json
    out = list(FRAMES)
    auto = ROOT / "tools" / "v21_auto.json"
    if auto.exists():
        for o in json.loads(auto.read_text()):
            for name in (o["frame"], o["color"]):
                if name and name not in out:
                    out.append(name)
    if "portal_17_extra_001.png" not in out:
        out.append("portal_17_extra_001.png")
    return out


def main(resources):
    resources = Path(resources)
    frames = {}
    # the glow sheet first: where a name is in both, the main sheets win
    for sheet in ("GJ_GameSheetGlow", "FireSheet_01", "GJ_GameSheet", "GJ_GameSheet02", "GJ_GameSheet03", "GJ_GameSheet04"):
        frames.update(gdsheet.load_sheet(resources / f"{sheet}.plist"))
    out = ROOT / "assets" / "gfx" / "v21"
    out.mkdir(parents=True, exist_ok=True)
    names = all_frames()
    for name in names:
        if name in BLANK:
            Image.new("RGBA", (1, 1)).save(out / name)  # the removed portal badges
            continue
        gdsheet.frame_image(frames[name]).save(out / name)
    # (edge: each sprite's border pixels repeated around it, so tiles don't
    # pick up their neighbours' pixels at their edges: the seams)
    (out / "sprites_v21.t3s").write_text("--atlas --border edge -f rgba8888 -z auto\n" + "\n".join(names) + "\n")
    print(len(names), "frames")


if __name__ == "__main__":
    main(sys.argv[1])
