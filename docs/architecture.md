# architecture.md -> Runtime Architecture

## The one-paragraph model

The game's decrypted `eboot.bin` is x86-64 code for the PS4's Orbis OS. We
load it as a native process: `elf` parses the container, `mem` maps its
segments into an address space, `nids` resolves its imported Orbis library
functions to our stubs, and the entry point is called. From then on the game
runs natively - every call into a Sony library lands in an `hle` stub, every
GPU submission lands in `gnm` (translated to Vulkan), every shader blob goes
through `shaders` (GCN->SPIR-V). No instruction is ever emulated.

## Components

| Component | Responsibility | Depends on |
|---|---|---|
| `base` | logging (`FL_LOG`), `FL_SYSV_ABI` macro | - |
| `crypto` | SHA-1/256, AES-XTS/CBC, RSA private (BCrypt); fake keysets (ADR-007) | - |
| `pkg` | PKG container, EKPFS key recovery, blob sources | `crypto` |
| `pfs` | PFS/PFSC volumes, extraction, inode/dirent decoding, layered game tree (update over base) | `crypto` |
| `elf` | SELF/ELF64 parsing: headers, segments, sections, entry, dynlib imports, NID derivation | - |
| `mem` | address space: commit RWX pages, translate vaddr->host ptr; direct memory | - |
| `nids` | import registry (module, lib, NID)->stub; trap map (ADR-006); guest-call TP shim (ADR-013); JSON worklist | `base`,`host` |
| `host` | thread-pointer (fsbase) discipline: set/get, per-thread self-heal (ADR-013); crash-report guard (one report per thread, never re-entrant); the ADR-017 `PresentFrame(bgra, w, h)` seam (Win32 + StretchDIBits on a UI thread; headless test seam) | - |
| `loader` | bring-up: parse->map->resolve->patch GOT->entry; TLS template (Variant II), SCE relocs | `elf`,`mem`,`nids` |
| `gpu`  | the GNM GPU side (Phase 3, goal ladder G1+): `ICommandSink` (the seam the instant-GPU and the future Vulkan executor share), `Pm4DecodeBuffer` (the PM4 stream decoder; measured alignment law: type-3 payload = count+1), `Pm4Recorder` (test-visible), the live stream recorder wired at every instant-GPU walk entry (L145), the Vulkan presentation stack behind the ADR-017 seam - runtime-loaded (three-tier function resolution), device/swapchain/staging/present, GDI fallback (L146, ADR-021) - AND (G5, L158-L162) the real draw path: `DrawExecutor` executes the engine's own DRAW_INDEX_AUTO packets, `VulkanDrawRenderer` translates the movie pair GCN->SPIR-V on demand (shader cache keyed on hash+layout), builds pipelines/SPIR-V 1.0 modules, and records per-frame render passes - its first in-process pipeline compile is gated behind the disposable canary child `flboot --g5canary` (ADR-023) - AND (G7/investigation 11, arc closed 2026-12-10) the chain renderer: every title pass routes by PS program (`chain_route.{h,cpp}`, fail-closed on unparseable descriptors) through per-program user-data interfaces - video-present 16da94400 (YUV->RGB), buffer-fill 16da9f100, composite 16da92000 (samples prior chain targets; layout-tracked TRANSFER_SRC/SHADER_READ_ONLY), atlas 16da98f00 (BC1/BC3 via vulkan_draw_chain_atlas.cpp into extent-keyed scratch pages) - the executor half lives in libgnm_chain_exec.cpp and the last display pass is copied into the flip buffer; pipeline cache identity is the full (vs, ps, kind, topology) tuple (draw_topology.h); GCN base
  registers hold addresses in 256-byte pages - addr>>8 (ADR-022) |
  `hle`,`host` |
| `hle` | Orbis libraries: libc, libkernel (threads/sync/memory/time), fios2 (async completions ADR-014 rev + archive-mount stubs), video out, pad, audio out (init/open contracts), libSceNet (errno-loc), GNM (the G5 draw path executes the engine's own real DRAW_INDEX_AUTO packets through the frame executor and the gpu draw renderer (L158); the instant-GPU counter-executes the untranslatable residue) at
  queue-kick AND at submit over the frame command buffers (ADR-019),
  submit-and-flip -> the ADR-017 seam (the movie display path = the
  FLIP of the registered 1920x1080 BGRA buffers, tile-mode attribute,
  L147/ADR-022); zero-trap HLE surface - the
  13-member state-emitter family carries call-site-pinned contracts,
  E76-E78); libSceVideodec movie-decoder pump (six contracts over `fl::media`; THE ENGINE DRIVES ITS OWN CHAIN END-TO-END ON REAL DATA (ADR-020 asterisk retired, L139-L142): movie request -> content chain (node+0x38 = the raw .bsf bytes) -> read pump -> NAL scanner -> sub-queue -> decode kicks -> sceVideodecDecode decoding real H.264 (367 AU feeds, g199); the gates that fell: the GPU-fence contract (the instant-GPU executes the queue's management ring and satisfies the fence waits, L133/L137/L138), the content-base semantics (L139), the guest-layout trilogy (L141: direct maps below 4 GiB for the engine's u32 buffer fields - kDirectMapBase=0x80000000, the tp_shim TEB swap = the HLE-TLS contract, the boot-time .bsf preload), and the measured AuInfo layout (tag@+0, ptr@+8, size@+0x10 - the L144 correction of the L142 tag-read that truncated every slice)) | `nids`,`mem`,`host` |
