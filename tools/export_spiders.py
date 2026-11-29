"""Export GD 2.1's spiders (from the player's own copy of GD) as
assets/gfx/spiders: 16 sprites a spider, spiders 1 to SPIDER_COUNT, each
part 1-4 as main, second color, extra, glow (a 1x1 blank where GD has no
such layer). SD and untrimmed, like the robots' sheet; graphics.c
spawn_spider_id_at numbers them the same way.

    python3 tools/export_spiders.py "/path/to/Geometry Dash/Resources"
"""
import sys
from pathlib import Path

from PIL import Image

import gdsheet

ROOT = Path(__file__).resolve().parents[1]
SPIDER_COUNT = 17  # source/icons.h
LAYERS = ("", "_2", "_extra", "_glow")


def main(resources):
    frames = gdsheet.load_sheet(Path(resources) / "GJ_GameSheet02.plist")
    out = ROOT / "assets" / "gfx" / "spiders"
    out.mkdir(parents=True, exist_ok=True)
    Image.new("RGBA", (1, 1)).save(out / "blank.png")
    names = []
    for spider in range(1, SPIDER_COUNT + 1):
        for part in range(1, 5):
            for layer in LAYERS:
                name = f"spider_{spider:02d}_{part:02d}{layer}_001.png"
                if name in frames:
                    gdsheet.frame_image(frames[name]).save(out / name)
                    names.append(name)
                else:
                    names.append("blank.png")
    (out / "spiders.t3s").write_text("--atlas --border edge -f rgba8888 -z auto\n" + "\n".join(names) + "\n")
    print(len(names), "sprites ->", out)


if __name__ == "__main__":
    main(sys.argv[1])
