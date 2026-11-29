"""Export the robots' glow (GD's robot_XX_YY_glow_001.png, from the player's
own copy of GD) as assets/gfx/robots_glow: 4 sprites a robot (its parts 1-4,
the same order as robots.psheet's parts), robots 1 to ROBOT_COUNT. The
frames are SD, untrimmed, like the robots' sheet; build_assets.py makes
robots_glow.psheet from the .t3s.

    python3 tools/export_robot_glow.py "/path/to/Geometry Dash/Resources"
"""
import sys
from pathlib import Path

import gdsheet

ROOT = Path(__file__).resolve().parents[1]
ROBOT_COUNT = 25  # source/icons.h


def main(resources):
    frames = gdsheet.load_sheet(Path(resources) / "GJ_GameSheet02.plist")
    out = ROOT / "assets" / "gfx" / "robots_glow"
    out.mkdir(parents=True, exist_ok=True)
    names = []
    for robot in range(1, ROBOT_COUNT + 1):
        for part in range(1, 5):
            name = f"robot_{robot:02d}_{part:02d}_glow_001.png"
            gdsheet.frame_image(frames[name]).save(out / name)
            names.append(name)
    (out / "robots_glow.t3s").write_text("--atlas --border edge -f rgba8888 -z auto\n" + "\n".join(names) + "\n")
    print(len(names), "glow frames ->", out)


if __name__ == "__main__":
    main(sys.argv[1])
