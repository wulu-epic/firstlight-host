# formats.md -> Container & Format Knowledge Base

Field notes. **Verified** = confirmed against a real file by this project.
**Expected** = high-confidence prior knowledge (sibling projects / public
docs), pending first-file verification. Never implement against an Expected
detail without verifying it against a real dump and updating this file.

## Containers

| Container | Magic (first bytes) | Status | Handling |
|---|---|---|---|
| ELF64 | `7F 45 4C 46` ("\x7fELF") | Verified (standard) | `fl::elf::ParseElf64` -> segments, sections, entry |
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
(0x800 bytes; starts with SHA256(content_id padded to 0x30) -> found at
0x2000 in both files), 0x0020 **image key** (0x100 bytes, RSA-encrypted
EKPFS, key index 3, encrypted), 0x0100 meta (= file table), 0x0200 names,
0x1000 param.sfo (unencrypted!), 0x1001-0x1008 playgo files, 0x1200/0x1220/
0x1006 icons, 0x1400 trophy00.trp.

**Game data location (verified):** the big IMG0/outer-PFS image lives at
`body_offset + body_size` ~ EOF (base: 0xA80000~9.3 GB; update:
0x280000~2.5 GB), NOT in the entry table. Superblock (block 0) is
unencrypted -> both files share identical bytes there; +0x370 holds a
32-byte high-entropy region matching the documented PFS key seed.

## Fake-pkg EKPFS chain (VERIFIED on CUSA00575 base + v1.04 update)

Source of truth: flatz `pkg_pfs_tool` (`get_entry_keyset_old`,
`setup_keyset_by_image_key`) cross-checked with LibOrbisPkg `Pkg.GetEkpfs` /
`Entry.WriteEncrypted`; every stage verified against the real dump via the
digest oracles below (implemented in `src/pkg/ekpfs.cpp`). No key material is
recorded here -> the keys derive from the user's own dump at runtime.

1. ENTRY_KEYS entry (id 0x10, 2048 B): `seedDigest(32) || digest[7](32 ea) ||
   key[7](256 ea)`. `key[i]` = RSA-2048-PKCS1-wrapped derived key i.
2. dk3 = RSA-PKCS1-decrypt(`key[3]`, PkgDerivedKey3Keyset) -> homebrew keyset
   from LibOrbisPkg `Util/Keys.cs` (`fake_keyset_data.cpp`, generated).
   Oracle: `digest[3] == SHA256(dk3) XOR dk3`.
3. meta = the IMAGE_KEY entry's raw 32-byte big-endian table record
   (id|nameOff|flags1|flags2|off|size|pad8).
4. h = SHA256(meta || dk3); AES-128-CBC-decrypt the IMAGE_KEY entry data
   (256 B) with key=h[16:32], iv=h[0:16] ("AesCbcCfb128" in homebrew =
   plain CBC; for block-aligned input flatz's CBC-CTS is plain CBC too).
   The result is the RSA **ciphertext** of the EKPFS (random-looking ->
   shape checks belong after the RSA step, not before).
5. EKPFS = RSA-PKCS1-decrypt(step-4 output, FakeMountImageKeyset) ~ 32 B.
   Oracle: `digest[1] == SHA256(EKPFS) XOR EKPFS`.

Entry-key AES for other keyIndex-3 entries (LICENSE etc.): identical chain
with that entry's own meta record (verified: entry 0x402 decrypts to an
NPTD-magic license blob).

## PFS decryption (VERIFIED -> `src/pfs/pfs_image.cpp`)

Superblock (LE, at image offset 0): version@0x00 (must be 1),
magic@0x08 (= 20130315), mode@0x1C (u16: bit0 signed, bit1 64-bit inodes,
bit2 encrypted, bit3 case-insensitive), basic_block_size@0x20,
nblock@0x28, dinode_count@0x30, data_block_count@0x38,
dinode_block_count@0x40, super_root_dir_ino@0x48, super_root_dinode@0x50
(always S64-style: block_sig64 entries -> digest[32] + i64 block at +32,
stride 40 -> at dinode+0x68; flags@0x54, flags&0x10 = contiguous file),
crypt_seed@0x370 (16 B).

XTS chain (PfsGenEncKey, flatz `XtsDecryptReader`):

1. `hmacKey = newCrypt ? HMAC-SHA256(EKPFS, seed) : EKPFS` -> newCrypt =
   PFS flags bit 0x2000000000000000 (our pkgs: off).
2. out = HMAC-SHA256(hmacKey, le32(1) || seed); tweakKey = out[0:16],
   dataKey = out[16:32]. XTS key material = dataKey||tweakKey (key1||key2).
