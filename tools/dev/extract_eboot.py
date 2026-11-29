#!/usr/bin/env python3
"""Exploration reference for the extraction chain (see PROGRESS.md session 3).

Walks: decrypted outer PFS image -> pfs_image.dat (PFSC v2) -> inner PFS ->
eboot.bin. This is the REFERENCE for the C++ port in flpkg (to be TDD'd
against synthetic fixtures); keep it behaviorally in sync until the port
lands. Layouts: docs/formats.md (all VERIFIED). Needs dump/extracted/
update_pfs_image.dec from `flpkg pfs decrypt`.
"""
import struct, zlib, os, sys

IMG = r"C:\dev\firstlight-host\dump\extracted\update_pfs_image.dec"
OUT = r"C:\dev\firstlight-host\dump\extracted\update"
f = open(IMG, "rb")
def rd(off, n):
    f.seek(off); return f.read(n)

class Pfs:
    def __init__(self, name, readfn):
        self.read = readfn
        sb = readfn(0, 0x400)
        self.bbs = struct.unpack_from("<I", sb, 0x20)[0]
        self.dinode_count = struct.unpack_from("<Q", sb, 0x30)[0]
        self.srd_ino = struct.unpack_from("<Q", sb, 0x48)[0]
        self.mode = struct.unpack_from("<H", sb, 0x1C)[0]
        self.signed = (self.mode & 1) != 0
        self.wide = (self.mode & 2) != 0
        self.dsize = 0x60 + (0x2B0 if self.signed and self.wide else
                             0x268 if self.signed else
                             0x90 if self.wide else 0x48)
        self.ipb = self.bbs // self.dsize
        self.srd = sb[0x50:0x50+0x310]
        self.srd_flags = struct.unpack_from("<I", self.srd, 0x04)[0]
        # entry stride/num-offset per format (sig entries for signed, plain u32/u64 else)
        if self.signed:
            self.estride, self.eoff = (40, 32) if self.wide else (36, 32)
        else:
            self.estride, self.eoff = (8, 0) if self.wide else (4, 0)
        def srd_block(i):
            # embedded super-root dinode is ALWAYS block_sig64-style
            # (flatz: pfs_is_super_root_dinode -> sdi64 entries)
            return struct.unpack_from("<q", self.srd, 0x68 + i*40 + 32)[0]
        self.srd_map = srd_block
        print(f"[{name}] bbs=0x{self.bbs:x} mode=0x{self.mode:x} signed={self.signed} "
              f"wide={self.wide} dinodes={self.dinode_count} dsize=0x{self.dsize:x} "
              f"ipb={self.ipb} srd0={self.srd_map(0)}")

    def blk_entry(self, buf, base, i):
        off = base + i*self.estride + self.eoff
        fmt = "<q" if self.wide else "<i"
        return struct.unpack_from(fmt, buf, off)[0]

    def get_dinode(self, ino):
        i1, i2 = ino // self.ipb, ino % self.ipb
        blk = self.srd_map(0) + i1 if (self.srd_flags & 0x10) else self.srd_map(i1)
        return self.read(blk * self.bbs + i2 * self.dsize, self.dsize)

    def data_blocks(self, dinode, count):
        flags = struct.unpack_from("<I", dinode, 0x04)[0]
        union = 0x60
        def dblock(i):
            return self.blk_entry(dinode, union + 0x04, i)
        def iblock(i):
            base = union + 0x04 + 12*self.estride
            return self.blk_entry(dinode, base, i)
        out = []
        if flags & 0x10:
            return [dblock(0) + i for i in range(count)]
        for i in range(min(count, 12)):
            out.append(dblock(i))
        if count <= 12:
            return out
        spb = self.bbs // self.estride
        t0 = self.read(iblock(0) * self.bbs, self.bbs)
        for i in range(min(count - 12, spb)):
            out.append(self.blk_entry(t0, 0, i))
        if count <= 12 + spb:
            return out
        t1 = self.read(iblock(1) * self.bbs, self.bbs)
        j = 0
        while len(out) < count:
            sub = self.read(self.blk_entry(t1, 0, j) * self.bbs, self.bbs)
            for i in range(spb):
                if len(out) >= count:
                    break
                out.append(self.blk_entry(sub, 0, i))
            j += 1
        return out

    def file_data(self, dinode, size):
        count = (size + self.bbs - 1) // self.bbs
        out = bytearray()
        for blk in self.data_blocks(dinode, count):
            out += self.read(blk * self.bbs, self.bbs)
        return bytes(out[:size])

