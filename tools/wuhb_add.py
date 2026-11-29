"""Add files to a .wuhb bundle (wuhbtool can't: its /meta only gets meta.ini
and the icon and splash images).

    python3 tools/wuhb_add.py in.wuhb out.wuhb meta/bootSound.btsnd=assets/wiiu/bootSound.btsnd
    python3 tools/wuhb_add.py --check a.wuhb [b.wuhb]

Aroma's homebrew-on-menu plugin plays meta/bootSound.btsnd from the bundle
as the title's sound on the Wii U Menu (it has no default one).

The bundle is a RomFS like wuhbtool writes it (devkitPro wut-tools,
src/wuhbtool/services/RomFSService.cpp): a 0x50-byte header ("WUHB", the
rest big-endian), the files' data from 0x200 (each 16-aligned), then the
directory hash table, directory table, file hash table and file table.
Entries are found by name: hash(parent entry's offset, name) picks a bucket,
and each entry's hash field chains to the next one in its bucket.

--check reads every file by name the way the console does, and with two
bundles compares each file of the first with the second's.
"""
import struct
import sys

EMPTY = 0xFFFFFFFF
PART = 0x200


def align(v, a):
    return (v + a - 1) & ~(a - 1)


def table_count(n):
    if n < 3:
        return 3
    if n < 19:
        return n | 1
    c = n
    while any(c % p == 0 for p in (2, 3, 5, 7, 11, 13, 17)):
        c += 1
    return c


def path_hash(parent, name):
    h = (parent ^ 123456789) & 0xFFFFFFFF
    for ch in name.encode():
        h = ((h >> 5) | (h << 27)) & 0xFFFFFFFF
        h ^= (ch - 32) if 97 <= ch <= 122 else ch
    return h


