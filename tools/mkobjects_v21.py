"""Write source/objects_v21_rows.inc and objects_v21_defs.inc: the GD 2.1
objects this port has, after 2.0's last (1329), up to GAME_OBJECT_COUNT_V21.

    python3 tools/mkobjects_v21.py

Each row is a GameObject (objects.h): texture, glow, x, y, z layer, z order,
default color channel, color type, swap, opacity, children, hitbox, detail
channel. Textures are V21_TEXTURE_START + the frame's place in
tools/export_v21_frames.py, or a 2.0 sheet texture (2000+) where 2.0 already
has the sprite. The ids and frame names come from GeometryDash.exe's own
id -> frame table; sizes and layers follow the 2.0 objects they are like.
"""
from pathlib import Path
from export_v21_frames import all_frames

ROOT = Path(__file__).resolve().parents[1]
COUNT = 1860  # GAME_OBJECT_COUNT_V21 (objects_v21.h): the highest id here + 1

V21 = "V21_TEXTURE_START + "

# hitboxes and children, by name
DEFS = {
    "hitbox_v21_orb": "{ HITBOX_SPECIAL, 0.00, 0.00, 36.00, 36.00, COLLISION_BOX }",
    "hitbox_v21_1331": "{ HITBOX_SPECIAL, 0.00, 0.00, 34.00, 86.00, COLLISION_BOX }",
    "hitbox_v21_pad": "{ HITBOX_SPECIAL, 0.00, 0.00, 25.00, 5.00, COLLISION_BOX }",
    # the fireballs and the blade: round hazards (the comet's head is at its
    # front, 22 ahead of its middle; the hitbox turns with it)
    "hitbox_v21_1582": "{ HITBOX_HAZARD, 0.00, 0.00, 9.00, 9.00, COLLISION_CIRCLE }",
    "hitbox_v21_1583": "{ HITBOX_HAZARD, 22.00, 0.00, 9.00, 9.00, COLLISION_CIRCLE }",
    "hitbox_v21_1702": "{ HITBOX_HAZARD, 0.00, 0.00, 11.00, 11.00, COLLISION_CIRCLE }",
    # the D block: touched while dashing, the dash ends
    "hitbox_v21_dblock": "{ HITBOX_SPECIAL, 0.00, 0.00, 30.00, 30.00, COLLISION_BOX }",
    # the bat: its body (the 2.0 monsters are hazards too)
    "hitbox_v21_1584": "{ HITBOX_HAZARD, 0.00, 0.00, 10.00, 10.00, COLLISION_CIRCLE }",
}
CHILDREN = {
    # the bat (1584): its body's glow is the row's own sprite; the other
    # glows behind it, then the wing, body, eye and big wing's four flaps
    # (objects_v21_anim.inc poses each, and hides the flaps not shown). The
    # glows in the bat's own color, as GD (black: the glow color drew it white)
    "children_v21_1584": [
        "{ V21_TEXTURE_START + 55, 0.00, 0.00, 1.00, 1.00, 0, 0, -1, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 56, 0.00, 0.00, 1.00, 1.00, 0, 0, -1, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 64, 0.00, 0.00, 1.00, 1.00, 0, 0, -1, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 65, 0.00, 0.00, 1.00, 1.00, 0, 0, -1, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 66, 0.00, 0.00, 1.00, 1.00, 0, 0, -1, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 58, 0.00, 0.00, 1.00, 1.00, 0, 0, 1, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 57, 0.00, 0.00, 1.00, 1.00, 0, 0, 2, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 59, 0.00, 0.00, 1.00, 1.00, 0, 0, 3, 0, 0.00, COLOR_TYPE_DETAIL, 1.00 }",
        "{ V21_TEXTURE_START + 60, 0.00, 0.00, 1.00, 1.00, 0, 0, 4, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 61, 0.00, 0.00, 1.00, 1.00, 0, 0, 4, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 62, 0.00, 0.00, 1.00, 1.00, 0, 0, 4, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
        "{ V21_TEXTURE_START + 63, 0.00, 0.00, 1.00, 1.00, 0, 0, 4, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
    ],
    # the lava top's color layer (the lava under the wave), in the detail
    # color: under the wave (animated with it, mkanim_v21.py)
    "children_v21_lava": [
        f"{{ V21_TEXTURE_START + {all_frames().index('lava_top_color_001.png')}, 0.00, 0.00, 1.00, 1.00, 0, 0, -1, 0, 0.00, COLOR_TYPE_DETAIL, 1.00 }}",
    ],
    # the custom orb (1594): its color layer under the ring, in its main color
    "children_v21_1594": [
        "{ V21_TEXTURE_START + 81, 0.00, 0.00, 1.00, 1.00, 0, 0, -1, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
    ],
    # the fireballs' second color (the level's detail channel)
    # (the bright core over the flame: behind it, the flame hid it)
    "children_v21_1582": [
        "{ V21_TEXTURE_START + 82, 0.00, 0.00, 1.00, 1.00, 0, 0, 1, 0, 0.00, COLOR_TYPE_DETAIL, 1.00 }",
    ],
    "children_v21_1583": [
        "{ V21_TEXTURE_START + 83, 0.00, 0.00, 1.00, 1.00, 0, 0, 1, 0, 0.00, COLOR_TYPE_DETAIL, 1.00 }",
    ],
    # the blade trap's sprite is half a blade: the other half, mirrored
    "children_v21_1702": [
        "{ V21_TEXTURE_START + 20, 0.00, 0.00, 1.00, 1.00, 1, 0, 0, 0, 0.00, COLOR_TYPE_BASE, 1.00 }",
    ],
    "children_v21_1331": [
        # (no badge: GD 2.2's half disc and icon were removed from the portals)
        "{ V21_TEXTURE_START + 2, 0.00, 0.00, 1.00, 1.00, 0, 0, -1, -1, 0.00, COLOR_TYPE_WHITE, 1.00 }",
    ],
}