3. Data unit = **4 KiB sector**; tweak = LE64(absolute sector index).
   Encryption active from sector basic_block_size/0x1000 (= 16 for 64 KiB
   blocks, i.e. bytes < 0x10000 are plaintext).

Measured: update image 2,557,804,544 B decrypts in ~31 s (batched ECB).

## PFS filesystem structures (VERIFIED -> ported to `src/pfs/`)

- Dinode top (0x60): mode u16@0, link u16@2, flags u32@4, size u64@8,
  size_uncompressed u64@0x10, 4xtime u64, 4xnsec u32, uid/gid u32,
  unkx2 u64, blocks u32@0x60; block map union@0x64.
- Signed-32 dinode (0x2C8): block_sig[12] db + block_sig[5] ib, entry =
  digest[32] + i32 block@+32, stride 36. Unsigned-32 (0xA8): u32 entries,
  stride 4, db@0x64, ib@0x94. (Signed-64 0x310 / unsigned-64 0x90-analog.)
- Dinode table: blocks addressed via the super-root dinode's block map
  (contiguous when its flags&0x10); `ino ~ block=map(ino//ipb), off =
  (ino%ipb)*dsize`, ipb = bbs/dsize.
- File block map: flags&0x10 ~ contiguous from db[0]; else 12 direct,
  then ib[0] = table block (bbs/stride entries), then ib[1] = block of
  table blocks (LibOrbisPkg `LoadFile`).
- Dirent (variable): ino u32, type i32 (2=file, 3=dir, 4='.', 5='..'),
  nameLen i32, entSize i32, name[nameLen], pad; entSize = align8(nameLen+17).
- Outer PFS of these pkgs (mode 0xd): srd = {flat_path_table, uroot};
  uroot = {pfs_image.dat}. Inner PFS (mode 0x8): uroot = {art, sce_module,
  sce_sys, eboot.bin, playgo.pgm, sce_discmap.plt, sce_discmap_patch.plt}.

## PFSC v2 (`pfs_image.dat`) (VERIFIED -> LibOrbisPkg PFSCReader; `src/pfs/pfsc_reader.cpp`)

Real header fields (update pkg): u1=0, u2=2, blockSize=0x10000,
align=0x10000, u3=0, table@0x400, data@0x80000, rounded=4,245,684,224
(= 64,784 chunks exactly; map has chunkCount+1 entries, last = end
sentinel = file size).

Header: magic "PFSC"@0, block_size@0xC, block_table_offset@0x18,
block_data_offset@0x20, rounded_file_size@0x28 (uncompressed size).
Block table = (rounded/block_size + 1) u64 chunk offsets. Chunk i
decompresses to block_size bytes:

- len == block_size ~ stored uncompressed;
- len >  block_size ~ sparse (all zeros);
- len <  block_size ~ raw deflate of bytes[2:] (2-byte header skipped).

Update pkg: 64,784 chunks x 64 KiB ~ 3.96 GiB uncompressed.

## eboot.bin (VERIFIED -> update pkg, 18,185,397 bytes)

Tooling: `flpkg pfs ls|extract <image> <outDir> [--file <path>]` runs the
full chain (outer PFS ~ pfs_image.dat ~ PFSC ~ inner PFS ~ tree rooted at
`uroot`) and accepts EITHER input shape: a decrypted outer image or a
bare PFSC (`pfs_image.dat`). `fl::pfs::OpenGameTree`
(`src/pfs/game_tree.cpp`, magic-sniffed) opens the game tree without
materializing an intermediate pfs_image.dat copy. Verified byte-identical
to the python reference (SHA-256
693dc18504f30ae106bcd33cbb0c1d29a3dbbdb330754ee9dc2194ca6b56e240).

Layering rule (learned the hard way, E29): a layered `--game-root`
(update over base) MUST serve the update's file for every path the
update ships - a fallback to an older layer for an updated file is a
silent version mismatch. The v1.04 eboot's container gate crashed on a
resource key that exists only in the v1.04 all_shaders.xpps (675,448 B,
114 chunks) while the v1.00 base copy (549,496 B, 103 chunks) was being
served. Extract each update tree completely before layering.

Fake-signed PS4 **SELF** (magic 0x1D3D154F); ELF at offset 0x160:
x86-64 (EM_X86_64), e_type 0xFE10 (SCE executable), OS/ABI 9 (FreeBSD),
entry 0x6ffd70, **no section headers** (shoff=0) -> program headers only.

SELF container layout (VERIFIED; structs per shadPS4 GPL
src/core/loader/elf.h, field-checked against the real eboot; `flinspect`
unwraps it natively -> `src/elf/self_image.{h,cpp}`):

