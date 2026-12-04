"""Read frames out of a Geometry Dash (cocos2d) sprite sheet: the .plist that
lists each frame's place in the .png, possibly rotated and trimmed.

    frames = load_sheet(Path("GJ_GameSheet02.plist"))   # name -> Frame
    image = frame_image(frames["spider_01_01_001.png"]) # untrimmed RGBA

Used by build_assets.py for the GD 2.1 sprites (the spider, its portal, the
black orb), taken from the player's own copy of GD.
"""
import plistlib
import re
from dataclasses import dataclass
from pathlib import Path

from PIL import Image


def _nums(text):
    return [float(v) for v in re.findall(r"-?\d+(?:\.\d+)?", text)]


@dataclass
class Frame:
    sheet: Image.Image
    rect: tuple       # x, y, w, h in the sheet (w, h before rotation)
    rotated: bool
    offset: tuple     # the trimmed image's centre from the source's, y up
    source: tuple     # the untrimmed size


def load_sheet(plist_path):
    data = plistlib.load(open(plist_path, "rb"))
    meta = data.get("metadata", {})
    # (GD 2.2's icon plists name theirs with the folder: "icons/player_143-hd.png")
    png = Path(plist_path).with_name(Path(meta.get("textureFileName") or Path(plist_path).with_suffix(".png").name).name)
    sheet = Image.open(png).convert("RGBA")
    fmt = int(meta.get("format", 2))
    frames = {}
    for name, f in data["frames"].items():
        if fmt == 3:
            rect = _nums(f["textureRect"])
            rotated = bool(f.get("textureRotated", False))
            offset = _nums(f["spriteOffset"])
            source = _nums(f["spriteSourceSize"])
        else:
            rect = _nums(f["frame"])
            rotated = bool(f.get("rotated", False))
            offset = _nums(f["offset"])
            source = _nums(f["sourceSize"])
        frames[name] = Frame(sheet, tuple(int(v) for v in rect), rotated, tuple(offset), tuple(int(v) for v in source))
    return frames


def frame_image(frame, trimmed=False):
    """the frame as an RGBA image: its full source size with the trimmed
    pixels placed where they belong (or just the trimmed pixels)"""
    x, y, w, h = frame.rect
    if frame.rotated:
        crop = frame.sheet.crop((x, y, x + h, y + w)).transpose(Image.Transpose.ROTATE_90)
    else:
        crop = frame.sheet.crop((x, y, x + w, y + h))
    if trimmed:
        return crop
    sw, sh = frame.source
    out = Image.new("RGBA", (max(sw, w), max(sh, h)))
    ox, oy = frame.offset
    left = int(round((out.width - w) / 2 + ox))
    top = int(round((out.height - h) / 2 - oy))
    out.paste(crop, (left, top))
    return out
