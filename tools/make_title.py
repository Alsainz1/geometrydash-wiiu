"""Build the installable title's unpacked folders, out/title/{code,content,meta},
for NUSPacker to pack into a WUP.

    python3 tools/make_title.py [--reference DIR]

DIR holds a title's code/app.xml, code/cos.xml and meta/meta.xml as templates
(assets/wiiu/reference_hbl has the Homebrew Launcher's; one dumped from your
own console works too, but don't share those): their format and permissions
are kept and this game's title ID, names, executable and save sizes are put
in. Without them, starter files from WiiUBrew's examples are written: enough
to check the layout, NOT to install (cos.xml then has no permissions).

Also in meta/: iconTex.tga (assets/wiiu/icon.png), bootTvTex.tga and
bootDrcTex.tga (the splash images), bootLogoTex.tga (the title logo), and
bootSound.btsnd when assets/wiiu/bootSound.btsnd is there (from the console:
the jingle titles play on the Wii U Menu).
"""
import argparse
import re
import shutil
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "out" / "title"
WIIU = ROOT / "assets" / "wiiu"

TITLE_ID = "0005000010474457"   # homebrew range; src/wiiu_system.h's GD_TITLE_ID
GROUP_ID = "00004744"
PRODUCT_CODE = "WUP-P-GDWU"  # the P of the Homebrew Launcher's (WUP-P-HBLD)
RPX = "GeometryDashWiiU.rpx"
NAME = "Geometry Dash"
PUBLISHER = "Geometry Dash Wii U port"
SAVE_SIZE = "0000000002000000"  # 32 MB of common save data (far more than it needs)


def set_tag(xml, tag, value):
    """the value of <tag ...>value</tag>, wherever it is (attributes kept)"""
    new, n = re.subn(rf"(<{tag}\b[^>]*>)[^<]*(</{tag}>)", lambda m: m.group(1) + value + m.group(2), xml)
    return new, n


def fill(xml, values, required=()):
    for tag, value in values.items():
        xml, n = set_tag(xml, tag, value)
        if not n and tag in required:
            raise SystemExit(f"the template has no <{tag}>")
    return xml


LANGS = ["ja", "en", "fr", "de", "it", "es", "zhs", "ko", "nl", "pt", "ru", "zht"]


def starter_app():
    return f"""<?xml version="1.0" encoding="utf-8"?>
<app type="complex" access="777">
  <version type="unsignedInt" length="4">15</version>
  <os_version type="hexBinary" length="8">000500101000400A</os_version>
  <title_id type="hexBinary" length="8">{TITLE_ID}</title_id>
  <title_version type="hexBinary" length="2">0000</title_version>
  <sdk_version type="unsignedInt" length="4">21012</sdk_version>
  <app_type type="hexBinary" length="4">80000000</app_type>
  <group_id type="hexBinary" length="4">{GROUP_ID}</group_id>
  <os_mask type="hexBinary" length="32">{"0" * 64}</os_mask>
</app>
"""


def starter_cos():
    stacks = "".join(f'  <default_stack{i}_size type="hexBinary" length="4">00000000</default_stack{i}_size>\n' for i in range(3))
    stacks += "".join(f'  <default_redzone{i}_size type="hexBinary" length="4">00000000</default_redzone{i}_size>\n' for i in range(3))
    stacks += "".join(f'  <exception_stack{i}_size type="hexBinary" length="4">00001000</exception_stack{i}_size>\n' for i in range(3))
    return f"""<?xml version="1.0" encoding="utf-8"?>
<!-- a starter (WiiUBrew's example): NO permissions. Rebuild with
     --reference before installing -->
<app type="complex" access="777">
  <version type="unsignedInt" length="4">20</version>
  <cmdFlags type="unsignedInt" length="4">0</cmdFlags>
  <argstr type="string" length="4096">{RPX}</argstr>
  <avail_size type="hexBinary" length="4">00000000</avail_size>
  <codegen_size type="hexBinary" length="4">00000000</codegen_size>
  <codegen_core type="hexBinary" length="4">00000001</codegen_core>
  <max_size type="hexBinary" length="4">40000000</max_size>
  <max_codesize type="hexBinary" length="4">0E000000</max_codesize>
{stacks}</app>
"""