def _frame_index(name):
    """a frame's place in the 2.1 sheet (export_v21_frames.all_frames)"""
    import sys
    sys.path.insert(0, str(ROOT / "tools"))
    from export_v21_frames import all_frames
    return all_frames().index(name)


def EMPTY_WITH_HITBOX(hitbox):
    """nothing drawn, maybe a hitbox (the special blocks, the emitters)"""
    return f"{{ -1, -1, 0.00, 0.00, 0, 0, 0, COLOR_TYPE_WHITE, 0, 1.00, 0, NULL, {hitbox or 'NULL'}, 0 }}"


def row(tex, z_layer, z_order, base, ctype, children=None, hitbox=None, detail=0, glow=-1):
    n = len(CHILDREN[children]) if children else 0
    return (f"{{ {tex}, {glow}, 0.00, 0.00, {z_layer}, {z_order}, {base}, {ctype}, 0, 1.00, {n}, "
            f"{children or 'NULL'}, {hitbox or 'NULL'}, {detail} }}")


ROWS = {
    1330: (row(V21 + "0", 3, 12, 0, "COLOR_TYPE_WHITE", hitbox="hitbox_v21_orb"), "black orb, dropRing_01"),
    1331: (row(V21 + "1", 5, 10, 0, "COLOR_TYPE_WHITE", "children_v21_1331", "hitbox_v21_1331"), "spider portal, portal_17"),
    1332: (row(V21 + "3", 3, 12, 0, "COLOR_TYPE_WHITE", hitbox="hitbox_v21_pad"), "red pad, bump_02"),
    1333: (row(V21 + "4", 3, 12, 0, "COLOR_TYPE_WHITE", hitbox="hitbox_v21_orb"), "red orb, ring_02"),
    1334: (row("824", 4, 11, 0, "COLOR_TYPE_WHITE", hitbox="hitbox_203", glow=35), "red speed portal"),
    # 2.0's slopes 886 and 887 without their glow (2.0 has the line sprites)
    1338: (row("2152", 5, 2, 1004, "COLOR_TYPE_BASE", hitbox="hitbox_v2_886"), "slope, blockOutline_14"),
    1339: (row("2155", 5, 2, 1004, "COLOR_TYPE_BASE", hitbox="hitbox_v2_887"), "slope, blockOutline_15"),
    1376: (row(V21 + "16", 3, 9, 1004, "COLOR_TYPE_BASE"), "block011_light_10"),
    # the fireballs are decoration in GD (Fingerdash swings them across its
    # path with rotate triggers: as hazards they killed for nothing)
    1582: (row(V21 + "18", 5, 2, 1004, "COLOR_TYPE_BASE", "children_v21_1582", detail=1005), "fireball_01"),
    1583: (row(V21 + "19", 5, 2, 1004, "COLOR_TYPE_BASE", "children_v21_1583", detail=1005), "fireball_02"),
    # GD 2.1's letter blocks: never drawn in a level (collision.c: D wave slides, J no held jumps, S stops a dash, H no head deaths)
    1755: (EMPTY_WITH_HITBOX("hitbox_v21_dblock"), "D block (the wave slides on blocks)"),
    1813: (EMPTY_WITH_HITBOX("hitbox_v21_dblock"), "J block (no held jumps)"),
    1829: (EMPTY_WITH_HITBOX("hitbox_v21_dblock"), "S block (stops a dash)"),
    1859: (EMPTY_WITH_HITBOX("hitbox_v21_dblock"), "H block (no head deaths)"),
    # 2.1's particle objects: nothing to draw, fire from them (object_particles.c)
    1586: (EMPTY_WITH_HITBOX(None), "particle object (fire)"),
    1700: (EMPTY_WITH_HITBOX(None), "particle object (fire)"),
    # the monsters' colors (as 2.0's 1327): black parts, a white eye
    1584: (row(V21 + "54", 5, 2, 1010, "COLOR_TYPE_BASE", "children_v21_1584", "hitbox_v21_1584", 1011),
           "the bat, GJBeast04 (animated)"),
    1697: (row(V21 + "17", 3, 9, 1004, "COLOR_TYPE_BASE"), "d_zag_01"),
    1702: (row(V21 + "20", 5, 2, 1004, "COLOR_TYPE_BASE", "children_v21_1702", "hitbox_v21_1702"), "bladeTrap02"),
    # the lava top's variation (the same frames; animated: mkanim_v21.py)
    1593: (row(V21 + str(_frame_index("lava_top_001.png")), 1, -7, 1004, "COLOR_TYPE_BASE", "children_v21_lava"), "lava_top (variation)"),
    1591: (row(V21 + str(_frame_index("lava_top_001.png")), 1, -7, 1004, "COLOR_TYPE_BASE", "children_v21_lava"), "lava_top"),
    # 2.1's sparkles: GD's starAnim (animated: mkanim_v21.py)
    1519: (row(V21 + str(_frame_index("starAnim_004.png")), 3, 9, 1004, "COLOR_TYPE_BASE"), "sparkles, starAnim"),
    1704: (row(V21 + "14", 3, 12, 0, "COLOR_TYPE_WHITE", hitbox="hitbox_v21_orb"), "dash orb, dashRing_01"),
    # GD 2.1's custom (toggle) orb: tapped, it toggles its group (collision.c)
    1594: (row(V21 + "80", 3, 12, 1004, "COLOR_TYPE_WHITE", "children_v21_1594", "hitbox_v21_orb"), "custom orb, ring_custom_01"),
    1751: (row(V21 + "15", 3, 12, 0, "COLOR_TYPE_WHITE", hitbox="hitbox_v21_orb"), "pink dash orb, dashRing_02"),
}


