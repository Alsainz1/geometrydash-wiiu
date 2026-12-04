"""Plan the GD 2.1 objects a level uses that the port doesn't have yet, and
write them to tools/v21_auto.json for export_v21_frames.py (their sprites)
and mkobjects_v21.py (their rows).

    python3 tools/plan_level_objects.py assets/romfs/main_levels/Fingerdash.gmd "/path/to/Geometry Dash/Resources"

Each object's sprite comes from GD's own id -> frame table
(tools/gd_object_frames.json, read out of GeometryDash.exe by
gd_exe_frames.py), with its "_color" layer when GD's sheets have one. The
editor's trigger buttons (edit_e*) are triggers: no sprite.

What collides is decided from the level itself: Fingerdash's gameplay-only
layout (28811307, built from 2.0 blocks the port knows) has a solid block or
slope exactly where these sit, and nothing at the others' spots (the lights,
details, edges, the block012 tiles...). The full level also keeps GD's plain
solid block (467) under most of its art.
"""
import base64
import json
import re
import sys
import zlib
from pathlib import Path

import gdsheet

ROOT = Path(__file__).resolve().parents[1]

# None collide. The full level gets all its collision from GD's plain solid
# block (467, 720 of them) and slopes (1338/1339): the 2.1 blocks are art over
# them. Every 2.1 slope here sits exactly on one of its slopes, while the
# block art also stands alone by the hundred (168 of block011_01's 191): with
# hitboxes those were invisible walls. Kept as sets for a level that needs one
SOLID = set()
SLOPE_45 = set()
SLOPE_21 = set()


def level_ids(gmd):
    g = Path(gmd).read_text(encoding="utf-8")
    k4 = re.search(r"<k>k4</k>\s*<s>([^<]+)</s>", g).group(1)
    data = zlib.decompress(base64.urlsafe_b64decode(k4 + "=" * (-len(k4) % 4)), 47).decode()
    return {int(o.split(",")[1]) for o in data.split(";")[1:] if o.startswith("1,")}


def main(gmd, resources):
    sys.path.insert(0, str(ROOT / "tools"))
    import mkobjects_v21 as mk
    frames = json.loads((ROOT / "tools" / "gd_object_frames.json").read_text())
    names = set()
    for p in Path(resources).glob("*.plist"):
        if "-hd" in p.name or "-uhd" in p.name or "AnimDesc" in p.name:
            continue
        try:
            names |= set(gdsheet.load_sheet(p))
        except Exception:
            pass
    # added to what earlier levels planned (kept first, in their order: the
    # 2.1 sheet's frames are numbered in it)
    out = ROOT / "tools" / "v21_auto.json"
    plan = json.loads(out.read_text()) if out.exists() else []
    planned = {p["id"] for p in plan}
    for i in sorted(level_ids(gmd)):
        if i < 1330 or i in mk.HAND_MADE or i in planned:
            continue
        frame = frames.get(str(i))
        if not frame or frame.startswith("edit_e") or frame not in names:
            continue  # a trigger, or nothing to draw
        color = frame.replace("_001.png", "_color_001.png")
        kind = ("solid" if i in SOLID else "slope45" if i in SLOPE_45
                else "slope21" if i in SLOPE_21 else "deco")
        plan.append({"id": i, "frame": frame, "color": color if color in names else None, "kind": kind})
    out.write_text(json.dumps(plan, indent=1), encoding="utf-8")
    kinds = {}
    for p in plan:
        kinds[p["kind"]] = kinds.get(p["kind"], 0) + 1
    print(len(plan), "objects planned:", kinds, "->", out)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