def starter_meta():
    names = "".join(f'  <longname_{l} type="string" length="512">{NAME}</longname_{l}>\n'
                    f'  <shortname_{l} type="string" length="{512 if l in ("ja", "en") else 256}">{NAME}</shortname_{l}>\n'
                    f'  <publisher_{l} type="string" length="256">{PUBLISHER}</publisher_{l}>\n' for l in LANGS)
    return f"""<?xml version="1.0" encoding="utf-8"?>
<menu type="complex" access="777">
  <version type="unsignedInt" length="4">33</version>
  <product_code type="string" length="32">{PRODUCT_CODE}</product_code>
  <title_version type="unsignedInt" length="4">0</title_version>
  <os_version type="hexBinary" length="8">000500101000400A</os_version>
  <title_id type="hexBinary" length="8">{TITLE_ID}</title_id>
  <group_id type="hexBinary" length="4">{GROUP_ID}</group_id>
  <app_launch_type type="hexBinary" length="4">00000000</app_launch_type>
  <common_save_size type="hexBinary" length="8">{SAVE_SIZE}</common_save_size>
  <account_save_size type="hexBinary" length="8">0000000000000000</account_save_size>
  <drc_use type="unsignedInt" length="4">1</drc_use>
  <network_use type="unsignedInt" length="4">0</network_use>
  <online_account_use type="unsignedInt" length="4">0</online_account_use>
  <region type="hexBinary" length="4">FFFFFFFF</region>
{names}</menu>
"""


def from_reference(ref):
    app = (ref / "code" / "app.xml").read_text(encoding="utf-8")
    cos = (ref / "code" / "cos.xml").read_text(encoding="utf-8")
    meta = (ref / "meta" / "meta.xml").read_text(encoding="utf-8")
    app = fill(app, {"title_id": TITLE_ID, "group_id": GROUP_ID, "title_version": "0000"},
               required=("title_id", "group_id"))
    cos = fill(cos, {"argstr": RPX}, required=("argstr",))
    # only what has to be this game's: the reference title launches as it is
    # (an installed title with its own save size and network_use refused to
    # start, error 157-1101), so its save size and the rest stay
    values = {"title_id": TITLE_ID, "group_id": GROUP_ID, "product_code": PRODUCT_CODE}
    for l in LANGS:
        values[f"longname_{l}"] = NAME
        values[f"shortname_{l}"] = NAME
        values[f"publisher_{l}"] = PUBLISHER
    # the reference's add-on content and ratings don't belong to this game
    meta = re.sub(r"(<add_on_unique_id\d*\b[^>]*>)[^<]*(</add_on_unique_id\d*>)", r"\g<1>00000000\2", meta)
    meta = fill(meta, values, required=("title_id", "group_id"))
    return app, cos, meta


def tga(image, size, path, alpha):
    im = image.convert("RGBA" if alpha else "RGB")
    if im.size != size:
        im = im.resize(size, Image.Resampling.LANCZOS)
    im.save(path, compression=None)  # uncompressed, bottom-left origin


def main(reference):
    if OUT.exists():
        shutil.rmtree(OUT)
    code, content, meta_dir = OUT / "code", OUT / "content", OUT / "meta"
    for d in (code, meta_dir):
        d.mkdir(parents=True)

    rpx = ROOT / "out" / RPX
    if not rpx.exists():
        raise SystemExit("build the game first (make rpx)")
    shutil.copy2(rpx, code / RPX)
    shutil.copytree(ROOT / "out" / "content", content)
    for stamp in content.rglob(".stamp"):
        stamp.unlink()

    if reference:
        app, cos, meta = from_reference(Path(reference))
    else:
        app, cos, meta = starter_app(), starter_cos(), starter_meta()
        print("NOTE: starter app.xml/cos.xml/meta.xml (no permissions): rebuild with --reference to install")
    (code / "app.xml").write_text(app, encoding="utf-8")
    (code / "cos.xml").write_text(cos, encoding="utf-8")
    (meta_dir / "meta.xml").write_text(meta, encoding="utf-8")

    tga(Image.open(WIIU / "icon.png"), (128, 128), meta_dir / "iconTex.tga", True)
    banner = Image.open(WIIU / "banner_source.png")
    tga(banner, (1280, 720), meta_dir / "bootTvTex.tga", False)
    tga(banner, (854, 480), meta_dir / "bootDrcTex.tga", False)
    # the small logo under the banner: the title logo, fitted into 170 x 42
    logo = Image.open(ROOT / "assets" / "gfx" / "wiiu_logo.png").convert("RGBA")
    logo = logo.crop(logo.getbbox())
    k = min(170 / logo.width, 42 / logo.height)
    logo = logo.resize((max(1, round(logo.width * k)), max(1, round(logo.height * k))), Image.Resampling.LANCZOS)
    boot_logo = Image.new("RGBA", (170, 42))
    boot_logo.alpha_composite(logo, ((170 - logo.width) // 2, (42 - logo.height) // 2))
    tga(boot_logo, (170, 42), meta_dir / "bootLogoTex.tga", True)
    sound = WIIU / "bootSound.btsnd"
    if sound.exists():
        shutil.copy2(sound, meta_dir / "bootSound.btsnd")
    else:
        print("NOTE: no assets/wiiu/bootSound.btsnd: the title has no boot sound")

    size = sum(f.stat().st_size for f in OUT.rglob("*") if f.is_file())
    print(f"title: {OUT} ({size / 1048576:.1f} MB), ID {TITLE_ID}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--reference", help="a dumped title's folder with code/app.xml, code/cos.xml, meta/meta.xml")
    main(ap.parse_args().reference)