def slope21_tile(oid, frame, color):
    """GD 2.1's 2:1 slope tiles (1796, 1802; GD's table names the slope's
    line, blockOutline_15, for them): the block art of 1795/1801 over the
    2:1 slope's 60x30 cell, two tiles side by side with their color layers,
    which graphics.c cuts along the slope (slope_tile_cut)"""
    t, c = _frame_index(frame), _frame_index(color)
    name = f"children_v21_{oid}"
    CHILDREN[name] = [
        f"{{ V21_TEXTURE_START + {c}, -15.00, 0.00, 1.00, 1.00, 0, 0, 1, 0, 0.00, COLOR_TYPE_DETAIL, 1.00 }}",
        f"{{ V21_TEXTURE_START + {t}, 15.00, 0.00, 1.00, 1.00, 0, 0, 0, 0, 0.00, COLOR_TYPE_BASE, 1.00 }}",
        f"{{ V21_TEXTURE_START + {c}, 15.00, 0.00, 1.00, 1.00, 0, 0, 1, 0, 0.00, COLOR_TYPE_DETAIL, 1.00 }}",
    ]
    return (f"{{ V21_TEXTURE_START + {t}, -1, -15.00, 0.00, 1, -7, 1004, COLOR_TYPE_BASE, 0, 1.00, 3, "
            f"{name}, NULL, 0 }}", f"{frame[:-8]} over a 2:1 slope (cut)")