class Archive:
    def __init__(self, path):
        self.f = open(path, "rb")
        h = self.f.read(0x50)
        if h[:4] != b"WUHB":
            raise SystemExit(f"{path}: not a .wuhb")
        (self.dh_ofs, self.dh_size, self.dt_ofs, self.dt_size,
         self.fh_ofs, self.fh_size, self.ft_ofs, self.ft_size, self.part) = struct.unpack_from(">9Q", h, 8)
        self.dhash = self._read(self.dh_ofs, self.dh_size)
        self.dtab = self._read(self.dt_ofs, self.dt_size)
        self.fhash = self._read(self.fh_ofs, self.fh_size)
        self.ftab = self._read(self.ft_ofs, self.ft_size)

    def _read(self, ofs, size):
        self.f.seek(ofs)
        return self.f.read(size)

    def dir_entry(self, o):
        parent, sibling, child, file, hsh, n = struct.unpack_from(">6I", self.dtab, o)
        return parent, sibling, child, file, hsh, self.dtab[o + 0x18:o + 0x18 + n].decode()

    def file_entry(self, o):
        parent, sibling, offset, size, hsh, n = struct.unpack_from(">IIQQII", self.ftab, o)
        return parent, sibling, offset, size, hsh, self.ftab[o + 0x20:o + 0x20 + n].decode()

    def tree(self, o=0):
        """{name: subtree or (data offset, size)} by following the links"""
        _, _, child, file, _, _ = self.dir_entry(o)
        out = {}
        c = child
        while c != EMPTY:
            _, sib, _, _, _, name = self.dir_entry(c)
            out[name] = self.tree(c)
            c = sib
        f = file
        while f != EMPTY:
            _, sib, offset, size, _, name = self.file_entry(f)
            out[name] = (offset, size)
            f = sib
        return out

    def data(self, offset, size):
        return self._read(self.part + offset, size)

    def lookup(self, path):
        """a file's (offset, size), found by name hashes as the console does"""
        parts = path.strip("/").split("/")
        cur = 0
        for name in parts[:-1]:
            o = struct.unpack_from(">I", self.dhash, 4 * (path_hash(cur, name) % (len(self.dhash) // 4)))[0]
            while o != EMPTY:
                parent, _, _, _, nxt, n = self.dir_entry(o)
                if parent == cur and n == name:
                    break
                o = nxt
            if o == EMPTY:
                return None
            cur = o
        name = parts[-1]
        o = struct.unpack_from(">I", self.fhash, 4 * (path_hash(cur, name) % (len(self.fhash) // 4)))[0]
        while o != EMPTY:
            parent, _, offset, size, nxt, n = self.file_entry(o)
            if parent == cur and n == name:
                return offset, size
            o = nxt
        return None


def files_of(tree, prefix=""):
    for name, v in tree.items():
        if isinstance(v, dict):
            yield from files_of(v, prefix + name + "/")
        else:
            yield prefix + name, v


def write(tree, out_path, source):
    """tree: {name: subtree | (source archive offset, size) | bytes}"""
    dirs = []   # [name, parent index, subdir indexes, files, entry offset]
    files = []  # [name, dir index, value, entry offset, data offset, size]

    def collect(node, name, parent):
        i = len(dirs)
        dirs.append([name, parent, [], [], 0])
        for n, v in node.items():
            if isinstance(v, dict):
                dirs[i][2].append(collect(v, n, i))
            else:
                dirs[i][3].append(len(files))
                size = len(v) if isinstance(v, bytes) else v[1]
                files.append([n, i, v, 0, 0, size])
        return i

    collect(tree, "", 0)
    o = 0
    for d in dirs:
        d[4] = o
        o += 0x18 + align(len(d[0].encode()), 4)
    # wuhbtool's table has one more (empty) root-sized entry at its end (its
    # count of the directories starts at 1 and then counts the root again):
    # kept, so the bundle is laid out exactly as wuhbtool's
    dir_table_size = o + 0x18
    o = 0
    data = 0
    for f in files:
        f[3] = o
        o += 0x20 + align(len(f[0].encode()), 4)
        data = align(data, 0x10)
        f[4] = data
        data += f[5]
    file_table_size = o

    dcount, fcount = table_count(len(dirs)), table_count(len(files))
    dhash = [EMPTY] * dcount
    fhash = [EMPTY] * fcount
    dtab = bytearray(dir_table_size)
    ftab = bytearray(file_table_size)
    for i, d in enumerate(dirs):
        name, parent, subs, fs, eo = d
        parent_eo = dirs[parent][4]
        siblings = dirs[parent][2] if i else []
        k = siblings.index(i) if i else -1
        sib = dirs[siblings[k + 1]][4] if i and k + 1 < len(siblings) else EMPTY
        child = dirs[subs[0]][4] if subs else EMPTY
        first = files[fs[0]][3] if fs else EMPTY
        h = path_hash(parent_eo, name) % dcount
        chain, dhash[h] = dhash[h], eo
        nb = name.encode()
        struct.pack_into(">6I", dtab, eo, parent_eo, sib, child, first, chain, len(nb))
        dtab[eo + 0x18:eo + 0x18 + len(nb)] = nb
    for d in dirs:
        for k, fi in enumerate(d[3]):
            name, di, v, eo, dofs, size = files[fi]
            sib = files[d[3][k + 1]][3] if k + 1 < len(d[3]) else EMPTY
            h = path_hash(d[4], name) % fcount
            chain, fhash[h] = fhash[h], eo
            nb = name.encode()
            struct.pack_into(">IIQQII", ftab, eo, d[4], sib, dofs, size, chain, len(nb))
            ftab[eo + 0x20:eo + 0x20 + len(nb)] = nb

    dh_ofs = align(data + PART, 4)
    dt_ofs = dh_ofs + 4 * dcount
    fh_ofs = dt_ofs + dir_table_size
    ft_ofs = fh_ofs + 4 * fcount
    with open(out_path, "wb") as out:
        out.write(b"WUHB" + struct.pack(">I9Q", 0x50, dh_ofs, 4 * dcount, dt_ofs, dir_table_size,
                                         fh_ofs, 4 * fcount, ft_ofs, file_table_size, PART))
        for f in files:
            out.seek(PART + f[4])
            v = f[2]
            if isinstance(v, bytes):
                out.write(v)
            else:
                left, pos = v[1], v[0]
                while left:
                    chunk = source.data(pos, min(left, 4 << 20))
                    out.write(chunk)
                    pos += len(chunk)
                    left -= len(chunk)
        out.seek(dh_ofs)
        out.write(struct.pack(f">{dcount}I", *dhash))
        out.write(dtab)
        out.write(struct.pack(f">{fcount}I", *fhash))
        out.write(ftab)


def check(a_path, b_path=None):
    a = Archive(a_path)
    b = Archive(b_path) if b_path else None
    n = 0
    for path, (offset, size) in files_of(a.tree()):
        found = a.lookup(path)
        if found != (offset, size):
            raise SystemExit(f"{a_path}: {path} not found by its name hash")
        if b:
            fb = b.lookup(path)
            if not fb or fb[1] != size:
                raise SystemExit(f"{b_path}: {path} missing or a different size")
            for pos in range(0, size, 4 << 20):
                k = min(4 << 20, size - pos)
                if a.data(offset + pos, k) != b.data(fb[0] + pos, k):
                    raise SystemExit(f"{path}: different contents")
        n += 1
    print(f"{a_path}: {n} files, all found by name" + (f", identical in {b_path}" if b else ""))


def main(argv):
    if argv[0] == "--check":
        check(*argv[1:3])
        return
    src_path, out_path, adds = argv[0], argv[1], argv[2:]
    src = Archive(src_path)
    tree = src.tree()
    for a in adds:
        inner, local = a.split("=", 1)
        parts = inner.strip("/").split("/")
        node = tree
        for p in parts[:-1]:
            node = node.setdefault(p, {})
        node[parts[-1]] = open(local, "rb").read()
    write(tree, out_path, src)
    print(f"{out_path}: added {', '.join(a.split('=')[0] for a in adds)}")


if __name__ == "__main__":
    main(sys.argv[1:])
