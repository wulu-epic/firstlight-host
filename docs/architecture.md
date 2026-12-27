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
| `gpu`  | the GNM GPU side (Phase 3): `ICommandSink`, PM4 decode/record, Vulkan presentation and GDI fallback; `DrawExecutor` executes observed draw packets and `VulkanDrawRenderer` translates/renders the movie pair (cache keyed on shader/layout; first in-process compile gated by canary, ADR-023). The title-chain router recognizes the measured PS identities (video-present, buffer-fill, composite, hdr-composite, produce, atlas, menu-producer) with per-program user-data interfaces. The menu-producer #11 routes and executes (G12-190..198): its shader translates through structured control flow, and its loop structure was the live device-loss trigger - the body-once peel (`FL_G11_PEEL=1`) keeps the pass alive while the loop's correct lowering stays open. The display route is measured working end to end (G12-202): the composite draws into the registered buffer the flip presents, and the chain readback lands in the flip buffer - **the presented frames are nonetheless opaque black; the main menu is not visible on screen** (the content feeding the route is zero/black, G12-199/205). The movie quad joins the chain as a routed pass (G12-206: the decoded I420 surface converts and uploads into a chain target via `ChainUploadTarget`, the composite renders it through the normal route). Producer plans #14/#22 remain `kUnknown` (scalar binding / packed-half gaps); the producer chain #9->#10 runs end to end (G12-140). The chain executor is `libgnm_chain_exec.cpp`; pipeline identity is (VS, PS, kind, topology); the VGPR allocation is pinned from the program's rsrc1 (G12-200, fail-closed). GCN base registers hold 256-byte-page addresses (addr>>8, ADR-022). See STATE.md / PROGRESS.md G12-50, G12-90..95, G12-140, G12-190..207. |
  `hle`,`host` |
| `hle` | Orbis libraries: libc, libkernel (threads/sync/memory/time), fios2 (async completions ADR-014 rev + the PSARC archive mounts, G12-214: the reader + /in_archive namespace + real entry bytes), video out, pad, audio out, libSceNet, and GNM. The fios2 completion worker runs as a real guest thread (own TLS block from the process template) and drives the engine-op pump while presents are stalled (ADR-025 amendment, G12-143..147); the frame gate tracks present attempts (`NotePresentTick`). The G5 path executes the engine's real `DRAW_INDEX_AUTO` packets through the frame executor and renderer (`PROGRESS.md`, "G5 draws are LIVE"); instant-GPU counter-executes the untranslatable residue at queue-kick and submit (ADR-019). Submit-and-flip presents the registered 1920x1080 BGRA buffers through ADR-017; see ADR-022 for the measured tile-mode attribute. The zero-trap state-emitter family has call-site-pinned contracts (E76-E78). libSceVideodec provides six contracts over `fl::media`; its engine-driven chain decodes real H.264 (367 AU feeds in the early-session census, g199; ADR-020, PROGRESS.md Investigation 6). The live title's splash video now decodes CONTINUOUSLY (348 frames,
G12-210 - the "~9 AUs then stall" reading was a log-cap artifact) and
renders through the chain; the loader freezes instead on the movie's
audio-track request registration (G12-213..215, the named blocker). Measured AuInfo layout: tag@+0, ptr@+8, size@+0x10, pts/dts@+0x18/+0x20, counter@+0x28. | `nids`,`mem`,`host` |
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
runtime worker thread (the real fios2 worker's role - now a real guest
thread with its own TLS block, G12-143) delivers it via
Fios2PumpCompletions(). Tests pump explicitly (deterministic). This preserves
the engine's per-tick state-machine interleaving - the synchronous variant
collapsed the workload chain and skipped a required engine phase (PROGRESS.md
session 26).

Archive mount and unmount use the same deferred completion contract. Each
guest mount handle retains its archive registration. Unmount releases that
handle and removes the registration once its last guest handle is gone,
unless the host also registered the archive for the lifetime of the mount
table. An invalid handle completes with an error through the same queue.