- `0x00` self_header (0x20): magic@0x00, version@0x04 (0), mode@0x05 (1),
  endian@0x06 (1), attributes@0x07 (0x12), category@0x08, program_type@
  0x09, header_size@0x0C (0x480), meta_size@0x0E (0x470), file_size@0x10
  (= payload end; a 0x151-byte fake signature trails the file),
  segment_count@0x18 (10), unknown1A@0x1A (always 0x22).
- `0x20` self_segment_header[segment_count] (0x20 each): flags u64,
  file_offset u64, file_size u64, memory_size u64. Flags: bit0 ordered,
  bit1 encrypted, bit2 signed, bit3 compressed, bit11 (0x800) blocked,
  id = (flags >> 20) & 0xFFF. **id = the ELF PHDR index** (verified:
  LOAD~0, SCE_RELRO~1, LOAD~2, SCE_DYNLIBDATA~8, 0x6fffff00~9); every
  data blob is preceded by a small signed metadata blob (ids 1,3,5,7,9).
- Embedded ELF header follows the segment table (0x20 + 10x0x20 = 0x160
  on the real eboot); PHDRs at e_phoff relative to it.
- **p_offset semantics (VERIFIED):** the embedded ELF's PHDR p_offset
  values are the original *logical* ELF layout, NOT file offsets ->
  physical segment data lives at the segment table's file_offset values
  (contiguous chain). Evidence: file[0x4000] (logical LOAD start) is
  zeros while the INTERP string "/libexec/ld-elf." sits at entry
  file_offset 0x76d0; the DYNAMIC tag stream lives physically inside
  the DYNLIBDATA blob (segments overlap logically).

| # | type | file offset | notes |
|---|------|-------------|-------|
| 0 | LOAD (RX) | 0x4000 | vaddr 0x0, 0xdba370 |
| 1 | SCE_RELRO | 0xdc0000 | vaddr 0xdbc000 |
| 2 | LOAD (RW) | 0xea0000 | vaddr 0xe9c000, memsz 0x7399d4f (BSS) |
| 3 | SCE_PROCPARAM | 0xea0000 | 0x48 |
| 4 | DYNAMIC | 0x1157338 | 0xa40 |
| 5 | INTERP | 0x4000 | 0x15 |
| 6 | TLS | 0xea0060 | |
| 7 | GNU_EH_FRAME | 0xd6319c | |
| 8 | SCE_DYNLIBDATA | 0xf0e9e0 | 0x249398 -> import tables (module/NID/dynstr/dynsym) |
| 9 | 0x6fffff00 | 0x1157d80 | 0x34 |
| 10 | 0x6fffff01 | 0x1157db4 | 0x551 |

Library strings (`libkernel*`, `libSce*`) around 0xf0e389.

DYNAMIC tags (VERIFIED, 0xa40 @ 0x1157338):

- `0x61000015` (DT_SCE_NEEDED_MODULE) x28 + `0x61000019` x28 (paired
  module attr/version): one pair per imported module (libkernel.sprx +
  libSce*.sprx). Values pack {attr/version high 32, dynstr offset low 32}
  (e.g. 0x13000100000370 ~ name @dynstr+0x370).
- `0x61000007` (DT_SCE_FINGERPRINT) x1 (val 0 here),
  `0x61000009` (DT_SCE_ORIGINAL_FILENAME) = dynstr offset 0x464,
  `0x6100000d` (DT_SCE_MODULE_INFO) = 0x10100000489 (name @dynstr+0x489,
  version 1.0.1), `0x61000011` x1 (val 0).

Per-library import lists (NIDs) live in SCE_DYNLIBDATA (module import
table + NID/symbol tables + dynstr + dynsym + rela); its decode is the
Phase-2 decoder target -> to be recorded VERIFIED here once done.

## Version pin (ADR-004)

Target build = **CUSA00575 (USA) base + v1.04 update**, SHA-256:

```
8cd54c44307ccab5ba2ede3fcd5dddc90c4f98c491897b5e137ed4fa999d0794  InFamous.First.Light-CUSA00575-USA-Game-(5.05+)-PS4.pkg
91cedc213bd29564c97ec929f5b6e8ef5e98e90563112a30f33225c674f9d330  InFamous.First.Light-CUSA00575-USA-Update-v1.04-(5.05+)-PS4.pkg
```

param.sfo (update): TITLE_ID=CUSA00575, TITLE=inFAMOUS First Light(TM),
APP_VER=01.04, SYSTEM_VER=40894464, CONTENT_ID=UP9000-CUSA00575_00-
FIRSTLIGHTSHIP00.

## ELF details (this project)

- Fixture layout (synthetic, for tests): segment 0 @vaddr 0x10000 holds
  headers, x86-64 code, `.flimports` records, `.flgot` slots; segment 1
  @vaddr 0x20000 exercises memSize>fileSize zero-fill.
