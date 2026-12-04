"""Build the Wii U content folder from the original game data in assets/.

    python3 tools/build_assets.py out/content

- sprite sheets from the art's .t3s lists, as big-endian sheets with RGBA8
  pages (WSH2 also stores original layout sizes for higher-resolution art)
- the 2.0 sheets (sprites_v2, robots) converted from the GameCube port's
  built sheets in assets/gfx/v2/
- the title logo replaced by assets/gfx/wiiu_logo.png
- levels, menus, sound effects
  and songs copied
- the two Wii U menu themes are in assets/romfs/songs already converted
  (wiiu_tv.pcm, wiiu_gamepad.pcm: 48 kHz stereo big-endian PCM, which the
  game keeps in RAM)
"""
import argparse
import os
import re
import shutil
import struct
import sys
from pathlib import Path

from PIL import Image

import gdsheet

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import mkatlas  # noqa: E402

mkatlas.PAGE_MAX = 1024  # fewer, larger pages: fewer texture switches
ASSETS = ROOT / "assets"
UI_ALIASES = {
    "GJ_createbtn.png": "GJ_createBtn_001.png",
    "GJ_savedbtn.png": "GJ_savedBtn_001.png",
    "GJ_searchbtn.png": "GJ_searchBtn_001.png",
    "settingsbtn.png": "GJ_optionsBtn_001.png",
    "statisticsbtn.png": "GJ_statsBtn_001.png",
}
FONTS = ("bigFont", "goldFont", "chatFont")
GAME_SHEETS = ("GJ_GameSheet", "GJ_GameSheet02", "GJ_GameSheet03", "GJ_GameSheet04",
               "GJ_GameSheetIcons", "GJ_LaunchSheet")


def frame_source(name):
    if name == "bg.png":
        return "game_bg_01_001.png"
    if match := re.fullmatch(r"bg_(\d+)\.png", name):
        return f"game_bg_{match[1]}_001.png"
    return UI_ALIASES.get(name, name)


def load_replacement_frames(resources, manifests):
    game = {}
    for sheet in GAME_SHEETS:
        game.update(gdsheet.load_sheet(resources / f"{sheet}-hd.plist"))
    # the robots, and the gradients (their converted art had 8-20 shades:
    # the steps showed): GD's own HD frames
    replacements = {"robots": game, "sprites_v2": game}
    # the GD 2.1 objects: the same frames at HD (the glow sheet first: where a
    # name is in both, the main sheets win, as tools/export_v21_frames.py)
    v21 = gdsheet.load_sheet(resources / "GJ_GameSheetGlow-hd.plist")
    v21.update(gdsheet.load_sheet(resources / "FireSheet_01-hd.plist"))
    v21.update(game)
    replacements["sprites_v21"] = v21
    standalone = {}
    for manifest in manifests:
        if manifest.stem == "sprites":
            _, _, files = mkatlas.parse_t3s(str(manifest))
            replacements["sprites"] = {Path(f).name: game[Path(f).name] for f in files
                                       if "gradient" in Path(f).name and Path(f).name in game}
            continue
        if not (manifest.is_relative_to(ASSETS / "gfx" / "ui")
                or manifest.stem in ("bars", "icons", "robots_glow", "spiders")
                or manifest.stem.startswith(("bg_one_", "bg_sheet_"))):
            continue
        _, _, files = mkatlas.parse_t3s(str(manifest))
        frames = {}
        for file in files:
            name = Path(file).name
            if manifest.stem == "bars" and name == "sliderBar.png":
                # The shared GameCube fill is already full-width and neutral for tinting.
                continue
            source = name.removesuffix("_atlas.png") + ".png" if manifest.stem == "windows" else frame_source(name)
            frame = game.get(source)
            if frame is None:
                if source not in standalone:
                    standalone[source] = load_standalone_frame(resources / f"{Path(source).stem}-hd.png")
                frame = standalone[source]
            if frame is not None:
                frames[name] = frame
        replacements[manifest.stem] = frames
    # the port's own table frame (Saved Levels, Options, Level Complete, the
    # soundtrack page): built at HD from GD's table pieces
    if "ui_2" in replacements and "GJ_table_top_001.png" in game:
        table = compose_table(game)
        replacements["ui_2"]["GJ_compiledtable.png"] = gdsheet.Frame(table, (0, 0, *table.size), False, (0, 0), table.size)
    return replacements