def parse_dirents(data):
    ents, pos = [], 0
    while pos + 16 <= len(data):
        ino, typ, nlen, esize = struct.unpack_from("<IiiI", data, pos)
        if esize <= 0 or nlen < 0 or nlen > 255 or pos + esize > len(data):
            break
        ents.append((ino, typ, data[pos+16:pos+16+nlen].decode("ascii", "replace")))
        pos += esize
    return ents

def dir_data(pfs, ino):
    d = pfs.get_dinode(ino)
    size = struct.unpack_from("<Q", d, 0x08)[0]
    return parse_dirents(pfs.file_data(d, size))

# ---- outer PFS: extract pfs_image.dat ----
outer = Pfs("outer", rd)
tree = dir_data(outer, outer.srd_ino)
print("srd:", tree)
uroot = [i for i, t, n in tree if n == "uroot"][0]
uroot_ents = dir_data(outer, uroot)
print("uroot:", uroot_ents)
target = [i for i, t, n in uroot_ents if n == "pfs_image.dat"][0]
d = outer.get_dinode(target)
size = struct.unpack_from("<Q", d, 0x08)[0]
print(f"pfs_image.dat ino={target} size={size}")
data = outer.file_data(d, size)
assert data[:4] == b"PFSC", f"bad magic {data[:4]!r}"
os.makedirs(OUT, exist_ok=True)
open(os.path.join(OUT, "pfs_image.dat"), "wb").write(data)
print("wrote pfs_image.dat", len(data))

# ---- PFSC lazy reader ----
class Pfsc:
    def __init__(self, blob):
        self.b = blob
        (self.magic, u1, u2, self.block_size, self.align, u3) = struct.unpack_from("<6I", blob, 0)
        self.table_off, self.data_off, self.rounded = struct.unpack_from("<3Q", blob, 0x18)
        self.n = self.rounded // self.block_size
        self.map = struct.unpack_from(f"<{self.n+1}Q", blob, self.table_off)
        print(f"[pfsc] block_size=0x{self.block_size:x} chunks={self.n} table@0x{self.table_off:x}")
        self.cache = {}
    def chunk(self, i):
        if i not in self.cache:
            raw = self.b[self.map[i]:self.map[i+1]]
            sz = len(raw)
            if sz == self.block_size:
                dec = raw                      # stored uncompressed
            elif sz > self.block_size:
                dec = bytes(self.block_size)   # sparse (zero) chunk
            else:
                dec = zlib.decompress(raw[2:], -15)[:self.block_size]
            self.cache[i] = dec
            if len(self.cache) > 8:
                self.cache.pop(next(iter(self.cache)))
        return self.cache[i]
    def read(self, off, n):
        out = bytearray()
        while n > 0:
            i = off // self.block_size
            within = off % self.block_size
            c = self.chunk(i)
            take = min(n, self.block_size - within)
            out += c[within:within+take]
            off += take; n -= take
        return bytes(out)

pf = Pfsc(data)
print("inner sb head:", pf.read(0, 32).hex())

# ---- inner PFS ----
inner = Pfs("inner", pf.read)
inner_tree = dir_data(inner, inner.srd_ino)
print("inner srd:", inner_tree)
# user root usually named 'uroot'; eboot.bin at its root
uroot2 = [i for i, t, n in inner_tree if n == "uroot"]
ents = dir_data(inner, uroot2[0]) if uroot2 else inner_tree
print("inner uroot:", ents)
hit = [i for i, t, n in ents if n == "eboot.bin"]
if not hit:
    for ino, t, n in ents:
        if t == 3:
            sub = dir_data(inner, ino)
            print(f"  dir {n!r}:", sub)
            hit += [i for i, t2, n2 in sub if n2 == "eboot.bin"]
if not hit:
    sys.exit("eboot.bin not found")
dd = inner.get_dinode(hit[0])
esz = struct.unpack_from("<Q", dd, 0x08)[0]
print(f"eboot.bin ino={hit[0]} size={esz}")
eb = inner.file_data(dd, esz)
open(os.path.join(OUT, "eboot.bin"), "wb").write(eb)
print("wrote eboot.bin; magic:", eb[:4], eb[:16].hex())