- Import records (fixture contract, 40 bytes each):
  `{ uint64 nid; char module[16]; char library[16] }` in section `.flimports`;
  matching 8-byte slots in `.flgot` (order = record order). The real Orbis
  import mechanism was decoded for the target on night session 5 -> see the
  next section (VERIFIED).

## Imports (SCE_DYNLIBDATA) -> VERIFIED on the CUSA00575 v1.04 eboot

Structures per shadPS4 GPL (ADR-001) `src/core/loader/elf.h` +
`src/core/linker.cpp`; every boundary below measured on the target eboot.

- PT_SCE_DYNLIBDATA (0x61000000) is one blob holding **all** dynamic
  tables. The DYNAMIC segment (p_type 2) nests inside it (its logical
  p_offset range is a subrange of the dynlibdata range), so both map to
  physical bytes through the segment-table entry whose `id` equals the
  owning PHDR index (see the SELF section above).
- DYNAMIC = `{i64 tag, u64 val}` pairs terminated by DT_NULL (real eboot:
  164 tags). Table values are offsets **relative to the dynlibdata blob
  start**. DT tag values (VERIFIED):

  | tag | name | tag | name |
  |---|---|---|---|
  | 0x61000007 | FINGERPRINT | 0x6100002f | RELA |
  | 0x61000009 | ORIGINAL_FILENAME | 0x61000031 | RELASZ |
  | 0x6100000d | MODULE_INFO | 0x61000033 | RELAENT |
  | 0x6100000f | NEEDED_MODULE | 0x61000035 | STRTAB |
  | 0x61000011 | MODULE_ATTR | 0x61000037 | STRSZ |
  | 0x61000013 | EXPORT_LIB | 0x61000039 | SYMTAB |
  | 0x61000015 | IMPORT_LIB | 0x6100003b | SYMENT |
  | 0x61000019 | IMPORT_LIB_ATTR | 0x6100003d | HASHSZ |
  | 0x61000025 | HASH | 0x6100003f | SYMTABSZ |
  | 0x61000027 | PLTGOT | 0x61000029 | JMPREL |
  | 0x6100002b | PLTREL | 0x6100002d | PLTRELSZ |

- Real dynlibdata layout chain (every boundary exact): strtab @0x18
  (0x2471) ~ symtab @0x2490 (0x3000 = 512 x 24 B) ~ jmprel @0x5490
  (0x2f40 = 500 PLT relocs) ~ rela @0x83d0 (0x23fb80) ~ hash @0x247f50
  (0xa08) ~ DYNAMIC tags @0x248958.
- `elf_symbol` (24 B): st_name u32, st_info u8 (bind = >>4, type = &0xf),
  st_other u8, st_shndx u16, st_value u64, st_size u64.
- `elf_relocation` (24 B): rel_offset u64, rel_info u64 (symbol = >>32,
  type = low 32), rel_addend i64. Types: 1 = R_X86_64_64,
  6 = GLOB_DAT, 7 = JUMP_SLOT, 8 = RELATIVE, 16 = DTPMOD64.
- **Import rule**: a relocation of type 1/6/7 whose symbol binds
  GLOBAL(1)/WEAK(2) is an import; its name is `dynstr + st_name`.
  LOCAL-bound and RELATIVE/DTPMOD64 relocations are internal.
  Real eboot: **950 import records** (500 PLT JUMP_SLOT + GLOB_DAT/64).
- Stored symbol names have the form `"<11-char NID>#<libChar>#<modChar>"`
  (e.g. `"Ou3iL1abvng#g#T"`, 15 chars + NUL = the 0x10-byte NID table
  entries). The two chars are the **library and module indexes** above,
  encoded with the NID alphabet, `A` = 0. VERIFIED against the OpenOrbis
  wiki worked example (`1jfXLRVzisc#A#B` = sceKernelUsleep, libkernel:
  lib A=0, mod B=1) and the real eboot (`Q3VBxCXhUHs#h#h` = memcpy:
  (libc, libc)).
- DT_NEEDED (33, classic offsets) and DT_SCE_NEEDED_MODULE /
  DT_SCE_IMPORT_LIB values index name strings in the same dynstr. The
  tag values pack `(id << 48) | (attr << 32) | dynstr_name_offset`:
  `id` is the **library index** (0-based, IMPORT_LIB) resp. **module
  index** (1-based, NEEDED_MODULE) referenced by import-entry name
  chars; attr is 0x0001 (lib) / 0x0101 (module) on the target.
  VERIFIED: memcpy `#h#h` resolves to (libc, libc); libkernel's module
  carries two libraries (libkernel id 32, libScePosix id 18).

