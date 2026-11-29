"""Read Geometry Dash's object id -> sprite frame table out of GeometryDash.exe
(the PC game's ObjectToolbox: the code pairs each "*_001.png" frame name with
its object id) and save it as tools/gd_object_frames.json.

    python3 tools/gd_exe_frames.py "/path/to/Geometry Dash/GeometryDash.exe"

For each reference to a frame name in the code, the small integers moved or
pushed just around it are candidate ids; the id a frame is paired with is
the one seen there most. Checked on known pairs: ring_01 -> 36,
gravJumpRing_01 -> 1022, dropRing_01 -> 1330, portal_17 -> 1331,
dashRing_01 -> 1704.
"""
import json
import re
import struct
import sys
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main(exe_path):
    exe = Path(exe_path).read_bytes()
    pe = struct.unpack_from("<I", exe, 0x3C)[0]
    nsec = struct.unpack_from("<H", exe, pe + 6)[0]
    opt = pe + 24
    image_base = struct.unpack_from("<I", exe, opt + 28)[0]
    sec_off = opt + struct.unpack_from("<H", exe, pe + 20)[0]
    sections = []
    for i in range(nsec):
        name, vsize, va, rsize, raw = struct.unpack_from("<8sIIII", exe, sec_off + 40 * i)
        sections.append((name.rstrip(b"\0").decode(), va, vsize, raw, rsize))

    def off_to_va(off):
        for _, va, _, raw, rs in sections:
            if raw <= off < raw + rs:
                return image_base + va + off - raw
        return None

    strings = {}
    for m in re.finditer(rb"[A-Za-z0-9_]{3,60}_001\.png\0", exe):
        v = off_to_va(m.start())
        if v:
            strings[v] = m.group()[:-1].decode()

    text = next(s for s in sections if s[0] == ".text")
    code = exe[text[3]:text[3] + text[4]]
    pairs = defaultdict(Counter)
    imm = re.compile(rb"(?:\x68|\xc7\x45.|\xc7\x44\x24.|\xc7\x00|\xc7\x40.|\xb8|\xb9|\xba|\xbe|\xbf)(....)", re.S)
    for i in range(len(code) - 4):
        v = struct.unpack_from("<I", code, i)[0]
        if v not in strings:
            continue
        for m in imm.finditer(code[max(0, i - 40):i + 60]):
            n = struct.unpack_from("<I", m.group(1))[0]
            if 1 <= n <= 4000:
                pairs[strings[v]][n] += 1

    # each id's frame: the frame that names it most
    by_id = defaultdict(list)
    for frame, ids in pairs.items():
        for n, c in ids.items():
            by_id[n].append((c, frame))
    table = {str(n): sorted(v, reverse=True)[0][1] for n, v in sorted(by_id.items())}
    out = ROOT / "tools" / "gd_object_frames.json"
    out.write_text(json.dumps(table, indent=0, sort_keys=True), encoding="utf-8")
    for known, frame in ((36, "ring_01_001.png"), (1022, "gravJumpRing_01_001.png"),
                         (1330, "dropRing_01_001.png"), (1704, "dashRing_01_001.png")):
        print(known, table.get(str(known)), "ok" if table.get(str(known)) == frame else "MISMATCH")
    print(len(table), "ids ->", out)


if __name__ == "__main__":
    main(sys.argv[1])
