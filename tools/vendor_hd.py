"""Copy the HD art the build uses out of a Geometry Dash 2.2 install into
assets/hd/, so tools/build_assets.py needs no GD install afterwards.

    python3 tools/vendor_hd.py "/path/to/Geometry Dash/Resources"

Only needed again if the list of upgraded frames changes (new UI art, more
2.1 objects). What it writes:

- assets/hd/<sheet>/<frame>.png: each HD frame the build swaps into that sheet,
  trimmed as GD's sheet stores it, and assets/hd/<sheet>/frames.json with each
  one's offset and untrimmed size (what gdsheet.frame_image needs to put it
  back together)
- assets/hd/fonts/<font>-hd.png and .fnt: the HD bitmap fonts
- the port's own HD table frame (GJ_compiledtable, built from GD's table
  pieces) is saved in ui_2 like any other frame
"""
import json
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_assets  # noqa: E402
import gdsheet  # noqa: E402
import mkatlas  # noqa: E402

ROOT = build_assets.ROOT
OUT = ROOT / "assets" / "hd"


def used_names(stem, frames):
    """the frames of a whole-sheet dict that the build actually swaps in"""
    if stem == "robots":
        return set(build_assets.robot_frame_names().values())
    if stem == "sprites_v2":
        return set(build_assets.v2_gradient_names().values())
    if stem == "sprites_v21":
        _, _, files = mkatlas.parse_t3s(str(ROOT / "assets" / "gfx" / "v21" / "sprites_v21.t3s"))
        return {Path(f).name for f in files}
    return set(frames)


def main(resources):
    resources = Path(resources)
    manifests = sorted((ROOT / "assets" / "gfx").rglob("*.t3s"))
    replacements = build_assets.load_replacement_frames(resources, manifests)
    if OUT.exists():
        shutil.rmtree(OUT)
    total = 0
    for stem, frames in sorted(replacements.items()):
        names = used_names(stem, frames) & set(frames)
        if not names:
            continue
        folder = OUT / stem
        folder.mkdir(parents=True)
        meta = {}
        for name in sorted(names):
            frame = frames[name]
            gdsheet.frame_image(frame, trimmed=True).save(folder / name, optimize=True)
            meta[name] = {"offset": list(frame.offset), "source": list(frame.source)}
        (folder / "frames.json").write_text(json.dumps(meta, indent=1, sort_keys=True) + "\n")
        total += len(names)
        print(f"{stem}: {len(names)} frames")
    fonts = OUT / "fonts"
    fonts.mkdir(parents=True)
    for font in build_assets.FONTS:
        for ext in (".png", ".fnt"):
            shutil.copy2(resources / f"{font}-hd{ext}", fonts / f"{font}-hd{ext}")
    size = sum(f.stat().st_size for f in OUT.rglob("*") if f.is_file())
    print(f"{total} frames, {len(build_assets.FONTS)} fonts: {size / 1048576:.1f} MB in {OUT}")


if __name__ == "__main__":
    main(sys.argv[1])