Implementations: `src/elf/dynlib_import.{h,cpp}` (ParseDynamic,
CollectImports). CLI: `flinspect <eboot.bin> --imports` decodes this off a
real SELF (segment-table mapping included).

**Loader bring-up** (`src/loader/self_bringup.{h,cpp}`, `BringUpSelf` /
`PatchSceImports`): LOAD segments map at EXACT guest vaddrs via the SELF
segment table (entry id == PHDR index; PHDR p_offsets are the logical
layout) -> the guest is non-PIE and embeds absolute addresses, so host
pages must land at the same address (Windows: 64KB-granule reserve +
exact page commit; Linux: MAP_FIXED_NOREPLACE). Unmappable low addresses
(platform minimum, 64KB) become RECORDED HOLES, never silent relocations.
Import slots at (moduleBase + rel_offset) get the resolved stub address;
unresolved imports are recorded in the worklist and leave ok=false
(ADR-006) so more stubs can be registered and the bring-up re-run.

## NIDs (VERIFIED)

NID display strings are 11 chars over the alphabet
`ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-`
(base64 std with `/` rendered as `-`, trailing `=` stripped; 66 encoded
bits, low 2 of the last char unused).

**Derivation (name ~ NID), VERIFIED** (`src/nids/nid_derive.cpp`):

```
sha1  = SHA1(name_bytes || 518D64A635DED8C1E6B039B1C3E55230)  // 16-byte suffix key
bytes = byte_swap_u64(sha1[0:8])
nid   = base64_std(bytes), '=' stripped, '/' -> '-'
```

Source: OpenOrbis `create-fself` (GPL-3.0) `pkg/oelf/OELFGenDynlibData.go`
(`nidSuffixKey`, `calculateNID`) + the OpenOrbis-PS4-Toolchain wiki
"PS4 ELF Specification - Dynlib Data"; verified against the wiki's seven
worked name~NID pairs (tests/nid_derive_test.cpp) and against derived
pairs (e.g. `sceKernelOpen` ~ `1G3lF1Gg1k8`). The suffix key is shared
platform configuration, not a retail secret (ADR-007 precedent).

NID ~ *name* is not invertible; this project resolves names from a
generated table (`src/nids/nid_names_data.cpp`, built by
`tools/dev/gen_nid_names.py` from the OpenOrbis-PS4-Toolchain headers,
GPL-3.0) through the derivation above (`src/nids/nid_db.h`). Recomputing
coverage from the checked-in table gives names for 483/510 unique import
NIDs (94.7%), matching the 483 nonempty `name` fields in the pinned worklist
`docs/worklists/CUSA00575-v1.04.json`; these are separate checks of the generated
database and serialized worklist, and agree for this target. An earlier
historical note in PROGRESS.md reports 472/510 and is superseded by G12-95. Unknown NIDs are
reported unnamed (ADR-006). Community databases (OpenOrbis/ps4libdoc,
shadPS4 `AeroLib`) can extend coverage but are not vendored (ps4libdoc
ships without a license); a user-supplied database loader can be added
on the ADR-004 pattern if needed.

## Process bootstrap (entry contract)

- **Entry transfer (VERIFIED via fixture)**: the kernel jumps to the
  entry point with `rsp % 16 == 8`, `[rsp]` = EntryParams' first qword
  (`argc` + pad), `[rsp+8]` = second qword (`argv[0]`), `rdi` =
  &EntryParams, `rsi` = the exit function. A second `sub $8` makes the
  stack deliberately misaligned before the two pushes (real games'
  videoout code expects this). Contract source: shadPS4 GPL
  `RunMainEntry` trampoline (ADR-001); exercised end-to-end by the
  synthetic fixture (tests/bootstrap_test.cpp).
- `EntryParams { i32 argc; u32 pad; char* argv[33]; u64 entry_addr; }`
  (280 bytes) -> layout mirrors shadPS4 GPL src/core/linker.h.
- **TCB**: `{ tcb* self; dtv*; thread*; spare[2]; u64 canary; fiber* }`
  (0x38 bytes), self-pointer at offset 0. VERIFIED usage on the target
  eboot: its code contains `mov rax, fs:[0x0]` TCB self-reads (FreeBSD
  convention: thread pointer in FS). Layout mirrors shadPS4 GPL
  src/core/tls.h.
- **TLS block (Variant II, EXPECTED)**: `[template filesz][zero-fill to
  memSize][pad to align][Tcb]`, thread pointer = Tcb, TLS data at
  `tp - roundUp(memSize, align) + offset`. Fixture-verified
  (`loader::BuildTlsBlock`); real-eboot smoke is the remaining
  verification (P2.2).
