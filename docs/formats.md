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
| PKG / FPKG | `7F 43 4E 54` ("\x7fCNT") | Expected | extraction tooling Phase 2 (`flpkg`, planned) |
| ISO 9660 | `CD 00 1` at 0x8001 | Verified (standard) | extraction tooling Phase 2 |
| PFS (inside PKG) | superblock magic TBD | Unverified | verify when first pkg is unpacked |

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