def compose_table(frames):
    """GJ_compiledtable at 2x (800x480) from GD's HD table pieces, laid out as
    the port's 400x240 one: top bar, two sides, bottom bar; inside clear"""
    top = gdsheet.frame_image(frames["GJ_table_top_001.png"])
    bottom = gdsheet.frame_image(frames["GJ_table_bottom_001.png"])
    side = gdsheet.frame_image(frames["GJ_table_side_001.png"])
    s = 608 / top.width
    def sc(im):
        return im.resize((round(im.width * s), round(im.height * s)), Image.Resampling.LANCZOS)
    top, bottom, side = sc(top), sc(bottom), sc(side)
    out = Image.new("RGBA", (800, 480))
    y0, y1 = 60, 416
    sb = side.getbbox()
    # (a plain vertical strip: stretched, tiles showed their joins)
    piece = side.crop((0, 4, side.width, side.height - 4)).resize((side.width, y1 - y0), Image.Resampling.BICUBIC)
    out.alpha_composite(piece, (104 - sb[0], y0))
    out.alpha_composite(piece.transpose(Image.Transpose.FLIP_LEFT_RIGHT), (696 - (side.width - sb[0]), y0))
    tb = top.getbbox()
    out.alpha_composite(top, (96 - tb[0], 16 - tb[1]))
    bb = bottom.getbbox()
    out.alpha_composite(bottom, ((800 - bottom.width) // 2, 462 - bb[3]))
    return out


def load_standalone_frame(path):
    if not path.is_file():
        return None
    sheet = Image.open(path).convert("RGBA")
    return gdsheet.Frame(sheet, (0, 0, *sheet.size), False, (0, 0), sheet.size)


def window_tiles(image, original_size):
    """Sample corners, edges and center into the port's existing 3×3 layout."""
    tile = original_size[0] // 3 * 2
    if image.width < 3 * tile or image.height < 3 * tile:
        return None
    output = Image.new("RGBA", (3 * tile, 3 * tile))
    xs = (0, (image.width - tile) // 2, image.width - tile)
    ys = (0, (image.height - tile) // 2, image.height - tile)
    for row, y in enumerate(ys):
        for col, x in enumerate(xs):
            output.paste(image.crop((x, y, x + tile, y + tile)), (col * tile, row * tile))
    return output


def convert_font(resources, manifest, output):
    name = manifest.stem
    sheet = Image.open(resources / f"{name}-hd.png").convert("RGBA")
    glyphs = {}
    for line in (resources / f"{name}-hd.fnt").read_text(encoding="utf-8-sig").splitlines():
        if not line.startswith("char "):
            continue
        fields = {key: int(value) for key, value in re.findall(r"(\w+)=(-?\d+)", line)}
        glyphs[fields["id"]] = fields

    _, border, files = mkatlas.parse_t3s(str(manifest))
    images = []
    for file in files:
        glyph = glyphs[int(Path(file).stem.rsplit("_", 1)[1])]
        x, y, w, h = (glyph[key] for key in ("x", "y", "width", "height"))
        if not w or not h or x + w > sheet.width or y + h > sheet.height:
            raise ValueError(f"{name}: invalid glyph rectangle in {file}")
        images.append(sheet.crop((x, y, x + w, y + h)))
    logical_sizes = [((image.width + 1) // 2, (image.height + 1) // 2) for image in images]
    write_sheet(output, images, logical_sizes, border, len(images))

    # Match the game's glyph IDs and order while retaining its sprite indices.
    original = (ROOT / "source" / "fonts" / f"{name}.c").read_text(encoding="utf-8")
    ids = [int(value) for value in re.findall(r"^\s*\{(\d+),", original, re.MULTILINE)]
    fields = ("width", "height", "xoffset", "yoffset", "xadvance")
    rows = [" ".join(str(value) for value in (id_, *(glyphs[id_][key] for key in fields)))
            for id_ in ids]
    output.with_suffix(".metrics").write_text("\n".join(rows) + "\n", encoding="ascii")
    print(f"{name}: {len(images)} HD glyphs with native metrics")


def fit_to_original_art(image, original):
    """Preserve ink bounds where the port positions each layer separately."""
    source = image.getbbox()
    bounds = original.getbbox()
    if source is None or bounds is None:
        return original
    left, top, right, bottom = (value * 2 for value in bounds)
    fitted = image.crop(source).resize((right - left, bottom - top), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (original.width * 2, original.height * 2))
    canvas.paste(fitted, (left, top))
    return canvas


def fit_logo(logo, size):
    """Fit the title art to its existing on-screen box."""
    logo = logo.crop(logo.getbbox())
    scale = min(size[0] / logo.width, size[1] / logo.height)
    fitted = logo.resize((max(1, round(logo.width * scale)), max(1, round(logo.height * scale))),
                         Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", size)
    canvas.paste(fitted, ((size[0] - fitted.width) // 2, (size[1] - fitted.height) // 2))
    return canvas


def load(path):
    return Image.open(path).convert("RGBA")


def convert_sheet(manifest, output, replacement_frames=None):
    _, border, files = mkatlas.parse_t3s(str(manifest))
    images = [load(Path(f)) for f in files]
    logical_sizes = [image.size for image in images]
    upgraded = 0
    for i, file in enumerate(files):
        path = Path(file)
        if manifest.stem == "ui_2" and path.name == "title.png":
            images[i] = fit_logo(load(ASSETS / "gfx" / "wiiu_logo.png"),
                                 tuple(size * 2 for size in logical_sizes[i]))
            upgraded += 1
        if manifest.stem == "ui_2" and path.name in ("GJ_extrasbtn_wiiu.png", "GJ_importbtn.png"):
            logical_sizes[i] = (105, 105)
            upgraded += 1
        if manifest.stem == "extras" and path.name == "menu_cursor.png":
            logical_sizes[i] = (16, 20)
            images[i] = fit_logo(images[i], (32, 40))
        if manifest.stem == "extras" and path.name == "menu_prank_button.png":
            logical_sizes[i] = (48, 48)
            images[i] = fit_logo(images[i], (96, 96))
        if manifest.stem == "extras" and path.name == "alsainz_logo.png":
            logical_sizes[i] = (88, 23)
            images[i] = fit_logo(images[i], (176, 46))
        if manifest.stem == "extras" and path.name == "wiiu_gamepad.png":
            logical_sizes[i] = (180, 95)
            images[i] = fit_logo(images[i], (360, 190))
        if manifest.stem == "extras" and path.name == "extras_logo.png":
            logical_sizes[i] = (500, 80)
            upgraded += 1
        if manifest.stem == "ui_2" and path.name in ("soggy_button.png", "creatormenu.png"):
            # This port-specific art has no matching stock HD frame.
            images[i] = images[i].resize(tuple(size * 2 for size in logical_sizes[i]),
                                         Image.Resampling.LANCZOS)
            upgraded += 1
    if replacement_frames:
        for i, file in enumerate(files):
            name = Path(file).name
            frame = replacement_frames.get(name)
            if frame is not None:
                preserve_ink = manifest.stem in ("icons", "robots_glow", "spiders", "sprites")
                image = gdsheet.frame_image(frame, trimmed=preserve_ink)
                if manifest.stem == "sprites_v21":
                    # only where GD 2.2's HD frame is this art at twice the
                    # size (not the 1x1 blanks of the removed badges, nor art
                    # 2.2 redrew)
                    w, h = logical_sizes[i]
                    if w <= 1 or abs(image.width - 2 * w) > 2 or abs(image.height - 2 * h) > 2:
                        continue
                if preserve_ink:
                    image = fit_to_original_art(image, images[i])
                if manifest.stem == "windows":
                    image = window_tiles(image, logical_sizes[i])
                if image is None or max(image.size) > mkatlas.PAGE_MAX:
                    continue
                images[i] = image
                upgraded += 1
    write_sheet(output, images, logical_sizes, border, upgraded)
    if replacement_frames:
        print(f"{manifest.stem}: {upgraded} upgraded frames")


def write_sheet(output, images, logical_sizes, border, upgraded):
    placements, sizes = mkatlas.pack(images, border)
    pages = [Image.new("RGBA", (max(w, 8), max(h, 8))) for w, h in sizes]
    for image, (page, x, y, padding) in zip(images, placements):
        mkatlas.blit(pages[page], image, x, y, padding, border)
    with output.open("wb") as out:
        out.write(struct.pack(">4sII", b"WSH2" if upgraded else b"WSH1", len(images), len(pages)))
        for page in pages:
            out.write(struct.pack(">HHB3x", *page.size, 0))  # psm 0: RGBA8, not swizzled
            out.write(page.tobytes())                          # R, G, B, A bytes
        for image, (page, x, y, _), logical_size in zip(images, placements, logical_sizes):
            out.write(struct.pack(">6H", page, x, y, *image.size, 0))
            if upgraded:
                out.write(struct.pack(">2H", *logical_size))


def rgb5a3(value):
    """a GameCube RGB5A3 pixel as R, G, B, A bytes"""
    if value & 0x8000:
        r, g, b = (value >> 10) & 31, (value >> 5) & 31, value & 31
        return (r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2, 255)
    a, r, g, b = (value >> 12) & 7, (value >> 8) & 15, (value >> 4) & 15, value & 15
    return (r * 17, g * 17, b * 17, a << 5 | a << 2 | a >> 1)


def convert_gamecube_sheet(source, output, replacement_frames=None):
    """a GameCube "GSH1" sheet (the 2.0 objects and the robots, from the
    GameCube port's build) as a Wii U "WSH1" sheet with RGBA8 pages"""
    data = source.read_bytes()
    magic, images, pages = struct.unpack_from(">4sII", data)
    if magic != b"GSH1":
        raise ValueError(f"{source.name}: not a GameCube sheet")
    offset = 12
    decoded_pages = []
    with output.open("wb") as out:
        out.write(struct.pack(">4sII", b"WSH1", images, pages))
        for _ in range(pages):
            width, height, kind = struct.unpack_from(">HHB", data, offset)
            offset += 8
            page = Image.new("RGBA", (width, height))
            pixels = page.load()
            if kind == 2:
                # CI8: a 256-colour RGB5A3 palette, then 8x4-texel tiles
                palette = [rgb5a3(v) for v in struct.unpack_from(">256H", data, offset)]
                offset += 512
                for ty in range(0, height, 4):
                    for tx in range(0, width, 8):
                        for y in range(ty, ty + 4):
                            for x in range(tx, tx + 8):
                                pixels[x, y] = palette[data[offset]]
                                offset += 1
            elif kind == 1:
                # RGB5A3: 4x4-texel tiles
                for ty in range(0, height, 4):
                    for tx in range(0, width, 4):
                        for y in range(ty, ty + 4):
                            for x in range(tx, tx + 4):
                                pixels[x, y] = rgb5a3(struct.unpack_from(">H", data, offset)[0])
                                offset += 2
            else:
                raise ValueError(f"{source.name}: page kind {kind}")
            decoded_pages.append(page)
            out.write(struct.pack(">HHB3x", width, height, 0))
            out.write(page.tobytes())
        if offset + images * 12 != len(data):
            raise ValueError(f"{source.name}: bad sprite table")
        out.write(data[offset:])  # page, x, y, w, h, 0: the same in both
    if replacement_frames and source.stem == "robots":
        upgrade_gamecube_frames(output, decoded_pages, data[offset:], replacement_frames, robot_frame_names())
    elif replacement_frames and source.stem == "sprites_v2":
        upgrade_gamecube_frames(output, decoded_pages, data[offset:], replacement_frames, v2_gradient_names())


def v2_gradient_names():
    """the 2.0 sheet's gradients: sprite (texture - 2000) -> GD frame, from
    source/objects_v2_rows.inc's rows (texture first, the frame in the note)"""
    rows = (ROOT / "source" / "objects_v2_rows.inc").read_text(encoding="utf-8")
    names = {}
    for tex, frame in re.findall(r"\{ (2\d{3}), .*/\* \d+ (\S*gradient\S*\.png) \*/", rows):
        names[int(tex) - 2000] = frame
    return names


def robot_frame_names():
    layers = ("", "_2", "_extra")
    return {(robot - 1) * 12 + (part - 1) * 3 + layer:
            f"robot_{robot:02d}_{part:02d}{suffix}_001.png"
            for robot in range(1, 26) for part in range(1, 5) for layer, suffix in enumerate(layers)}


def upgrade_gamecube_frames(output, pages, table, frames, names):
    images = []
    logical_sizes = []
    upgraded = 0
    for index, (page, x, y, w, h, _) in enumerate(struct.iter_unpack(">6H", table)):
        original = pages[page].crop((x, y, x + w, y + h))
        logical_sizes.append(original.size)
        frame = frames.get(names.get(index))
        image = original
        if frame and original.getbbox():
            image = fit_to_original_art(gdsheet.frame_image(frame, trimmed=True), original)
            upgraded += 1
        images.append(image)
    write_sheet(output, images, logical_sizes, "edge", upgraded)
    print(f"{output.stem}: {upgraded} upgraded frames")


HD = ASSETS / "hd"


def load_vendored_hd():
    """the HD frames tools/vendor_hd.py copied into assets/hd/: sheet ->
    {frame: gdsheet.Frame}, the same as load_replacement_frames gives from a
    GD install (each one's trimmed pixels, offset and untrimmed size)"""
    import json
    replacements = {}
    if not HD.is_dir():
        return replacements
    for folder in sorted(HD.iterdir()):
        meta_path = folder / "frames.json"
        if not meta_path.is_file():
            continue
        frames = {}
        for name, meta in json.loads(meta_path.read_text()).items():
            image = Image.open(folder / name).convert("RGBA")
            frames[name] = gdsheet.Frame(image, (0, 0, *image.size), False,
                                         tuple(meta["offset"]), tuple(meta["source"]))
        replacements[folder.name] = frames
    return replacements


def build(output):
    manifests = sorted((ASSETS / "gfx").rglob("*.t3s"))
    # the HD art, from assets/hd/ (tools/vendor_hd.py): no GD install needed
    replacement_frames = load_vendored_hd()
    if not replacement_frames:
        print("warning: assets/hd/ is missing: building with the low-resolution art only")
    hd_fonts = HD / "fonts"
    romfs = output / "romfs"
    for folder in ("main_levels", "extra_levels", "songs", "sfx"):
        shutil.copytree(ASSETS / "romfs" / folder, romfs / folder, dirs_exist_ok=True)
    # every layout, then the one-screen ones tuned for a 16:9 screen (from
    # the GameCube port) over them; the OptiJuegos PS2 ones are not used
    menus = romfs / "menus"
    if menus.exists():
        shutil.rmtree(menus)
    menus.mkdir(parents=True)
    for layout in (ASSETS / "romfs" / "menus").glob("*.txt"):
        if not layout.stem.endswith("_ps2"):
            shutil.copy2(layout, menus / layout.name)

    gfx = romfs / "gfx"
    gfx.mkdir(parents=True, exist_ok=True)
    for manifest in manifests:
        sheet = gfx / manifest.with_suffix(".psheet").name
        if manifest.stem in FONTS:
            if (hd_fonts / f"{manifest.stem}-hd.fnt").is_file():
                convert_font(hd_fonts, manifest, sheet)
                continue
            sheet.with_suffix(".metrics").unlink(missing_ok=True)
        convert_sheet(manifest, sheet, replacement_frames.get(manifest.stem))
    # the 2.0 objects (robot, teleport portals, ...) and the robots have no
    # .t3s art here: they come from the GameCube port's built sheets
    v2 = sorted((ASSETS / "gfx" / "v2").glob("*.gsheet"))
    for sheet in v2:
        convert_gamecube_sheet(sheet, gfx / sheet.with_suffix(".psheet").name,
                               replacement_frames.get(sheet.stem))
    print(f"sheets: {len(manifests) + len(v2)}")

    total = sum(f.stat().st_size for f in romfs.rglob("*") if f.is_file())
    print(f"content: {total / 1048576:.1f} MB")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=Path, help="out/content")
    args = parser.parse_args()
    build(args.output)