- Host FS base: WRFSBASE (Windows 11 + FSGSBASE CPU) or
  `arch_prctl(ARCH_SET_FS)` (Linux) -> `src/host/tp.h`. When the host
  lacks the capability the bootstrap fails loudly, never silently
  (ADR-006).

## HLE structs (Phase 2, pinned as they land)

- `SceKernelTimeval` (sceKernelGettimeofday): FreeBSD `struct timeval` on
  amd64 -> `int64 tv_sec; int64 tv_usec` (16 bytes). **EXPECTED** ->
  OpenOrbis declares it as `typedef struct timeval`; verify against a
  caller's field accesses in the target before Phase 2 exit.
- Kernel error codes: `0x80020000 | POSIX errno` (source: OpenOrbis
  `orbis/_types/errors.h`, GPL-3.0). Single source of truth:
  `src/hle/kernel_errors.h` (EINVAL 0x80020016, ETIMEDOUT 0x8002003C).
- **GNM stage register structs (session 34 census - `src/hle/libgnm_shblob.{h,cpp}`):**
  all 7 shader-stage register-state blobs the game's SET_*/UPDATE_*
  emitter family passes to libSceGnmDriver stubs (address fields are
  `(pgm_hi << 32 | pgm_lo) << 8`, 256-byte aligned -
  `GNM_ALIGNMENT_SHADER_BYTES`). Source of layout truth:
  opengnm (`ps4-opengnm.github.io`) `Gnm*StageRegisters`, matching its
  `_Static_assert(sizeof(...))` sizes. **VERIFIED LIVE** = decoded
  against real tape-captured blobs this game's boot actually passes
  (session 33, byte-region exact against DMS object addresses);
  **REFERENCE** = pinned from the published Gnm reference, and
  confirmed this same session (transient log, 25s real boot, reverted
  before commit) to have ZERO live hits - this game's splash-only
  boot never nominally hits these stages yet.

  | Stage | Struct | Size | Fields (beyond `pgm_lo`/`pgm_hi`/`rsrc1`/`rsrc2` prefix) | Status |
  |---|---|---|---|---|
  | VS | `GnmVsStageRegisters` | 7 dwords | `vsout_config`, `pos_format`, `vs_out_ctl` | **VERIFIED LIVE** |
  | PS | `GnmPsStageRegisters` | 12 dwords | `z_format`, `col_format`, `ps_in_ena`, `ps_in_addr`, `ps_in_control`, `baryc_cntl`, 2 Reserved | **VERIFIED LIVE** |
  | ES | `GnmEsStageRegisters` | 4 dwords | (prefix only) | **REFERENCE** |
  | HS | `GnmHsStageRegisters` | 7 dwords | `vgttfparam`, `max_tess_level`, `min_tess_level` | **REFERENCE** |
  | LS | `GnmLsStageRegisters` | 4 dwords | (prefix only) | **REFERENCE** |
  | CS | `GnmCsStageRegisters` | 7 dwords | `num_thread_x`, `num_thread_y`, `num_thread_z` | **REFERENCE** |

  GS (`GnmGsStageRegisters`, 7 dwords) is NOT listed above because
  this game's emitter family does not register a `sceGnmSetGsShader`
  stub at all (no gap to fill - geometry-stage calls aren't routed
  through this call site, matching the actual NID set installed in
  `libgnm_state`).

## Audio (Phase 4)

ATRAC9 codec (PS4/Vita standard). Open-source decoders exist (Vita homebrew
heritage; FFmpeg has an ATRAC9 decoder). Verify which variant the game uses
from its audio headers when the dump arrives.

## GPU (Phase 3 -> see shadPS4 sources, GPL)

- PM4 packet streams: DCB (draw), CCB (constant/state), ACB (async compute),
  doorbell (`sceGnmDingDong`) submission.
- Known generic-stack failure points to watch: depth format promotion
  (R8G8B8A8-as-depth), BC-block views on 1D images, image metadata
  (HTILE/CMASK/DBUF). Second Son hits all of these in shadPS4 today.

## Real eboot memory map and PHDR facts (VERIFIED, CUSA00575 v1.04 eboot)

Captured by `flboot` (prints the PHDR table) and pinned by the smoke.

