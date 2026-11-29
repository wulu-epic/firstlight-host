# formats.md — Container & Format Knowledge Base

Field notes. **Verified** = confirmed against a real file by this project.
**Expected** = high-confidence prior knowledge (sibling projects / public
docs), pending first-file verification. Never implement against an Expected
detail without verifying it against a real dump and updating this file.

## Containers

| Container | Magic (first bytes) | Status | Handling |
|---|---|---|---|
| ELF64 | `7F 45 4C 46` ("\x7fELF") | Verified (standard) | `fl::elf::ParseElf64` — segments, sections, entry |
| SELF (PS4 signed ELF) | `4F 15 3D 1D` | Expected | `flinspect identify` sniffs it; unwrap lands Phase 2 |
| PKG / FPKG | `7F 43 4E 54` ("\x7fCNT") | **Verified** (CUSA00575 base + update) | `flpkg list/sfo/extract`; layout below |
| ISO 9660 | `CD 00 1` at 0x8001 | Verified (standard) | extraction tooling Phase 2 |
| PFS (outer image) | superblock at image block 0, unencrypted | **Verified** (bytes at body end) | decryptor in progress |

## PKG layout (VERIFIED against CUSA00575 base + v1.04 update)

Big-endian header at 0x000 (0x80 bytes). Fields cross-checked on both files:

| Off | Field | Base | Update v1.04 |
|---|---|---|---|
| 0x004 | type | 0x1 (fake pkg; retail = 0x80000000 bit) | 0x1 |
| 0x00C | file_count | 15 | 15 |
| 0x010 | entry_count | 22 | 23 |
| 0x018 | table_offset (file table) | 0x2a80 | 0x2ac0 |
| 0x020 | body_offset | 0x2000 | 0x2000 |
| 0x028 | body_size | 0xa7e000 | 0x27e000 |
| 0x040 | content_id (36 bytes) | UP9000-CUSA00575_00-FIRSTLIGHTSHIP00 | same |

File entries (0x20 bytes, BE): `{u32 id, u32 nameOff, u32 flags1, u32 flags2,
u32 off, u32 size, u64 pad}`. The table is itself listed as entry id 0x0100.
Name table = entry 0x0200: leading NUL + cstrings; `nameOff` = byte offset
into that blob. `flags1 & 0x80000000` = encrypted; `flags2 >> 12 & 0xF` =
key index (verified: image key entry uses index 3).

Known entry IDs (verified present): 0x0001 digest table, 0x0010 entry keys
(0x800 bytes; starts with SHA256(content_id padded to 0x30) — found at
0x2000 in both files), 0x0020 **image key** (0x100 bytes, RSA-encrypted
EKPFS, key index 3, encrypted), 0x0100 meta (= file table), 0x0200 names,
0x1000 param.sfo (unencrypted!), 0x1001-0x1008 playgo files, 0x1200/0x1220/
0x1006 icons, 0x1400 trophy00.trp.

**Game data location (verified):** the big IMG0/outer-PFS image lives at
`body_offset + body_size` → EOF (base: 0xA80000→9.3 GB; update:
0x280000→2.5 GB), NOT in the entry table. Superblock (block 0) is
unencrypted — both files share identical bytes there; +0x370 holds a
32-byte high-entropy region matching the documented PFS key seed.

## PFS decryption recipe (documented sources; landing in flpkg next)

1. EKPFS (32 B): RSA-2048-decrypt entry 0x0020 with the fake "mount-image"
   keypair used by all fpkg tools (LibOrbisPkg/psdevwiki — private key
   publicly known for fake pkgs).
2. seed = image[0x370:0x380]. HMAC-SHA256(key=EKPFS, msg=le32(1)||seed) →
   tweakKey=[0:16], dataKey=[16:32] (ShadPKG/LibOrbisPkg).
3. AES-XTS-128-decrypt image from block 2 (block size per superblock;
   likely 0x10000, to verify) → inner `pfs_image.dat` (PFSC v2, chunked
   zlib) → inner PFS → eboot.bin etc.

## Version pin (ADR-004)

Target build = **CUSA00575 (USA) base + v1.04 update**, SHA-256:

```
8cd54c44307ccab5ba2ede3fcd5dddc90c4f98c491897b5e137ed4fa999d0794  InFamous.First.Light-CUSA00575-USA-Game-(5.05+)-PS4.pkg
91cedc213bd29564c97ec929f5b6e8ef5e98e90563112a30f33225c674f9d330  InFamous.First.Light-CUSA00575-USA-Update-v1.04-(5.05+)-PS4.pkg
```

param.sfo (update): TITLE_ID=CUSA00575, TITLE=inFAMOUS First Light™,
APP_VER=01.04, SYSTEM_VER=40894464, CONTENT_ID=UP9000-CUSA00575_00-
FIRSTLIGHTSHIP00.

## ELF details (this project)

- Fixture layout (synthetic, for tests): segment 0 @vaddr 0x10000 holds
  headers, x86-64 code, `.flimports` records, `.flgot` slots; segment 1
  @vaddr 0x20000 exercises memSize>fileSize zero-fill.
- Import records (fixture contract, 40 bytes each):
  `{ uint64 nid; char module[16]; char library[16] }` in section `.flimports`;
  matching 8-byte slots in `.flgot` (order = record order). The REAL Orbis
  import mechanism (NID encoding in .dynsym etc.) gets recorded here from the
  first real `eboot.bin` — that inspection is the Phase 2 kickoff.

## NIDs (Expected)

Orbis library imports are identified by 64-bit NIDs (hash-derived). Public
NID databases exist in the homebrew community (e.g. openOrbis/ps4libdoc).
Verify actual encoding against the real dump before building the decoder.

## Audio (Phase 4)

ATRAC9 codec (PS4/Vita standard). Open-source decoders exist (Vita homebrew
heritage; FFmpeg has an ATRAC9 decoder). Verify which variant the game uses
from its audio headers when the dump arrives.

## GPU (Phase 3 — see shadPS4 sources, GPL)

- PM4 packet streams: DCB (draw), CCB (constant/state), ACB (async compute),
  doorbell (`sceGnmDingDong`) submission.
- Known generic-stack failure points to watch: depth format promotion
  (R8G8B8A8-as-depth), BC-block views on 1D images, image metadata
  (HTILE/CMASK/DBUF). Second Son hits all of these in shadPS4 today.

## Version pinning

One release + one region + base + latest update. The pin (file hashes of
eboot.bin + key data files) is recorded here once the dump is fingerprinted.
