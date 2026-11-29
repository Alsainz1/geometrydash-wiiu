"""Write assets/romfs/main_levels/SpiderTest.gmd: a short level to try GD 2.1's
spider and orbs (the spider portal, the black orb, the red pad and orb), with
Stereo Madness's colors.

    python3 tools/make_test_level.py

GD's units: a block is 30, the first row on the ground is at y 15.
"""
import base64
import gzip
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVELS = ROOT / "assets" / "romfs" / "main_levels"

BLOCK, SPIKE, YELLOW_PAD, YELLOW_ORB, CUBE_PORTAL = 1, 8, 35, 36, 12
GREEN_ORB, BLACK_ORB, SPIDER_PORTAL, RED_PAD, RED_ORB = 1022, 1330, 1331, 1332, 1333
DASH_ORB, PINK_DASH_ORB, BLUE_GRAVITY_PORTAL = 1704, 1751, 10


def col(n):   # the x of the n-th column's middle
    return 15 + 30 * n


def row(n):   # the y of the n-th row's middle (0: on the ground)
    return 15 + 30 * n


def main():
    objs = []

    def put(oid, x, y, rot=0):
        o = f"1,{oid},2,{x},3,{y}"
        if rot:
            o += f",6,{rot}"
        objs.append(o)

    # --- the spider: a corridor four blocks high, spikes on either side
    put(SPIDER_PORTAL, col(20), row(1) + 15)
    for c in range(24, 110):
        put(BLOCK, col(c), row(4))                 # the ceiling
    for c in (34, 35, 56, 57, 78, 79, 100):        # on the floor: be on the ceiling
        put(SPIKE, col(c), row(0))
    for c in (45, 46, 67, 68, 89, 90):             # under the ceiling: be on the floor
        put(SPIKE, col(c), row(3), 180)

    # --- back to the cube: the orbs and pads
    put(CUBE_PORTAL, col(114), row(1) + 15)
    # the red orb, over three spikes: a plain jump clears them too, so a red
    # orb that's off doesn't stop the test
    for c in range(130, 133):
        put(SPIKE, col(c), row(0))
    put(RED_ORB, col(129), row(2))
    # a yellow pad up, then the black orb down under a row of spikes
    put(YELLOW_PAD, col(146), 3)
    for c in range(148, 156):
        put(SPIKE, col(c), row(6), 180)
        put(BLOCK, col(c), row(7))
    put(BLACK_ORB, col(149), row(4))
    # the red pad: up onto a high platform
    put(RED_PAD, col(166), 3)
    for c in range(170, 180):
        put(BLOCK, col(c), row(5))
    # the green orb: flips gravity onto a ceiling, then back with a yellow orb
    put(GREEN_ORB, col(186), row(2))
    for c in range(186, 200):
        put(BLOCK, col(c), row(6))
    put(YELLOW_ORB, col(199), row(4))      # (upside down, it pushes back down)
    put(SPIKE, col(205), row(0))           # one last jump

    # the dash orbs: hold through them. The green one dashes straight ahead
    # over three spikes (a plain jump clears them too)
    put(DASH_ORB, col(214), row(2))
    for c in range(217, 220):
        put(SPIKE, col(c), row(0))
    # the pink one, turned 30 degrees up, flips gravity: onto a ceiling, and
    # a blue gravity portal at its end puts it back
    put(PINK_DASH_ORB, col(228), row(2), -30)
    for c in range(232, 250):
        put(BLOCK, col(c), row(8))
    put(BLUE_GRAVITY_PORTAL, col(252), row(6))
    put(SPIKE, col(262), row(0))

    # Stereo Madness's colors and settings, with this level's objects
    sm = (LEVELS / "StereoMadness.gmd").read_text(encoding="utf-8")
    k4 = re.search(r"<k>k4</k><s>([^<]+)</s>", sm).group(1)
    header = gzip.decompress(base64.urlsafe_b64decode(k4 + "=" * (-len(k4) % 4))).decode().split(";")[0]
    level = header + ";" + ";".join(objs) + ";"
    data = base64.urlsafe_b64encode(gzip.compress(level.encode(), mtime=0)).decode()
    gmd = ('<?xml version="1.0"?><plist version="1.0" gjver="2.0"><dict>'
           '<k>kCEK</k><i>4</i><k>k2</k><s>Spider Test</s>'
           f'<k>k4</k><s>{data}</s>'
           '<k>k5</k><s>Wii U port</s><k>k13</k><t /><k>k21</k><i>2</i>'
           '</dict></plist>')
    (LEVELS / "SpiderTest.gmd").write_text(gmd, encoding="utf-8")
    print(len(objs), "objects")


if __name__ == "__main__":
    main()