PHDR table (index, type, file offset, vaddr, filesz, memsz):

    [0]  1          0x004000  0x000000  0xdba370  0xdba370   PT_LOAD RX code
    [1]  0x61000010 0xdc0000  0xdbc000  0x0dc268  0x00e0000  SCE reloc/GOT
    [2]  1          0xea0000  0xe9c000  0x06e9e0  0x7399d4f  PT_LOAD RW data+bss
    [3]  0x61000001 0xea0000  0xe9c000  0x000048  0x0000048  SCE procparam
    [4]  2          0x1157338 0x000000  0x000a40  0x0000a40  PT_DYNAMIC (nested in dynlibdata)
    [5]  3          0x004000  0x000000  0x000015  0x0000015  PT_INTERP
    [6]  7          0xea0060  0xe9c060  0x000004  0x0000030  PT_TLS
    [7]  0x6474e550 0xd6319c  0xd5f19c  0x05b1d4  0x05b1d4   GNU_EH_FRAME
    [8]  0x61000000 0xf0e9e0  0x000000  0x249398  0x0       SCE_DYNLIBDATA
    [9]  0x70000000 0x1157d80 0x000000  0x000034  0x0       SCE comment
    [10] 0x70000001 0x1157db4 0x000000  0x000551  0x0       SCE comment

Rules derived (each crash-coupled to a flboot failure, then fixed):

- **PHDR 0x61000010 (SCE reloc/GOT) carries guest memory** and must be
  mapped (writable). The import slots live there (observed slot 0xe972a8).
  Mapping only PT_LOADs left every slot in it unmappable.
- **PT_TLS has no SELF chain piece of its own**: its template bytes are
  sliced from the containing PT_LOAD's data (delta of p_offsets). TLS:
  filesz 4, memsz 0x30, at vaddr 0xe9c060.
- **SELF chain ids repeat**: signed metadata blobs share ids with data
  pieces (id 1 matches a 28KB blob and the 890KB data piece). The data
  piece is the one whose fileSize == the PHDR's p_filesz.
- **Windows MEM_COMMIT must lie within one reserved region** (winerr=487
  otherwise): our 64KB granule reservations commit one granule at a time.
- Entry point 0x6ffd70 executes natively; the first trapped imports carry
  a call shaped like `catchReturnFromMain(&EntryParams, entry)` -> the
  libc init path's ABI confirmed by call-site evidence.

## Version pinning

One release + one region + base + latest update. The pin (file hashes of
eboot.bin + key data files) is recorded here once the dump is fingerprinted.

## Base-game asset inventory (VERIFIED, session 15)

Decrypted base-pkg outer PFS (same EKPFS chain as the update; probe MATCH
newCrypt=0) -> inner PFS walked with `flpkg pfs ls` (645 files, 14 dirs).
Structural facts only (Hard Rule 1: names beyond the boot-relevant ones are
not recorded here).

| Kind | Count | Magic | Meaning |
|---|---|---|---|
| `*.xpps` | 534 | `4b434150` "KCAP" | Sucker Punch engine asset packages (art/cache) |
| `*.bsf` | 55 | `00000001` | **H.264 Annex-B elementary stream** (x264-encoded) |
| `*.psarc` | 10 | `50534152` "PSAR" | standard PSARC archives (music, localization) |
| `*.prx`/`*.sprx` | 4 | `4f153d1d` | SELF modules (see below) |
| `*.png`, misc | rest | `89504e47` etc. | icons (sce_sys/keymap_rp), playgo.pgm ("DMGP"), sce_discmap.plt ("PLT "), sce_sys/keystone ("keys"), load_menu_catalog.log |

Tree roots: `art/cache` (KCAP packages + psarc), `art/movies/{cutscene,tv,ui}`
(all video), `art/ui/vshell`, `sce_module`, `sce_sys`.