def gradient_slope(oid, scale, rot):
    """GD 2.1's gradient slopes (1758 on a 1:1 slope, 1759 on a 2:1 one; GD's
    table names the slope's line for them): GD's code hides that and adds
    d_gradient_01 (the 1.x sheet's texture 201) scaled to the slope's length
    over its 30 (42.43 / 30, 67.08 / 30) and turned along it (-45, -26.57)"""
    name = f"children_v21_{oid}"
    CHILDREN[name] = [f"{{ 201, 0.00, 0.00, {scale:.4f}, {scale:.4f}, 0, 0, 0, 0, {rot:.3f}, COLOR_TYPE_BASE, 1.00 }}"]
    # (its own sprite a blank 1x1: graphics.c builds no children for an
    # object without one)
    blank = _frame_index("portal_17_extra_001.png")
    return (f"{{ V21_TEXTURE_START + {blank}, -1, 0.00, 0.00, 1, 9, 1004, COLOR_TYPE_BASE, 0, 1.00, 1, {name}, NULL, 0 }}",
            "gradient slope (d_gradient_01 along it)")


# GD 2.1's 3D lines with their face: GD's code (GameObject's custom
# sprites) adds the block's persp_block pieces to the line, two 15-wide
# halves at -7.5 / +7.5 or one in the middle, each with its _color layer in
# the detail color where the block has one; behind the line
PERSP = {
    1539: ("persp_outline_02", [(-7.5, "persp_block013_06"), (7.5, "persp_block013_06")], False),
    1540: ("persp_outline_06", [(0.0, "persp_block013_08")], False),
    1552: ("persp_outline_01", [(-7.5, "persp_block011_02"), (7.5, "persp_block011_01")], True),
    1553: ("persp_outline_02", [(-7.5, "persp_block011_01b"), (7.5, "persp_block011_01")], True),
    1557: ("persp_outline_06", [(0.0, "persp_block011_03")], True),
}


def persp_row(oid, line, pieces, colored):
    name = f"children_v21_{oid}"
    kids = []
    for x, piece in pieces:
        kids.append(f"{{ V21_TEXTURE_START + {_frame_index(piece + '_001.png')}, {x:.2f}, 0.00, 1.00, 1.00, 0, 0, -2, 0, 0.00, COLOR_TYPE_BASE, 1.00 }}")
        if colored:
            kids.append(f"{{ V21_TEXTURE_START + {_frame_index(piece + '_color_001.png')}, {x:.2f}, 0.00, 1.00, 1.00, 0, 0, -1, 0, 0.00, COLOR_TYPE_DETAIL, 1.00 }}")
    CHILDREN[name] = kids
    return (f"{{ V21_TEXTURE_START + {_frame_index(line + '_001.png')}, -1, 0.00, 0.00, 5, 2, 1004, COLOR_TYPE_BASE, 0, 1.00, "
            f"{len(kids)}, {name}, NULL, 1 }}", f"{line} with its face ({', '.join(p for _, p in pieces)})")


for _oid, (_line, _pieces, _colored) in PERSP.items():
    ROWS[_oid] = persp_row(_oid, _line, _pieces, _colored)
ROWS[1758] = gradient_slope(1758, 42.4264 / 30, -45.0)
ROWS[1759] = gradient_slope(1759, 67.0820 / 30, -26.565)
ROWS[1796] = slope21_tile(1796, "block012_12_001.png", "block012_12_color_001.png")
ROWS[1802] = slope21_tile(1802, "block012b_12_001.png", "block012b_12_color_001.png")
EMPTY = "{ -1, -1, 0.00, 0.00, 0, 0, 0, COLOR_TYPE_WHITE, 0, 1.00, 0, NULL, NULL, 0 }"
HAND_MADE = set(ROWS)  # the rest come from tools/v21_auto.json