The title renderer admits a fill or generic UI draw only when its color slot
has a valid guest format. The generic UI path supports one color attachment.
Draws with an enabled second attachment require a program-specific route.
The display-writer route checks for a BGRA8 output because guest shader
addresses may also hold shaders for HDR outputs. Generic UI vertex shaders
bind the scalar buffer when their instructions use it.
Generic UI translation rejections leave the attachment untouched and let
later draws execute. The indexed title path matches the measured programs
by code hash and reads the atlas dimensions from the guest descriptor.
The direct glyph route expands the guest's quad vertices into triangles,
untile-copies the measured font and icon atlases, and uses the guest
pixel shader with its three sampled images and scalar buffers. It uses
`SPI_PS_INPUT_ADDR` to bind the measured fragment X/Y input registers.

**Pump doctrine (sessions 41-42, ADR-025 + the G12-143..147 amendment):**
guest code may run only on guest threads, so completions pump from the
frame-gated tick probe (primary) plus a non-blocking HLE-entry backup, and
from the fios2 worker (WorkerPumpTick) while PRESENTS are stalled (the
frame gate tracks present attempts via NotePresentTick, latched on the
first present); every pump entry shares one process-global
non-blocking guard, and nothing may pump from inside a wait path (a pump from
CondWait before the mutex release deadlocked the movie registry guard against
the worker mutex - PROGRESS.md G7-29/30; the pump was removed from CondWait).

**GPU (phase 3):** game calls `sceGnm*` -> our GNM driver emits/consumes PM4
packets -> command processor interprets (DCB draw / CCB state / ACB compute)
-> Vulkan calls (runtime-loaded loader; the measured runtime is
1.4-class); supported GCN shader binaries -> SPIR-V on first sight (cached).
The current translator covers the movie pair and observed chain programs,
not the G12 atlas producers. The captured #14 PS subset now translates, but
its runtime scalar-buffer mapping and source target are unverified; both bounded
runs stopped before its trace. All three producer plans still fail closed pending
runtime resource and interface validation.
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
instructions, separately consumed literals, and the selected guest color
export. The host pipeline identity includes VS, PS, kind, topology, and
the selected export.

The PS translator can also declare R32_UINT uniform texel buffers
for immediate scalar buffer loads. Callers provide the binding
for the V# SGPR group. The draw plan stores CB0 and CB1 layout registers,
the color target mask, and exact dimensions from the GNM extent hints.
The measured unblended fullscreen display writer runs its independent
R16 color1 export through the single-attachment draw path. The next
pass samples that live target through the point-sampled R16 route.
BGRA UI draws use the captured blend control in the pipeline identity.
When blending into a valid target, a compatible Vulkan load render pass
preserves its color contents. The R8 UI tile path samples a tightly
packed linear texture and populates the shader's indirect scalar buffers
from the two bounded guest descriptors.

`sceGnmSetCsShaderWithModifier` emits program, resource and local-size
register packets into its 25-dword command span. The compute diagnostics
associate direct dispatches with that state and sample live scalar
descriptor loads. The queue-kick probe captures work outside the flip
command stream, including the indirect quad's argument writer. With
`FL_G12_RUN_COMPUTE=1`, the queue walker can replay the three captured quad
producers in order using their guest shader words and descriptors. The
diagnostic executor stages each dispatch's stores until all its workgroups
finish and stops the sequence at the first unsupported instruction or
unavailable memory range.
The replay applies the captured GDS clear and counter readback in queue
order. The same wave executor can inspect the resulting guest vertex
shader exports. The renderer consumes those exports as triangle-list
vertices and binds the guest pixel shader's draw-time image and buffer
descriptors. The recorded 64×64 boot atlas remains keyed by guest page
for the later quad sample. `FL_G12_RUN_COMPUTE=2` enables the experimental
replay of later measured batches as queue extents advance.

The same opt-in path handles the measured indexed UI artwork draw. It
reads the real 16-bit indices, runs its guest fetch and vertex shaders,
and uploads the BC3 texture with its 8×8 block tile order restored to
linear layout. The draw blends into the live display target before the
existing final composite and flip.

The Windows game window maps Enter to Cross, Escape to Circle, and the
arrow keys to the D-pad. The guest pad combines those key states with its
pad data and clears the keyboard state when the window loses focus.