**KCAP (`.xpps`) layout** - decoded from `all_shaders.xpps` in session 25
(the game's own read access pattern confirmed the header fields) and
re-pinned byte-exact in session 28d across BOTH cache builds - the base
game's and the v1.04 update's replacement:

| Offset | Size | Field | base / v1.04 |
|---|---|---|---|
| 0x00 | 4 | magic `KCAP` | `4b434150` |
| 0x04 | 4 | version | 13.12 (0x0d / 0x0c) in both |
| 0x18 | 4 | header size | 152 |
| 0x1c | 4 | index size | 1552 / 1736 |
| 0x28 | 4 | data offset | 1704 / 1888 (header + index) |
| 0x2c | 4 | data size | 547,792 / 673,560 |
| 0x1a8 | 4 | chunk count | 103 / 114 |
| 0x1b8 / 0x1e0 | - | chunk TOC | count x 12 B: `{size u32, cumoff u32, type u32}` |

TOC `cumoff` is relative to the data offset and chunks are contiguous
(`size[i] + cumoff[i] == cumoff[i+1]`, verified for every entry of both
builds). Type classes: `0xb0010` = the kind-12 resource table the engine
registers into its runtime registry (67 base / 72 v1.04); `0xc0010` =
key-bearing payload object (30 / 36); single `0x30010`, `0x60010`,
`0x100010`, `0x120100` blocks; and `0x160100` (base) / `0x140100`
(v1.04) big pages.

Each chunk's data block carries a 24 B record `{key u64, h2 u64,
count u64}` at block+0x28 (base record starts: 0x6d0, 0x2980, ...).
**Chunk keys are hash101 of FX names** - a djb2 variant `h = h*101 + c`
over CASE-FOLDED (lowercased) name bytes, 64-bit (verified:
hash101("copy_texture_ramp") = 0x27e19c68a977125e with h2 0x2cd70eb6;
hash101("clear") = 0x26cbd7dc3; hash101("decompress") = 0xfd1ebec609833b61).
The engine registers every kind-12 chunk into its resource registry under
its key; the registry bucket hash is hi32 ^ lo32 of the key.

**Version discipline (session 28d, E29):** the v1.04 update REPLACES
this file - 16 chunk keys exist only in the v1.04 build, including
`0x68a09bd572ba7bab` (record at file 0x33308), whose absence from the
base copy crashed the container gate in session 28c. The game reads the
v1.04 file in exactly 9 fios2 preads (152 B header, 1736 B index, then
payloads); the base build's pattern is 8 preads (152 B header, 1552 B
index, then payloads). Serving the base copy to the v1.04 eboot is a
silent version mismatch - see the layering rule under Tooling.

**The boot video uses a raw H.264 Annex-B stream:**
`art/movies/cutscene/splash_america.bsf` (22.6 MB) has no wrapper; it begins
`00 00 00 01 06` (Annex-B start code + SEI NAL), and the SEI carries the x264
encoder string. The engine's libSceVideodec path decodes it, and G5's engine
movie draws render through the GCN-to-SPIR-V/Vulkan path. `fl::media` bridge remains available; it is OPT-IN since G12-525
(`--host-splash` or `FL_HOST_SPLASH=1`) so default boots are engine-only.
Do not conflate the host bridge with current engine-driven video.

**`sce_module/libSceFios2.prx` (375 KB, SELF) ships in the game tree** - the
vendor's own Fios2 implementation is available as P2.7 evidence (strings/
layouts may pin ABI details the trap call sites leave ambiguous; inspect
only, never commit). `sce_module/libc.prx` likewise.

### GNM image resource descriptor (T#)

The eight-word descriptor carries its 38-bit base in 256-byte units
across word 0 and the low six bits of word 1. Word 1 also carries the
data and number formats. The image type, channel selectors, mip range
and tile mode are in word 3. Width and height in word 2 and depth and
pitch in word 4 are encoded minus one.

The movie draw supplies an inline descriptor at PS user-data slot 0.
Its base and extent must match a surface registered by the video
decoder before the movie pipeline reads it.

#### Observed BC image formats

The G7 atlas descriptors recorded in PROGRESS.md identify data format 35
as BC1 at 1x1 and data format 37 as BC3 at 128x32; both use number
format 0 (UNORM) and tile mode 13. These format names agree with AMD's
GCN3 ISA Table 8.17. The helper supports only those observed data and
number format pairs: BC1 uses 8 bytes per 4x4 block and BC3 uses 16.

The linear-layout helper rounds each logical dimension up to a block count
and multiplies by depth and bytes per block with overflow checks.
Dimensions from 1 through 4 therefore occupy one block on that axis.
This is a logical linear payload size only; it does not predict tiled
allocation size, tile padding, or provide detiling.

#### G12 atlas descriptor (observed; storage not validated)

The G12 atlas reader's T# descriptor is 480x270, pitch 512, data/number
format 12/7, tile mode 14, mip 0, at base `17eaf0000`. Format 12/7 is an
8-byte RGBA16F texel pair. PS4-specific OpenGNM/shadPS4 references derive
mode 14 as Thin2DThin with P8, 16 banks, aspect 2, 128x64 macro tiles, and
a 64-byte tile split. The padded 512x320 extent is 1,310,720 bytes; a
linear 480x270 payload is 1,036,800 bytes. This is a source-derived layout,
not a verified guest storage map. The bounded live span was readable but
entirely zero, and the same-frame producers are skipped as unknown shader
routes. Do not use this zero span to validate a detiler or treat format
support alone as a rendering fix; see PROGRESS.md G12-43..66.

#### Scalar memory operands

Sea Islands SMRD encodes the first base SGPR as a pair index.
The eight-bit offset is a dword offset in immediate mode. In
register mode it names the SGPR holding a byte offset, or selects
a following word when the literal marker is present.

GCN inline integer operand codes 193 through 208 represent -1 through
-16. Integer operations use the corresponding two's-complement bits;
floating operations convert the signed value before forming a float.