def add_planned():
    """the objects tools/plan_level_objects.py planned: their sprite (and
    its _color layer as a child in the detail color), and a hitbox for the
    solid ones and the slopes (2.0's slopes' own); the rest decoration"""
    import json
    import sys
    sys.path.insert(0, str(ROOT / "tools"))
    from export_v21_frames import all_frames
    auto = ROOT / "tools" / "v21_auto.json"
    if not auto.exists():
        return
    index = {name: i for i, name in enumerate(all_frames())}
    DEFS["hitbox_v21_solid"] = "{ HITBOX_SOLID, 0.00, 0.00, 30.00, 30.00, COLLISION_BOX }"
    hitboxes = {"solid": "hitbox_v21_solid", "slope45": "hitbox_v2_886", "slope21": "hitbox_v2_887", "deco": None}
    # GD 2.1's pickups (collision.c counts them): a small circle to touch
    DEFS["hitbox_v21_pickup"] = "{ HITBOX_SPECIAL, 0.00, 0.00, 10.00, 10.00, COLLISION_CIRCLE }"
    PICKUPS = {1614, 1587, 1589, 1598}
    # GD 2.1's saws (sawblade_01..03): hazards, their sprites the size of
    # 2.0's blade_01..03 (88, 89, 98), so their hitboxes (graphics.c spins them)
    SAWS = {1705: 32.30, 1706: 21.60, 1707: 12.00}
    QUARTER_RINGS = {1839, 1840, 1841, 1842}
    for i, r in SAWS.items():
        DEFS[f"hitbox_v21_{i}"] = f"{{ HITBOX_HAZARD, 0.00, 0.00, {r:.2f}, 0.00, COLLISION_CIRCLE }}"
    for o in json.loads(auto.read_text()):
        i, frame = o["id"], o["frame"]
        if i in HAND_MADE:
            continue
        children = None
        if o["color"]:
            children = f"children_v21_{i}"
            CHILDREN[children] = [f"{{ V21_TEXTURE_START + {index[o['color']]}, 0.00, 0.00, 1.00, 1.00, 0, 0, 1, 0, "
                                  f"0.00, COLOR_TYPE_DETAIL, 1.00 }}"]
        # blocks and their art with the blocks, the small decorations in front
        z = (1, -7) if frame.startswith(("block", "gridLine", "lava", "waterfall")) else (3, 9)
        # outlines (the slopes' lines) and 3D lines in front of the tiles, as
        # GD's own slopes (behind them, the lava tiles hid them)
        if frame.startswith(("blockOutline", "persp_outline")):
            z = (5, 2)
        # the signs: the pole behind the board, its picture/paint on it (the
        # z orders Fingerdash gives the ones it sets; with one default for
        # all three the picture could end up under the board)
        if frame.startswith("d_sign_pole"):
            z = (3, -10)
        elif frame.startswith(("d_sign_01", "d_sign_tile")):
            z = (3, -8)
        elif frame.startswith(("d_sign_img", "d_sign_paint")):
            z = (3, -6)
        if i in SAWS:
            z = (3, 2)
        if i in QUARTER_RINGS:
            # GD builds these from four copies of the frame (a quarter of the
            # ring), mirrored around the middle: GameObject's setup for
            # 1839..1842 in GeometryDash.exe (anchors (1,0), (0,0)+flipX,
            # (0,1)+flipX+flipY, (1,1)+flipY). Child offsets are y up
            from PIL import Image
            h = Image.open(ROOT / "assets" / "gfx" / "v21" / frame).size[0] / 2
            t = f"V21_TEXTURE_START + {index[frame]}"
            name = f"children_v21_{i}"
            CHILDREN[name] = [f"{{ {t}, {x * h:.2f}, {y * h:.2f}, 1.00, 1.00, {fx}, {fy}, 0, 0, 0.00, COLOR_TYPE_BASE, 1.00 }}"
                              for x, y, fx, fy in ((-1, 1, 0, 0), (1, 1, 1, 0), (1, -1, 1, 1), (-1, -1, 0, 1))]
            ROWS[i] = (row(-1, *z, 1004, "COLOR_TYPE_BASE", name),
                       f"{frame[:-8]} x4, a whole ring ({o['kind']}, planned)")
            continue
        hb = ("hitbox_v21_pickup" if i in PICKUPS else f"hitbox_v21_{i}" if i in SAWS
              else hitboxes[o["kind"]])
        ROWS[i] = (row(V21 + str(index[frame]), *z, 1004, "COLOR_TYPE_BASE", children, hb),
                   f"{frame[:-8]} ({o['kind']}, planned)")


def main():
    add_planned()
    defs = ["/* generated by tools/mkobjects_v21.py: GD 2.1's objects' hitboxes and children */"]
    for name, hb in DEFS.items():
        defs.append(f"const ObjectHitbox {name}[] = {{ {hb} }};")
    for name, kids in CHILDREN.items():
        defs.append(f"const ChildSprite {name}[] = {{")
        defs += [f"    {k}," for k in kids]
        defs.append("};")
    (ROOT / "source" / "objects_v21_defs.inc").write_text("\n".join(defs) + "\n", encoding="utf-8")

    rows = ["    /* generated by tools/mkobjects_v21.py: GD 2.1 (objects_v21.h), 1330 on */"]
    for i in range(1330, COUNT):
        text, note = ROWS.get(i, (EMPTY, "-"))
        rows.append(f"    {text}, /* {i} {note} */")
    (ROOT / "source" / "objects_v21_rows.inc").write_text("\n".join(rows) + "\n", encoding="utf-8")
    print(len(ROWS), "objects, up to", COUNT - 1)


if __name__ == "__main__":
    main()
