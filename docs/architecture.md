# architecture.md — Runtime Architecture

## The one-paragraph model

The game's decrypted `eboot.bin` is x86-64 code for the PS4's Orbis OS. We
load it as a native process: `elf` parses the container, `mem` maps its
segments into an address space, `nids` resolves its imported Orbis library
functions to our stubs, and the entry point is called. From then on the game
runs natively — every call into a Sony library lands in an `hle` stub, every
GPU submission lands in `gnm` (translated to Vulkan), every shader blob goes
through `shaders` (GCN→SPIR-V). No instruction is ever emulated.

## Components

| Component | Responsibility | Depends on |
|---|---|---|
| `base` | logging (`FL_LOG`), `FL_SYSV_ABI` macro | — |
| `elf` | SELF/ELF64 parsing: headers, segments, sections, entry | — |
| `mem` | address space: commit RWX pages, translate vaddr→host ptr | — |
| `nids` | import registry (module, lib, NID)→stub; JSON worklist | `base` |
| `loader` | bring-up: parse→map→resolve→patch GOT→entry | `elf`,`mem`,`nids` |
| `hle` | Orbis library implementations (stub framework seeded) | `nids`,`mem` |
| `gnm` | PM4 command processing → Vulkan (phase 3) | `mem` |
| `shaders` | GCN ISA → SPIR-V (phase 3) | — |
| `game` | engine-specific hooks/fixes (phase 4–5) | `hle`,`gnm` |
| `tools` | `flinspect`, `framediff`, extraction helpers | `elf` |

## Key data flows

**Startup:** `eboot.bin` → ParseElf64 → AddressSpace.Commit(segments) →
copy file bytes, zero memSize>fileSize tails → resolve `.flimports` records
via Registry → write stub addresses into `.flgot` slots → call entry.

**Unresolved import:** Resolve() returns null → Worklist.Record(key, rip) →
JSON written for the dev; fatal if the game needs the result (ADR-006).

**GPU (phase 3):** game calls `sceGnm*` → our GNM driver emits/consumes PM4
packets → command processor interprets (DCB draw / CCB state / ACB compute)
→ Vulkan 1.3 calls; GCN shader binaries → SPIR-V on first sight (cached).

## Invariants

- The game's guest vaddrs are preserved within segments (rip-relative code
  must see consistent layout — see `loader` tests executing fixture code).
- No stub returns fabricated success (ADR-006).
- `nids::Registry::Resolve` never falls back to a default handler.
- Everything unit-testable without game data (ADR-005).