| `media` | video seam: `VideoDecoder` (Annex-B in -> I420 frames out, EOS flush per E74), I420->BGRA, `SplashPlayer` (retries / black / error policy); vendored LGPL ffmpeg backend behind `FL_HAVE_FFMPEG` | `base` |
| `gnm` | PM4 command processing -> Vulkan (phase 3) | `mem` |
| `shaders` | GCN ISA -> SPIR-V (phase 3) | - |
| `game` | engine-specific hooks/fixes (phase 4-5) | `hle`,`gnm` |
| `tools` | `flinspect`, `flpkg`, `flboot` (bring-up + crash forensics), dev helpers | all |

## Key data flows

**Startup:** `eboot.bin` -> SELF unwrap -> ParseElf64 ->
AddressSpace.Commit(segments) -> copy file bytes, zero memSize>fileSize
tails -> resolve DT_SCE_SYMENT imports via Registry (real stubs + trap
map) -> apply DT_SCE_RELA relocs -> build per-thread TLS (Variant II) ->
call entry under the guest-call TP shim (ADR-013).

**Unresolved import:** Resolve() returns null -> Worklist.Record(key, rip) ->
JSON written for the dev; unimplemented imports land in the trap map and
record loudly (ADR-006).

**Fios2 completions (ADR-014 revision):** guest submit -> the op completes
at submit (data copied) -> Fios2FireCallback ENQUEUES the completion -> the
runtime worker thread (the real fios2 worker's role) delivers it via
Fios2PumpCompletions(). Tests pump explicitly (deterministic). This preserves
the engine's per-tick state-machine interleaving - the synchronous variant
collapsed the workload chain and skipped a required engine phase (PROGRESS.md
session 26).

**Pump doctrine (sessions 41-42, ADR-025):** guest code may run only on guest
threads, so completions pump from the frame-gated tick probe (primary) plus a
non-blocking HLE-entry backup, and from the fios2 worker's host park wake when
the frame loop is parked; every pump entry shares one process-global
non-blocking guard, and nothing may pump from inside a wait path (a pump from
CondWait before the mutex release deadlocked the movie registry guard against
the worker mutex - PROGRESS.md G7-29/30; the pump was removed from CondWait).

**GPU (phase 3):** game calls `sceGnm*` -> our GNM driver emits/consumes PM4
packets -> command processor interprets (DCB draw / CCB state / ACB compute)
-> Vulkan calls (runtime-loaded loader; the measured runtime is
1.4-class); GCN shader binaries -> SPIR-V on first sight (cached).
The PM4 draw planner snapshots VS and PS program addresses and shader
user data for auto-indexed, indexed, and indirect draws. It records
indexed buffer addresses and resolves indirect argument offsets against
the active `SET_BASE` packet. The movie Vulkan path consumes auto-indexed
plans from live decoder surfaces (the G7 lesson: restrict movie rendering
to decoder-owned I420 surfaces - the engine sampled a command-buffer-range
address as its input after decoder teardown and produced the green static).
The GNM state emitters emit the real VS/PS register packets into the stream
(the TDD'd replacement of the NOP-filled slots that left plans without
shader addresses, PROGRESS.md G7-34/35).
The G5 movie draw renders into the registered flip buffer. The Vulkan
presenter fits that BGRA frame to the current swapchain extent while
preserving its aspect ratio.
The draw renderer prefers host-cached coherent memory for the CPU
readback and falls back to another compatible coherent type.

## Invariants

- The game's guest vaddrs are preserved within segments (rip-relative code
  must see consistent layout - see `loader` tests executing fixture code).
- No stub returns fabricated success (ADR-006).
- `nids::Registry::Resolve` never falls back to a default handler.
- Everything unit-testable without game data (ADR-005).
- Guest-call entries re-establish the thread pointer (ADR-013); a faulting
  thread heals to its OWN recorded TCB, never a global boot TCB.

#### Pixel shader resource slots

Pixel shader translation accepts explicit Vulkan bindings indexed by
the first SGPR of each image or sampler group. The layout is part of
the shader cache key. The movie path uses the default single image
and sampler. The title chain supplies per-program resource maps
(chain_route + the pipeline-keyed PS interfaces in vulkan_draw_pipe)
and binds the corresponding Vulkan views; unparseable descriptors
fail closed (a pass is skipped loudly, never guessed).

The live shader reader is bounded by the OrbShdr header search.
The shader cache distinguishes stages and hashes complete decoded
instructions and separately consumed literals.

The PS translator can also declare R32_UINT uniform texel buffers
for immediate scalar buffer loads. Callers provide the binding
for the V# SGPR group. The draw plan stores CB0 layout registers
and exact dimensions from the GNM extent hint when present.
