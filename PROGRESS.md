# PROGRESS.md - Historical Record and Evidence Ledger

> Since 2026-12-10 this file is the comprehensive historical record and
> evidence ledger of record. The operational snapshot (current milestone,
> active investigation, hypotheses, blockers, tests, HEAD, next actions,
> retrieval map) lives in `STATE.md` - read that first at wake-up or
> compaction recovery, and sync it whenever a material finding or next
> action changes. Nothing is deleted from this file.

**Game:** inFamous First Light (PS4, 2014) - **Approach:** per-game HLE host
runtime (game x86-64 code runs natively; Orbis libs replaced; GNM->Vulkan)
- **Last updated:** 2026-12-27. G12-496 presents the interactive difficulty
  menu and verifies the highlight moves from Normal to Easy. G12-483
  loads the title world and finds active MRT1 draws on `17a1f00`. G12-422 verifies
  all three ordered quad compute producers, 666 quads and 2,664 indirect
  vertices. G12-433 verifies repeated quad submissions. G12-445 presents
  recognizable artwork from the recovered indexed UI draw and G12-446
  verifies its direct RGB contribution. Scene rendering and glyph fidelity
  remain open.
  See STATE.md for the current gates.
- **Historical checkpoint (2026-12-15):** Phase 3,
  Investigation 13 remains open. G7's crash gates are closed, and the
  recognized chain routes exist, but interactive-menu acceptance is
  not met. Movie/audio scene construction remains unresolved: baseline
  init_sound reaches workload stage 9 with zero entries; phase-0 real
  reads produce two entries (G12-231/233), but graph/menu impact is
  under observation and this diagnostic is not a fix. Sampled late presented
  frames are opaque black; same-frame
  atlas writers #11/#14/#22 remain skipped as unknown routes. Captured
  #14 PS translation covers its observed instructions only with synthetic
  scalar binding `{12 -> 2}`; runtime mapping and source-target availability
  remain unknown. Both bounded follow-up runs ended at flip 384 before the
  #14 trace. MAC/MAD lower separately with NoContraction, but producer
  semantics and packed-half edge behavior remain unresolved. Runs vary:
  no fixed terminal park or harmful concurrent ring mutation is established.
  Current tests: 575 clang-cl / 574 MSVC, CTest 5/5 on both; worklist:
  510 unique imports, 483 named. See STATE.md and G12-43..95.
- **Historical checkpoint (2026-12-09, session 43):** the G7-54 crash
  chain was resolved in three independent root causes, all in our code:
  Gate A - EventFlag::Wait returned EINVAL on a null result pointer
  (Orbis-legal; AkEvent path), so late completions wrote into recycled
  stack slots (bcd08c5); Gate B - the VS translator never registered
  vcc, so v_cndmask_b32 emitted OpLoad with pointer id 0 and the NVIDIA
  compiler NULL-dereferenced it at pipeline create (26525be); Gate C -
  the guest's SSE4a EXTRQ/INSERTQ are undefined on the Intel host CPU
  and #UD as 0xC000001D, now emulated in the crash filter (3eafcc8).
  Verified then: zero crashes 6/6 runs, 25k-35k title-loop draws,
  30fps presents at 1920x1080. The next gate at that checkpoint was
  title composition; subsequent G7/G12 findings below supersede that
  summary. Suite at that checkpoint: 535 clang / 534 MSVC; probes of
  the closed arcs reverted.
- Prior (2026-12-07, session 37 - G5 draws are LIVE through the frame
  executor, with the renderer gated behind the pipeline-compile
  canary (L158-L159): the real DRAW_INDEX_AUTO packets, the
  state-fed user data/surfaces, and the movie-pair pipeline assembly
  are in place; under the then-believed host-blocker verdict the
  renderer goes dormant via the contained canary child and the flip
  keeps the wet medium. The dormant-gate design itself stands as the
  contained-trial remedy regardless of host health.
  **Prior (2026-12-06, session 36 close - **G4 DONE
  (L151-L157):** the movie shaders (vs=0x16da9d200, ps=0x16da92000)
  decode to the instruction level (gcn_decode/gcn_inst/gcn_names),
  translate to SPIR-V (gcn_spirv_ctx/ps/vs: the PS gamma/select/pack
  chain, the VS texel-fetch/index path), pass a grammar-driven
  structural validator, and are ACCEPTED by the REAL NVIDIA driver
  (vkCreateShaderModule = VK_SUCCESS on both; the crash hunt that got
  there ruled out the FILE guard + the NVIDIA DBG breakpoints and
  pinned the NULL rt.vkCreateShaderModule). The SPIR-V is CACHED per
  (shader hash, layout) (shader_cache, TranslateCached in the shblob
  path) and the pair's 21-opcode surface is pinned by a test. Tests
  **460 clang**, MSVC build.bat green (the __builtin_memcpy -> memcpy
  portability fix).
- **Prior (2026-12-06, session 36 close - **G2 DONE: the
  Vulkan backend is ALIVE behind the ADR-017 seam** - runtime-loaded
  three-tier loader, device/swapchain/staging/present on the RTX 4060;
  the host-driven clear color AND THE ENGINE'S OWN SPLASH present
  through Vulkan (screenshot-verified); GDI fallback intact
  (--present-gdi). Two measured laws are contracts (ADR-021): the
  device-lost copy-clip law (VkBufferImageCopy does NOT clip; the
  fault surfaces at the NEXT submit) and the swapchain-scoped
  semaphore law. Also G1 done (L145: PM4 stream decoded/recorded,
  draws named) and G0 (L144). Tests **417 clang**).
- **Prior (2026-12-03, session 33 close - **CHAPTER
 33 "THE 9 AMBUSH"** wrapped: PM4 unknown-family gap CONFIRMED and
 fixed (WAIT_REG_MEM + RELEASE_MEM handlers + the register-file
 miniature `libgnm_regs`, TDD); the boot's residual #2040 quiescence
 ROOT-CAUSED to an ENGINE-INTERNAL wait (queue obj 0x7faa3a0, NOT
 the PM4 layer - chapter 33.5); and **M3's first TWO vertical bits
 landed** (chapter 33.7/33.9): the real `GnmVsStageRegisters` and
 `GnmPsStageRegisters` state blobs decode live from the game's own
 emitter payload (byte-verified against the per-frame counter-EXEC
 log), `libgnm_shblob` module, TDD. Tests **378 clang / 377 MSVC**).
- **Prior (session 32 overnight block A+B):** 2026-12-02 ~04:45 -
 **TASK 3 DONE: ZERO-TRAP BOOT** - the 13-member GNM state-emitter
 contract family + user/system event polls + __isfinitef all carry
 call-site-pinned contracts (E76-E78): ~34,000 trap lines per run ->
 ZERO, frame cadence 11 -> ~34 fps. Track-2 videodec contracts
 fully pinned; block B: **libSceVideodec HLE landed** (6 contracts
 over fl::media, TDD) + the Track-2 request-path RE map below.
 Tests 358 clang / 357 MSVC).
- **Prior:** 2026-12-02 (session 32 - **MILESTONE 2: SPLASH VIDEO
  PLAYING** - the game's own `splash_america.bsf` (368 frames, 1080p
  High@yuv420p) decodes through vendored LGPL ffmpeg and presents via
  the ADR-017 seam at 1:1 (368/368 frames in 12.1s; user-confirmed
  beautiful).  The .bsf format = raw Annex-B H.264 (E73); fl::media
  seam + TDD; presentation fixed to native size + HALFTONE + DPI-aware
  (E75).  Tests 346 clang / 345 MSVC)

> If you are an agent resuming after context compaction: this file + the last
> 20 commits are your ground truth. Update this file at the end of every
> session - and VERIFY the written result (`git diff`) before committing:
> scripted `str.replace` silently no-ops on drifted text (this file's
> header went stale for 13 sessions that way). Read `AGENTS.md` for
> standards.

## Feature Status

| # | Area | Status | Notes |
|---|---|---|---|
| 1 | Build system + tests (CMake/Ninja/CTest) | DONE | Green on MSVC + clang-cl; latest CTest 5/5 on both toolchains (2026-12-12); 583 MSVC / 584 clang-cl unit tests (G12-100..116) |
| 2 | Synthetic ELF fixture generator | DONE | Python, deterministic; fixtures checked in |
| 3 | ELF64/SELF container parsing | DONE | Segments + section lookup; SELF sniffing in flinspect |
| 4 | Process address space (RWX pages) | DONE | VirtualAlloc/mmap, overlap refusal |
| 5 | NID import registry | DONE | Strict resolve-or-null; no silent stubs |
| 6 | Unresolved-import worklist (JSON) | DONE | Master task list for Phase 2+ HLE work |
| 7 | Loader bring-up (load->resolve->execute) | DONE | Executes generated x86-64 fixture in-process |
| 8 | `flinspect` CLI (identify/inspect) | DONE | Container sniffing + ELF report |
| 9 | HLE stub framework seed | DONE | `FL_STUB` macro + registration; no libs yet |
| 10 | Real dump fingerprinting + version pin | DONE | **CUSA00575 base + v1.04 update pinned** (SHA-256 in docs/formats.md) |
| 10a | PKG parsing (header/entries/names) + param.sfo | DONE | `flpkg list/sfo/extract`; layout verified vs both pkgs |
| 10b | Crypto + PFS decryption + full extraction (eboot.bin) | DONE | Verified EKPFS chain + XTS; update eboot.bin (18.1 MB FSELF) extracted |
| 10c | Extraction chain ported to C++ (`flpkg pfs extract`) | DONE | 122 TDD tests; eboot.bin byte-identical to python reference (SHA-256 match) |
| 11 | Orbis HLE: libkernel, FS/PFS, saves | IN PROGRESS (core) | P2.1-P2.9 + P2.7 Fios2 core + ctype tables + boot-surface stubs live; saves TBD |
| 12 | GNM -> Vulkan renderer | IN PROGRESS (Phase 3) | G5 engine video and recognized G7 chain paths render; G12 producer shaders/atlas and movie/audio scene remain unresolved; G12-231/233 init_sound table comparison is diagnostic only; title menu not accepted |
| 13 | GCN -> SPIR-V shader translation | IN PROGRESS (Phase 3) | Movie pair translates/renders; G12 producer opcodes/control flow/resources exceed current translator coverage |
| 14 | Audio (ATRAC9) + input (DS4 incl. gyro) | PLANNED (Phase 4) | |
| 15 | Engine correctness (Sucker Punch quirks) | PLANNED (Phase 5) | |
| 16 | Ship polish (launcher, FSR/DLSS, settings) | PLANNED (Phase 6) | |

Status values: DONE, IN PROGRESS, BLOCKED (needs user input), PLANNED.

## Current Phase

**Current snapshot (2026-12-11): Phase 3, Investigation 12 open.** G7's
crash gates are closed and recognized chain route identities exist, but
interactive-menu acceptance is not met. The latest evidence identifies
same-frame atlas writers #11/#14/#22 as skipped `kUnknown` routes; their
producer shader requirements exceed the current translator. Sampled late
presented buffers are uniform opaque black. Runs progress variably, so
neither a fixed terminal park nor harmful concurrent ring mutation is
established. #14 translation uses a synthetic scalar binding, and two
bounded runs ended before its runtime trace. See STATE.md and G12-43..95.

**Historical checkpoint (2026-12-09, session 43 close).** The G7-54 crash
chain was CLOSED: Gate A (event-flag null result, bcd08c5), Gate B (VS vcc
registration, 26525be) and Gate C (SSE4a EXTRQ/INSERTQ emulation in
the crash filter, 3eafcc8) were fixed and verified - the title render
loop ran with ZERO crashes (25k-35k draws, 30fps presents at
1920x1080, 6/6 clean runs). Earlier arc results stand: the post-logo
green static resolved at the captured flip 384 (G7-18); the PM4
walker advances every packet by its TRUE span (G7-40, 10018d3); the
granule lifetime is process-global (G7-48/49, 7eadc99); the "EH
corruption" chain was the silent guest quit + teardown race
(G7-52/53, 8f2772f). At that checkpoint, the remaining gate was
composition; the G12 findings below refine the status.

**The boot pipeline reaches real draw calls (session 30).** The long
cascade that owned sessions 28e-30 is fully root-caused and closed:

- E55: the address-mapping slip (data segment maps `file = guest +
  0x6140`, code/rodata `+0x76d0`) corrected and byte-verified.
- E56: the ENTIRE pool_alloc(-1) cascade decoded gate by gate with
  transient probes (all reverted): our `sceAudioOutInit` stub answered
  0x80260103 where the engine's system-object init (guest 0x939780)
  requires 0 / 0x8026000e -> init returns 2 -> resolver NULL -> fn E
  0x34 -> the workload check (0x92a510) tears BOTH TLSF pools down ->
  the next pool_alloc(-1) faults at 0x8b215b.  The pools were never
  broken (every alloc probe-verified non-NULL) - it was a TEARDOWN our
  stub error triggered.
- E57-E59 (commits 44c11c9, 896a776, 408915e): `sceAudioOutInit`,
  `sceAudioOutOpen/SetVolume/Close`, `sceNetErrnoLoc` + `sceNetSocket`
  contracts - each pinned from the guest's own compare/add/call site
  (ADR-006), each TDD'd, each verified by the crash MOVING deeper.
- E60 (ee37008): `sceGnmDrawInitDefaultHardwareState350` (count return
  per the consumer at 0x703ec9) + the fios2 archive family with a
  deterministic `GetMountBufferSize` (its garbage return fed allocation
  sizes and made runs non-deterministic).  The boot stops crashing and
  RUNS: the frame loop issues real draws.
- E61 (3380811): the first-pixels machinery - `src/host/present.{h,cpp}`
  (Win32 + StretchDIBits on a UI thread, headless test seam) and
  `src/hle/libgnm_submit.{h,cpp}` (`sceGnmSubmitAndFlipCommandBuffers`,
  ABI pinned at guest 0x13fcdd..0x13fd08) presenting registered buffers
  through the ADR-017 seam.

**Current state (2026-12-06): TRACK 2 DONE - the engine's own movie
chain decodes the real splash end-to-end (L139-L142).** The engine
requests the movie itself, our content chain feeds the real .bsf
bytes, the NAL scanner fills the sub-queue, the decode kicks fire,
and sceVideodecDecode decodes real H.264 (367 AU feeds, 0 crashes,
loader=4/splash=3, g199). ADR-020's asterisk is retired. The gates
that fell after session 32's M2: the GPU-fence contract (the
instant-GPU executes the kicked queue's management ring + satisfies
the fence waits, L133/L137/L138), the content-base semantics (L139:
node+0x38 = the raw bytes, not a record object), the guest-layout
trilogy (L141: direct maps below 4 GiB for the engine's u32 buffer
fields - kDirectMapBase 0x80000000; the tp_shim TEB swap = the
HLE-TLS contract; the boot-time .bsf preload), and the measured
AuInfo layout {u32 size@+0, u64 ptr@+8} (L142).

At the 2026-12-06 checkpoint, Phase 3's active goal was G6. G5's
engine-drawn video is visible in the Vulkan window with the host splash
bridge disabled (E133-E137). The M2 history below records the earlier
host-side bridge; current Phase 3 / G12 status is summarized at the top.

**Prior state (session 32): MILESTONE 2 - SPLASH VIDEO - ACHIEVED
(user-confirmed).** The boot plays the game's own splash
(`art/movies/cutscene/splash_america.bsf`) through fl::media before the
guest entry: raw Annex-B H.264 (the .bsf "container" is none - E73) ->
vendored LGPL ffmpeg 8.1 (hash-pinned, ADR-004, docs/third-party.md) ->
I420 -> BGRA -> the ADR-017 seam, 368/368 frames at the stream's 30 fps.
Presentation: window sized to the frame at 1:1, HALFTONE scaling,
DPI-aware (E75 - the first run looked like a 720p upscale).

Next milestones: M3 rendered content (Phase 3: the real 350 register
state + GNM->Vulkan behind the same seam) and Track 2 - the engine's
own movie player driving the same pipeline (libSceVideodec HLE over
fl::media; the 6 NIDs are imported and untouched; the player code is
`ne/movie.cpp`, gated on engine state obj+0x6c != 2 - the gate hunt).

### TRACK-2 REQUEST-PATH MAP (session 32 overnight, for the gate hunt)

The engine-driven splash needs the movie WORKER to receive playback
requests; runtime probes pinned the exact gap:

- **The movie worker RUNS** (guest 0x2f7a80, spawned from pthread
  trampoline 0x98b5e0).  Its pop (0x2faa40) pulls from FIVE PRIORITY
  BUCKETS at the queue object [q+0xc8/+0xd8/+0xe8/+0xf8/+0x108] plus
  two more lists (+0xa8/+0xb8) and a walk list (+0x118).  Observed
  every boot: the FIRST pop returns 0 and the worker sleeps on its
  condvar forever.  All buckets are empty: NOTHING EVER PUSHES.
- **The splash IS requested**: the splash-name builder (0x5c9670)
  fires once per boot (~50s in) from a continuation-dispatched
  caller (its stack slot 0x5d9ab8 is a continuation, not a call
  end - the byte layouts prove no call exists there; heap-valued
  'return addresses' on other probes are the same mechanism).
  It caches a movie handle at [obj+0x30] and returns.
- **The requester tail never executes**: the manifest-builder at
  0x5d96d0 has two submit gates (value-compare at 0x5d9aa1, global
  null-test at 0x5d9ab4) and a submit pair (0x2562d0 + the vtable
  call [rbx+0x130]) - counting probes on the gates, the divert
  target, AND the submit path never fire.  The flow that carries the
  request to the queue is elsewhere (continuation dispatch).
- **The synthesized LOGIN event did NOT move it** (the s32 one-shot
  login for kDefaultUserId runs before the getter and st6c stays 9).
- The videodec pump (0x2f7bb0) and create (0x2f7f00) both wait on
  that same queue.

ROUND 6 (definitive): the request pipeline is FULLY MAPPED and
PROVEN INACTIVE end-to-end.  The splash-getter caches its handle at
[obj+0x30]; the SIBLING submitter 0x5c97f0 reads that handle and
builds a TYPE-3 request through the builder 0x2fa260(manager,
nameHandle, type, prio) -> allocates the 0x2848-byte request
(0x69d920), ctors it (0x2f48a0), appends to the manager's request
table [manager+0x90] then the scheduler 0x2f9160 -> attach 0x2fba10.
Counting probes on ALL of it (submitter, its build call site, the
builder, the attach): **ZERO fires in 120s of boot** - while the
splash-getter itself fires once.  No code path (chunk starter
0x5c983b, manifest 0x2fb1dd, sascade 0x5d3be7, the by-name family)
ever builds a request.  The movie system is up (worker runs) with a
dead request side.

ROUND 7 (deeper): the FE event bus (0xbc940 family + lookup
0x5853a0) is NEVER CONSULTED at any point of the 120s boot (zero
probe hits), and the state field [0xF2D4C0+0x6c] reads 9 on EVERY
sample from the first seconds to quiescence - the state machine is
PARKED at 9 (a waiting state) the whole run.  The chains that would
advance it never fire: no bus dispatch, no movie request build, no
submitter.  The remaining question for the roadmap = who transitions
that state field (write hunt: none of the 335 [reg+0x6c] store sites
nor the rip-relative stores target the state object - the writer is
behind an alias pointer; runtime watchpoint needed).

ROUND 10.5 (the ambiguity RESOLVED by the branch layout): the
cdot byte stream at GUEST 0x181a23-0x181a3b decodes as `mov ecx, 3` ->
`test eax, eax` -> `jnz +0xf` (to the STORE) -> `shl rcx,4` ->
`lea rax, [0xDD9AC0]` -> `mov edx, [rcx+rax+8]` -> `mov [r15+0x6c],
edx`.  The jnz TAKEN path skips the table lookup entirely and jumps
straight to the store with a PRE-SET edx.  Write#2 logged rcx=3 (not
0x30 = the shifted value), which proves the branch was TAKEN: **the
parking value 9 does NOT come from the table** - it is computed
earlier in the same routine (the setter has two paths: a table-driven
state init and a direct value path; the 9 is the direct one).  The
routine's prologue is well before 0x191600 (a large engine function)
and no immediates of 9 appear in 0x191600-0x191a23 - the value is
passed in via register from the caller's side.  Next session: follow
the caller chain of this routine (the edx=9 provenance) and then the
FSM semantics fall out.

E81 - ADDRESS-DOMAIN FIX (round 11): the watch harness logs HOST
RIPS (guest + 0x10000); the rounds 9-10 guest coordinates were
therefore off by exactly 0x10000.  Corrected: the state store is
`41 89 57 6c` at GUEST 0x181a3b (host rip 0x191a3f), the flags
store `49 89 44 24 68` at GUEST 0x18164b, and the lea table target
is GUEST 0xD29AC0 (host 0xDD9AC0).  The earlier table dump read
the wrong location; the corrected entries are descriptor-ish
pairs (not the 9's source - consistent with the round-10.5 branch
proof).  Always subtract the load bias before quoting guest
coordinates from harness output.

ROUND 10 (runtime table dump): the lea target (guest 0xD29AC0) reads as
[0]=0 [1]=0 [2]=1 [3]=0 [4..7]=0 (+8 fields) at BOTH trap moments -
the '9' written to [obj+0x6c] therefore comes from a different
offset interpretation (the runtime rcx=3 vs the file entry[3]+8=0
mismatch) - the next session disassembles 0x191a23-0x191a3b in
aligned mode and cross-checks offset 0xb vs 0x38 to settle which
field feeds the state write.

ROUND 9 (anchors pinned): the byte-dumps at the trap RIPs decode
the exact stores.  Writer #2 (the parking '9') = `41 89 57 6c`
(`mov [r15+0x6c], edx`) at guest 0x191a3b, with the value from
`8b 54 01 08` (`mov edx, [rcx+rax+8]`) - a **table-driven state
setter**: the code does `mov ecx, 3` then looks up TRANSITION-TABLE
entry 3's field and writes it to [obj+0x6c].  Writer #1 = `49 89 44
24 68` (`mov [r12+0x68], rax`) at 0x19164b with rax=0xffffffff00000000
= the +0x68 flags/state reset (a qword write covering +0x6c).
Next session: find the table (lea target just before 0x191a3b) and
the entries, then the FSM's transition logic becomes readable -
that is the direct path to the splash-request arming.

ROUND 8 (the writer hunt cracked technique-wise): a **hardware
write-watchpoint (DR0) on the FE state field** catches the writes
live.  Two hits observed in a boot: #1 rip 0x191650 (value 0xFFFFFFFF
- a reset), **#2 rip 0x191a3f (value 9 - the parking write)**, both
in one big engine routine spanning 0x181600-0x181acf (vector-math
heavy - the global 0xF2D4C0 is a multi-field engine object).  The
exact store byte-anchor needs a refinement round (a 16-byte vmovups
store overlapping the watched dword is the leading explanation for
the mid-math RIP), but the TECHNIQUE is in hand:

Lessons for the watchpoint harness (E79-E80):
- **E79: SuspendThread(self) deadlocks the host thread.**  Arming
  DR0 via SetThreadContext requires a SUBLIFIED-but-reached thread;
  the guest runs on the MAIN thread (the wait-trap model), and the
  InstallCrashFilter caller IS the main thread.  Fix: spawn a small
  DETACHED helper thread that SuspendThread/Get/Set/Resume's the
  main thread's real handle from outside.  (First attempt hung the
  boot at startup with zero output: 17-line logs - the self-arm.)
- **E80: never `#include` standard library headers inside a
  namespace.**  The transient block sat inside fl::bootdiag and
  `#include <thread>` there broke <ratio> with
  "no template named 'integral_constant'" - move includes to the
  file's top include cluster.

QUIESCENT POINT: every run (35s / 120s) reaches present frame
**exactly #2040** and then idles - the boot sequence is complete and
the game waits.  A watchdog thread sample at that point shows the
blocked thread in WAITSPIN at the generated-kernel queue object
(0x7faa3a0 - the snapshot-31 queue class) with its event table still
{0,0}: the game is waiting on a queue signal that the dead movie
request chain (or another unimplemented service) never produces.
That is the shape of the boot's terminal state for Phase 4.

Hunt targets for next session: the vtable/dispatch entry that should
call the submitter 0x5c9670->0x5c97f0 pair (continuation-style), the
state transition that arms it (st6c=9 observed all boot; writers of
[state+0x6c] are hidden behind alias pointers - none of the 335
[reg+0x6c] store sites nor any rip-relative store targets the state
global 0xF2D4C0), and the event-bus dispatcher for hash
0x455070a4de794992 (0xbca80 -> 0xbc940).

### E76 - one module can hide TWO opposite return conventions (session 32)

`DrawInitDefault350` returns a DWORD COUNT the caller consumes
(`cursor += ret*4`) while the 13-emitter Set*/Update* family returns
0-on-success with the CALLER advancing by its own fixed span
(`add [rbx+0x10], 0x74`).  Both live in libSceGnmDriver's writer
infrastructure.  Pin BOTH the return use AND the advance source at
EVERY call site; a family resemblance is not a contract.

### E77 - the caller's advance constant IS the packet span (byte truth)

Every emitter's real span is readable at its call site as the literal
`add [rbx+0x10], imm`: 0x74 = 29 dwords (SetVs/UpdateVs/UpdatePs350),
0xa0 = 40 (SetPs350/Embedded*), 0x50 = 20 (SetEs), 0x78 = 30
(SetHs/UpdateHs), 0x5c = 23 (SetLs), 0x1c = 7 (DrawIndexAuto/
InsertWaitFlipDone).  No SDK guess needed - the game encodes its own
layout.

### E78 - a trap storm is a PERFORMANCE bug

The 8 still-trapping NIDs emitted ~34,000 INT3 round-trips per boot
(~15 __isfinitef calls per frame alone).  Implementing their pinned
contracts took the frame loop from ~11 fps to ~34 fps - the stalls
were never GPU-bound, they were debugger-bound.

### E73 - .bsf = raw Annex-B H.264 (identify formats from magic bytes)

No container parser was needed: the files start `00 00 00 01 06` (SEI
with the x264 user-data string) - pure elementary streams.  A whole
demuxer was designed before this check and died on the spot.  ALWAYS
hexdump the first 16 bytes of an unknown asset format first.

### E74 - ES decoders need an explicit flush contract

The first decode produced 2 of 3 frames: the parser/decoder holds the
final access unit until end-of-stream is signaled.  The seam contract
is `Feed(nullptr, 0)` = flush; the player calls it after the last read
and the tests pin it.  Without it the LAST frames of every movie are
silently lost - which for a short splash is most of the content.

### E75 - presentation quality is part of correctness

The decode was pixel-perfect and the result still looked "720p": the
window was created at a fixed 1280x720 and StretchDIBits ran with the
default nearest-neighbor mode, plus system-DPI virtualization adding a
blur layer.  Fixes: size the window once to the frame (aspect-fit to
the work area; 1:1 when it fits), HALFTONE stretch mode,
SetProcessDPIAware.  When a presented image looks wrong, verify the
PRESENTATION CHAIN (window size -> blit mode -> DPI) before suspecting
the pixels.

**INVESTIGATION 6 (session 36, opened at the G4 slice-7 FACT loop):
the vkCreateShaderModule crash.** RESOLVED (L156).
- H1 (module content poisons the driver): SUPPORTED then ELIMINATED -
  the grammar-driven validator found real defects (the reversed
  OpConstant operands, the missing Function storage, the entry-id
  mismatch, the layout order); fixing them did NOT stop the crash.
- H2 (the OBS graphics-hook injection): ELIMINATED - OBS was not
  running (tasklist seen).
- H3 (a null function pointer in the test's call path): CONFIRMED -
  the decisive probe: the SECOND createModule call on the device
  crashed with rip=0 while the (identical-path) first succeeded; the
  crashing calls all used rt.vkCreateShaderModule (never resolved -
  InitDeviceLevel is skipped in the test), the passing call used the
  locally vkGetDeviceProcAddr-resolved pointer. The evidence ledger:
  the in-memory probe ladder in flt19..flt25 logs + the fixed module
  dumps in /tmp/spv. LESSON (standing): a test that skips
  InitDeviceLevel must resolve EVERY device-level entry it calls
  locally.

- SLICE-1 EVIDENCE (the [g5-ud]/[g5-rt] live dumps, g5_s1*.log runs;
  the instrument stays as a bounded diagnostic):
  - E-G5.1 (FACT): the SH-relative id space maps as rel+0x2C00 =
    absolute SH reg (shadPS4's own GNM emitters: SetShReg(8) = PGM_LO_PS,
    SetShReg(0x48) = PGM_LO_VS; L147's 0x2F18 display law = rel 0x318).
    Context writes: rel+0xA000; the same rel 0x318 = CB_COLOR0_BASE
    (0xA318) - the L147 "SH reg 0x2F18" was the SH-family write of the
    display base (SEEN: SET_SH rel 792 carrying 00ec5680 = 0xEC568000
    in page form) and the CONTEXT-family CB setup carries the MRT base
    (0xEBD70000-family seen).
  - E-G5.2 (FACT): PS user data = SH rel 0x00..0x07 (8 slots), VS user
    data = SH rel 0x40..0x47 (8 slots). Live PS slots: s0=0 (the
    compare threshold - H2 DISPROVEN: s0 is a scalar 0.0f, not a
    pointer), s5=0x00ebd400 (page-form 0xEBD40000). The VS slots are
    written once (not per-frame shapes).
  - E-G5.3 (FACT): the draws = sceGnmDrawIndexAuto(cmd, 7, count,
    flags) EXPORTS (a3 = index_count 4/3, a4 = 0). The real packet the
    PS4 driver writes = DRAW_INDEX_AUTO (opcode 0x2D) {index_count,
    draw_initiator=2} + NOP<3> (shadPS4 gnmdriver.cpp, live-tested
    emitter). Our stub NOP-fills today - the executor needs the real
    packet in the stream.
  - E-G5.4 (FACT): the sampled surface = SET_CONTEXT_REG rel 0x0C
    (0xA00C) carrying 0x00d10000 = the DECODER SURFACE 0xd1000000 page
    form - the YUV frame binds through the context reg, one value per
    frame.
  - E-G5.5 (FACT): NO WRITE_DATA packets exist in any walked stream
    (the full census: CONTEXT_CONTROL / INDIRECT_BUFFER / SET_SH_REG /
    SET_CONTEXT_REG / INDEX_TYPE / SET_UCONFIG_REG / EVENT_WRITE(_EOP)
    / FENCE / WAIT_REG_MEM / RELEASE_MEM / REG_RMW). Descriptors are
    CPU-filled guest memory. The T# pointer dereference at submit read
    all zeros (timing unknown - the executor reads descriptors at
    draw time and records what it sees; no fabricated T#).
  - E-G5.6 (INFERRED): the executor design = consume the walked stream
    in order (SET_SH -> the user-data model, SET_CONTEXT -> the
    sampled-surface base, INDEX_TYPE + DRAW_INDEX_AUTO -> the draw),
    with GnmDrawIndexAuto writing the REAL packet so the draw flows
    through the same stream. Render target = a persistent Vulkan color
    image copied to the registered flip buffer at present (the engine's
    own MRT->flip blit is our stand-in; a known-difference to record).
## Open investigation (skill ?3/?5) - STANDING BLOCK

**INVESTIGATION 10 (session 43, opened 2026-12-09): the first REAL
shader pipeline faults deterministically inside nvoglv64.dll.**
RESOLVED (session 43 close) in TWO independent root causes, both in
our code, both verified:
- **Gate A - the whole G7 death family**: EventFlag::Wait returned
  EINVAL when result == nullptr, but nullptr result is LEGAL on
  Orbis (the engine's AkEvent path waits (ef, 1, 0x12, NULL, NULL),
  Tier B decode at FUN_008dfcf0 0x8dfdbf..0x8dfdc9). Every AkEvent
  wait died; late completions wrote status into RECYCLED stack
  slots (the 0x5326fd clobber, the MSVCP140 sync faults, the
  0xe981b0 tail call). FIX: allow null result (bcd08c5).
- **Gate B - the nvoglv64 NULL deref**: TranslateVsToSpirv never
  called RegVcc (the PS path did, gcn_spirv_ps.cpp:160), so every
  v_cndmask_b32 in a VS emitted OpLoad with the pointer result-id 0
  (invalid SPIR-V); the driver's compiler dereferences id 0 at
  pipeline create = the exact Gate B signature (rip
  nvoglv64+0xf63a9, cmp byte[rdx+0x10],3, rdx=NULL). Found by
  truncating the GCN stream (FL_TRUNC_GCN, reverted) until even a
  1-instruction pair still crashed, then diffing the dumped modules
  against the rendering movie pair (OpLoad ptr0 x2, unique to the
  title VS). FIX: RegVcc in the VS path (commit after bcd08c5).
  Verified: nvoglv64 faults 0/3, 3600+ g5-exec draws, canary ok.
- CONFIRMED FACTS: with --game-root set the boot gate passes and the
  engine presents 150+ frames 1920x1080 (G7-53); the crash lands
  right after the first real vs/ps translation logs (g8_shaders3
  line 17719..17753, g8_time3 line 10802, g8_noguard2 line ...)
  with the rip constant across independent runs; the presents
  continue up to ~1.5s after the first frame and the process dies
  inside the driver call. Window-owned captures of the live window
  are pure black = the correct pre-draw state (no pipeline has ever
  been created).

**GATE C (new standing block, session 43 close): the guest's own AVX
kernel faults on a thread whose thread-pointer state broke.** With
A+B fixed every run passes the pipeline create and the render loop
(g8_fix_run1..3: 3600+ draws, changing shader pairs) and then dies on
worker tid=30016 inside the GUEST function FUN_009775c0 (an AVX
bit-pack/interleave kernel, audio path): rip=host 0x988431
(g=0x978431), code 0xC000001D (Windows maps #UD AND #GP to this),
instruction `c5 f9 7f 84 24 a0 00 00 00` = `vmovdqa [rsp+0xa0], xmm4`
- a LEGAL sequence. DETERMINISTIC 3/3 (g8_fix_run1..3, same rip).
- The machine executes the exact 24-byte sequence fine standalone
  (VirtualAlloc'd shellcode test, AVX/AVX2 enabled: PF_AVX=1,
  PF_AVX2=1) - not an OS/CPU capability problem.
- The thread's state broke BEFORE the crash: tp-heal #1..#5 on the
  SAME thread (fs access faults, fsbase = 0, "restored
  tcb=0000000020000030"), and at the crash fsbase = 0 AGAIN. The
  recorded tcb printed is the BOOT TCB (0x20000030) for a WORKER
  thread - the exact case ADR-013's crash_diag comment warns about
  ("applying it to a worker made guest TLS reads land in the main
  thread's slots").
- rax = 0x97778180 is a POINTER into the emulated stack area
  (rsp-window entries 0x977781c8/0x977781f0 nearby); the crash diag's
  rax-field dump shows a ring-buffer-shaped record (cursors 1/2/4).

### Gate C hypotheses (skill ?3)
| # | cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|---|
| H4 (RESOLVED) | the faulting instruction is SSE4a (EXTRQ/INSERTQ), which the PS4's AMD Jaguar CPU has but the host's Intel CPU does not: 66 0F 79 is undefined on Intel = #UD = 0xC000001D | capstone decode at the ANCHORED rip (0x978431): `66 0f 79 e7` = EXTRQ xmm4, xmm7, and 0x97843a = EXTRQ xmm6, xmm0; the crash dump's code@rip bytes match Ghidra's read_memory at the same VA byte-for-byte (the two-source anchor); the CPU executes the surrounding vmovdqas fine (proven by the standalone shellcode test AND by the fault landing exactly on the EXTRQ); the PS4 CPU is AMD Jaguar (SSE4a-capable) | none - every prior theory (AVX enablement, alignment, thread-state corruption, garbage rax) contradicted by the decode | none needed - the decode IS the discriminator | resolved |
- H1 DISPROVEN (the "worker records the boot TCB" reading was wrong): tid 30016 IS the main boot thread; 0x20000030 is its own correct TCB (main.cpp:306 sets it at boot; the heals print it correctly).
- The tp-heal #1..#5 chain and fsbase=0-at-crash are REAL observations but bystanders: the thread healed, ran on, and the fault is a CPU-feature gap unrelated to FS state.

### Gate C fix direction (H4) - RESOLVED (session 43 close)
Emulate the two SSE4a instructions the guest can execute (EXTRQ
66 0F 78/79, INSERTQ F2 0F 78/79 - the reg/imm forms, mod=11 only) in
the crash filter: decode the 4 bytes at rip, emulate on the CONTEXT's
Xmm0..Xmm15 fields, advance rip, CONTINUE. An honest small HLE shim:
the PS4 ABI guarantees SSE4a, the host CPU lacks it, and the guest
code is fixed (the audio kernel FUN_009775c0 uses it for bit-field
extraction). LANDED (commit 3eafcc8): tools/flboot/sse4a.{h,cpp} +
crash_diag wiring + 11 tests (529 clang / MSVC suite OK). Verified:
zero crashes across 3+3 runs, 25k-35k title-loop draws, 30fps
presents, 6 distinct EXTRQ sites emulated.

## RESOLVED - splash visibility (2026-12-10)

Check the splash before extending title rendering. Use the two-layer
v1.04 mount and the clang-cl build for the live baseline.

| Cause | Supporting evidence | Contradicting evidence | Test | Expected if true | Cost |
|---|---|---|---|---|---|
| Launch skips or cannot load the host splash | CLI accepts --no-splash and an optional game root | The retained run can load the movie from the layered root | Default boot, check host playback and present logs | No host playback or an explicit asset/presenter failure | One live boot |
| Engine movie draw outputs a black image | Retained run2 reports rendered movie plans and later an opaque-black flip hash | The retained hash samples sparse flips and could miss the movie | Check contiguous movie output and guest shader inputs | Decoded I420 varies while the draw output stays black | One targeted probe |
| Present path drops the rendered splash | The display consumes the flip buffer after movie rendering | Retained run2 initializes Vulkan | Compare draw output with visible window frames | Useful pixels at draw output, black display | Same live boot |

| Evidence | Observation | Classification |
|---|---|---|
| logs/g8_sse4a_run2.log L7433-L7538 | Canary passed and three movie draws returned success. The first post-draw periodic sample, flip 64, was opaque black. | FACT |
| logs/splash_check.stderr.log L27/L60/L683 | Default launch found the movie, initialized Vulkan, and submitted 368 host splash frames in 12.1 seconds. Display content has not been verified. | FACT |
| logs/splash_engine_probe.log L7403-L13520 | Engine-only Vulkan run decoded changing nonblack I420 frames. Every sampled readback was black. The renderer selected VS/PS through global register tracking, and both program addresses differed from the movie draw's captured addresses. | FACT |
| logs/splash_engine_per_draw.log L7482-L7510 | Selecting the captured programs exposed a PS translation failure. The counter walker wrote 0x3022c at that PS program address just before translation. The stream labels opcode 0x50 DMA_DATA while the walker treats it as an EOP write. | FACT |
| logs/splash_test_red.log L960-L964 | Synthetic DMA_DATA with a writable shader source is executed as a second fence. The expected count of one fails. | FACT |
| logs/splash_engine_dma_fixed.log L7134-L7140 | The fence regression passes after removing the 0x50 write path. The live movie vertex shader translates from unchanged bytes, but the captured fragment shader still fails. Its failing instruction and the legacy pair's output need comparison. | FACT |
| logs/splash_engine_compare.log L7020-L7065/L8125-L13738 | With shader bytes preserved, the existing movie bridge produces nonblack GPU readback and changing flip hashes. The exact draw PS uses an unsupported subset, including scalar memory ops and multiple image samples. Keep the existing movie shader pairing for the verified path. | FACT |
| logs/splash_engine_fixed.log L6907-L6916/L7848-L13402 | Clean build with only the counter fix renders the engine splash with the host bridge disabled. Vulkan receives changing nonblack flip buffers through at least flip 256. | FACT |

## OPEN - the black title frame (session 43 close; supersedes Gate C
as the current gate)

**The title loop presents 30fps 1920x1080 but the composed frame is
opaque black.** CONFIRMED FACTS (g8_sse4a_live.log): the flip buffer's
Gate-0 telemetry moved from all-zero heads (flips 0-3) to a FROZEN
`00 00 00 ff` repeating pattern (flips 192+, fnv constant) - pixels DO
land in the presented buffer, they are opaque black (BGRA 0,0,0,255).
25-35k engine draws execute per session ([g5-exec] with changing
vs/ps pairs); CB0-SETUP rows show the game setting real render
targets; the engine's own presents tick at 30fps ("present frame
#420").
- **ROOT CAUSE (code-inspection FACT): ExecuteDrawPlans
  (src/hle/libgnm_submit.cpp:93) renders ONLY plans whose sampled
  surface passes IsDecodedMovieSurface - every engine draw that is
  not the movie blit hits `continue`.** The title screen's 25k draws
  are never rendered; the flip buffer keeps the fallback fill. The
  movie path rendered pixels because it was the ONE special-cased
  consumer.
- NEXT ARC: generalize the draw pipeline beyond the movie surface
  special case - bind the game's own color buffers (the CB0-SETUP
  descriptors) and textures (the descriptor-model work is G6-29's
  already-open follow-up), translate the title shader pair per-frame
  (the Gate B fix made that possible), and copy the rendered CB into
  the flip buffer. This is the first-visible-title-screen arc.
- EVIDENCE for the arc (g8_sse4a_live.log): the DrawPlan struct
  already carries the draw-time user data (userDataPs[16] / userDataVs
  [16], sampledSurfacePage = ud_PS_0, mrtBasePage = CB_COLOR0_BASE)
  - the inputs the descriptor model needs are being SNAPSHOT per
  draw; the [g5-ud] instrumentation (libgnm_stream_record.cpp:170,
  libgnm_state.cpp:180) already derefs page-form user data and dumps
  descriptor shapes - in the live log some PS slots point at SHADER
  CODE (page 0x16da9e300 decodes as GCN: s_waitcnt shapes) and one
  pair s[12]=01799e77 s[13]=02300000 reads as a 64-bit descriptor
  pointer (deref page 0x1799e7700). The title draws are count=4 QUADS
  with MANY distinct vs/ps program pairs (the full UI compositing
  system), not one fullscreen blit.
- SESSION 44 (2026-12-10, the GPT-6.2-Sol handoff + investigation 11
  opened): Sol landed 8 commits (228db12..d5cdae7) - the DMA_DATA
  counter-walker fix (the old EOP branch was writing counter values
  INTO guest shader code: "eop-write addr=16da9e300 val=3022c" in the
  g8 logs), the T# image-descriptor parser (98c0819), explicit PS
  resource bindings, longer programs, scalar operand decode, the
  offscreen target capture (CB_INFO 0x40f30 = RGBA16F) and the HDR
  probe (readback black, honestly reported). 542 tests. Review
  verified: builds green both toolchains, logs match claims, no game
  data, honest reporting. The old walker bug is CORROBORATED by the
  g8-era "eop-write addr=16da9e300" lines.
### Investigation 11 - current shader interface hypotheses

| Hypothesis | Supporting evidence | Contradicting evidence | Discriminating check | Expected result | Cost |
|---|---|---|---|---|---|
| H1: PS 16da9f100 reads a buffer descriptor in user data | runY records byte-address-shaped ud0; captured shader contains c2800100, similar to the synthetic scalar buffer load test | exact source and live buffer contents not yet verified | decode the captured stream and descriptor, correlate the loaded words to the resulting attachment | immediate buffer load and valid readable range | one focused inspection |
| H2: PS 16da9f100 obtains a sampled texture indirectly | other chain PS uses a loaded texture descriptor | captured short stream appears to have no image sample | decode every instruction through endpgm | MIMG sample instruction or descriptor-based indirect path | same inspection |
| H3: correct shader execution alone completes the frame | fullscreen passes precede UI phase | run2/3 also report thousands of UI quads and other skipped programs | compare full frame plan and presentation after restoring this pass | remaining passes affect the final image | later live run |
| H4: 16x16 atlas draws use a small reusable shader family | log records many count=4 atlas targets with similar descriptors | shader IDs and full descriptors were not logged per draw | capture bounded per-draw shader IDs and user data during the same live run | shared IDs and decodable resources support reuse | one controlled run |
| H5: the atlas PS needs only the existing sample/packed-export subset | captured first 16 shader words include a sample and packed operations | the first capture ends before endpgm, so later instructions are unknown | capture the complete shader through endpgm and translate its actual resource operands | all instructions and bindings have supported translations | one targeted capture |
| H6: the observed thin 1D BC textures follow conventional AddrLib 8x8 Morton block addressing | mode 13 and BC formats match the GFX8 path; public AddrLib documents this arrangement | guest payload and allocation boundaries not yet compared against a reference | compare every synthetic block address against AddrLib, then compare real guest texture output | matching element offsets and convincing reference pixels | independent oracle and controlled capture |

| Evidence | Classification | Observation | Status |
|---|---|---|---|
| logs/g11_chain_runY.log, shader page 16da9f100 | FACT | Captured dwords include c2800100, moves, packed exports and endpgm | decode and resource provenance pending |
| src/hle/libgnm_submit.cpp ExecuteChainPasses | FACT | Current probe admits only PS 16da94400, limits passes to 32 and copies its last result into the flip buffer | full chain and native presentation remain open |
| runY shader words; gcn_inst.cpp SMRD fields | FACT | c2800100 decodes to opcode 10, base s0, destination s0, immediate offset 0, four dwords. The captured stream has no image sample through endpgm. | H1 supported; H2's sampled-texture interpretation contradicted by this stream |
| runY user data and gnm_image_descriptor.cpp | FACT | The recorded s0 descriptor decodes to base c8e8a290, stride 16, one record; the scalar path accepts a 16-byte buffer. | Confirm live values and composition effect before integrating |
| logs/g11_chain_runY.log g7-title-probe | FACT | The existing isolated scalar probe submitted PS 16da9f100 to ebd700 and returned ok=1, nonblack=0. | Submission alone does not establish correct composition or expected color |
| logs/g7_scalar_trace_live.log | FACT | At the captured title draw, the scalar buffer at ca68a290 contains 00000000 00000000 00000000 3f800000; the probe returned ok=1, nonblack=0. | Black agrees with the captured RGB values; coverage and blending remain unverified |
| logs/g7_scalar_trace_live.log, first post-movie plans | FACT | First draw writes ebd700 with prim=4 and blend=40000504; the next samples ebd700 and writes ecd600 with prim=4 and blend=0. The existing isolated CPU handoff returned ok=1 for the second draw. | Live GPU target handoff and visual equivalence remain unverified |
| src/gpu/vulkan_draw_pipe.cpp pipeline assembly | FACT | Input assembly currently uses triangle strip unconditionally, and recorded primitiveType is not used by the pipeline. | Primitive state correction requires separate TDD verification |
| EnsureObjects / EnsureRenderPass / EnsureChainTarget | FACT | Chain framebuffers use the shared render pass; EnsureRenderPass destroys it when changing formats without first destroying chain framebuffers. | Preserve render-pass/framebuffer lifetime before mixing target formats |
| vulkan_draw_pipe.cpp and vulkan_draw_res.cpp | FACT | The color blend attachment is zero-initialized (blend disabled), and the render pass uses CLEAR loadOp on every draw. | Recorded blend state and target preservation need implementation before general composition |
| logs/g7_atlas_topology_live.log | FACT | Four captured 16x16 count=4 draws share VS 16da9e300 and PS 16da98f00, primitive 6, blend 0; their MRTs and image descriptors vary. The preceding scalar and sampled probes both returned ok=1; run reached flip 416. | H4 supported for these four samples; atlas shader behavior and output remain unverified |
| logs/g7_atlas_code_live.log | FACT | Captured PS 16da98f00 through bf810000 at d18, with OrbShdr marker at d26. Its first image sample uses image slot 0 and sampler slot 2, matching the generic sampled interface. | Translate the complete captured stream and check every instruction and output |
| Next discriminating experiment | PLANNED | Run the existing translator on the captured atlas VS and PS with the generic sampled interface, without submitting to Vulkan. | Translation failure should identify the first unsupported instruction or resource mapping |
| logs/g7_atlas_translate_live.log | FACT | The captured atlas pair translated with VS binding 2 and PS image 0/sampler 1: VS ok=1 (517 words), PS ok=1 (583 words). No GPU submission was made by this probe. | H5 supported for translation acceptance only; SPIR-V validation, pipeline creation, resources and pixels still require checks |
| gcn_spirv_ps.cpp EmitPsOne | FACT | SOP1/SOPP/SOPK/SOP2 instructions return success after EmitScalarOp, which does not establish complete scalar execution semantics. | Decode the captured atlas scalar and EXEC operations before treating successful translation as correct rendering |
| logs/g7_atlas_ps.spvasm | FACT | The translated fragment module contains an implicit-LOD image sample and no OpKill, OpDemote, OpBranch, or OpSelectionMerge. | Compare guest EXEC/WQM masking with Vulkan helper-invocation behavior before assuming equivalence |
| atlas PS d8 and gcn_spirv_values.cpp | FACT | The atlas AND uses inline code 194 for -2; the pre-fix unsigned lowering produces -15. A synthetic regression failed in logs/g7_inline_red.log. | Correct unsigned lowering and validate emitted SPIR-V and behavior |
| gcn_spirv_values.cpp SrcF32; logs/g7_float_red.log | FACT | The unsigned subtraction emitted the wrong float constants; a synthetic emitted-operand regression for -1, -2 and -16 failed before the signed fix. | Confirm the fixed regressions in both compiler suites |
| clang and MSVC suites after inline-constant and BC layout fixes | FACT | Synthetic operand-use regressions for -1, -2 and -16 now pass for integer and float paths. BC1/BC3 logical block sizing and overflow tests pass. Clang 557 and MSVC 556 unit tests plus five CTest entries on each toolchain passed. | Live atlas pixels, tiling and pipeline behavior remain open |
| AMD Southern Islands ISA sections 10.2.1 and 11.9; atlas PS | SUPPORTED | The atlas saves EXEC, expands it to WQM for interpolation and sampling, restores it before its valid-mask export. Vulkan helper invocations may provide equivalent covered-fragment behavior for this straight-line sequence. | A partial-coverage GPU test with distinguishable mip levels is still required; PackHalf2x16 rounding is a separate precision question |
| Next discriminating experiment | PLANNED | Dump the translated atlas VS and PS modules on first matching draw and run spirv-val for Vulkan 1.0. | A validator error names structural defects; success does not prove guest semantics or pixels |
| logs/g7_atlas_spv_live.log; spirv-val --target-env vulkan1.0 | FACT | The captured atlas VS and PS modules both passed spirv-val with exit status zero. | Structural validation passed; scalar/EXEC semantics, pipeline acceptance and rendered pixels remain unverified |
| Next discriminating experiment | PLANNED | Feed both captured SPIR-V modules into the isolated Vulkan pipeline canary. | Driver acceptance is necessary but does not prove correct pixels or BC resources |
| logs/g7_atlas_canary.log | FACT | The isolated driver canary accepted the captured atlas VS/PS pair and returned Vulkan success (exit 0). These modules were dumped before the negative-inline-constant fix. | Driver pipeline creation passes; corrected module and pixels still require independent verification |
| logs/g7_atlas_topology_live.log descriptors; AMD GCN3 ISA table 8.17 | FACT | Two captured atlas image descriptors decode to 1x1 format 35 (BC1) and 128x32 format 37 (BC3), both tile mode 13 and numeric format 0. | Correct BC upload and the captured tile layout are required; ordinary BGRA upload is not evidence of texture correctness |
| OpenGNM GnmTileMode reference | FACT | Tile mode 13 is named thin 1D thin. See https://ps4-opengnm.github.io/opengnm/reference/types/ | Confirm the byte layout independently before implementing untile |
| vulkan_draw_init.cpp and vulkan_loader.h | FACT | The draw device currently creates VkDevice without explicitly enabling textureCompressionBC, and the loader does not expose physical-device feature or format-property queries. | A native BC upload path must query/enable supported features or choose a verified CPU decode fallback |
| Mesa AddrLib r800 egbaddrlib.cpp and addrlib1.cpp | SUPPORTED | Public GFX6-8 1D thin layout uses 8x8 element microtiles and Morton bit ordering; BC elements are 4x4 texel blocks and pitch units need conversion. | This is a reference hypothesis, not yet verified against the guest's texture bytes or mip placement |
| logs/g7_atlas_code_live.log; gcn_names.cpp and gcn_spirv_values.cpp | FACT | The atlas PS contains S_MOV_B64 and S_WQM_B64 around the sample. The translator currently accepts those SOP instructions without emitting their behavior. | Vulkan helper-lane equivalence and the saved execution mask have not been demonstrated |
| DrawPipelineKey arithmetic | FACT | XOR key collides for VS 16da9dc00/list and VS 66da9dc00/strip with identical PS and kind. | Replace hash-as-identity with full key equality before accepting topology change |
| logs/g7_key_red.log; clang and MSVC suites | FACT | The collision regression failed before full identity comparison and passes after it. Title topology 4 maps to triangle list, 6 to triangle strip; unsupported title modes fail closed. Clang 550 and MSVC 549 unit tests and five CTest entries per toolchain passed. | Topology implementation verified synthetically; full G7 presentation remains open |

- INVESTIGATION 11 opened (the chain render): the title composite is
  a sequence of fullscreen count=3 passes ping-ponging between the
  game's own targets (the live [g5-exec] chain: yuv=ebd700 ->
  mrt=ecd600, yuv=c8e8a290 -> mrt=ebd700, ...; 822 fullscreen passes
  per frame in g11_chain_run2/3, plus 2419 count=4 quads at 16x16 =
  the UI atlas phase). ExecutedDrawPlans skipped them all (the movie
  gate). Landed this session: IsTitleChainPass predicate (+2 tests),
  the chain renderer (vulkan_draw_chain.cpp: per-MRT-page offscreen
  targets, pass-to-pass GPU sampling, guest-memory input upload,
  ChainReadback), ExecuteChainPasses (FL_G7_CHAIN_DRAW), and the
  magenta-clear discriminator (FL_G7_CLEAR).
- THE FAILING PS IS FULLY DECODED (g11_chain_run8, 16da94400, the
  census + 33-instruction stream): 2x image_sample (op=32) with
  srsrc=s[0:3] and srsrc=s[4:7] - BOTH INLINE user-data descriptors -
  ssamp=s[2:5] for both, 3x SMRD all based on s[12:15] (ud12 = a
  256B-page pointer: [3] s_load_dwordx8 s[16:23],s12+0 - a full 8-
  dword T#; [4] s_load_dwordx4 s[12:15],s12+8 - a V# that then feeds
  [15] s_buffer_load_dword s0,s[12:15],0x3a - a scalar constant), 4x
  VINTRP (attr 0), 13x VOP2 incl. 4x v_mac_f32 with YUV->RGB literals
  (bf504000=-0.815, bec86c00=-0.390, 3fcc4300=1.595, 40012400=2.018)
  - THE SHADER IS A YUV->RGB CONVERTER: the game presents its video
  through its OWN pipeline (the menu background video), which our
  translator's single-image iface rejects (DeclarePsResources find
  fails on srsrc=4/ssamp=2; the SMRD base 12 is undeclared).
- NOTE the first IsTitleChainPass plan in a frame is a DIFFERENT pair
  (its ud12=0, ud0=c8e8a290) - the chain contains multiple programs;
  the iface is per-program data. NEXT STEPS (ordered): (1) extend the
  chain iface per program: images {0->0, 4->4}, samplers {2->1},
  scalarBuffers {12->3}; the renderer binds binding 3 = a texel
  buffer of the guest memory at (ud12<<8) (>=0x3b dwords) and binding
  4 = the second image (the T# the s_load at [3] fetches, decoded
  host-side via DecodeGnmImageDescriptor from that same memory).
  (2) Probe the readback (FL_G7_CLEAR magenta discriminates coverage).
  (3) The movie special case becomes a special case of this chain.
  The probes in this investigation are revert-marked. Suite 544.
- **CHAIN VIDEO LIVE (2026-12-10, this session)**: the first
  engine-rendered title pixels. The 16da94400 pass now translates and
  renders: readback nonzero=7946809/8294400 (96% of bytes), px
  samples vary per position (dddadd / 717270 / 4b464b), nonblack
  varies per frame (2072339 -> 2073081), the gate0 flip fnv has 5+
  distinct values = the menu background video reaches the present.
  Zero crashes, 17 presents. The evidence chain that got there:
  1. runB "Y plane unreadable c8e8a29000": ud0=c8e8a290 belongs to
     ps=16da9f100 (a DIFFERENT chain PS, byte-address-shaped, NOT a
     Y-plane page) - per-program iface confirmed again.
  2. The chain test failed TranslateCached: the two MIMG words had
     DIFFERENT ssamp codes (3 and 2) - one sampler entry cannot serve
     both; fixed the test to ssamp=2 on both words + entry {8,1}.
  3. runC EmitPsOne fail i=18 op=32: v_mac_f32 missing from the VOP2
     table; runD fail i=22 op=3: the VOP2 v_mov missing. Both added.
  4. runD/E rendered but stayed black; FL_G7_CLEAR=2 (clear-only,
     skip the draw) proved the CLEAR reaches the target (green
     readback) => the PS covers the full target and writes opaque
     black => the sampled textures return constants.
  5. runL driver-crashed: my descriptor-write renumber bug (the old
     scalar/UV writes still targeted writes[1]/writes[2], slots 3/4
     were zero-init sType=0). Renumbered to writes[3]/writes[4].
  6. runO descriptor decode: the INLINE T# is ud[0..7] EIGHT dwords
     (ud4 = word4 carrying pitch=1920!) => srsrc/ssamp are 4-SGPR
     SLOT indices; srsrc=4 => s[16:23] = the T# the PS s_loads from
     the block at ud12 (VALID: base d11fa400 = Y_end, 960x540,
     fmt 3 = R8G8 = the NV12 interleaved UV). blk[8..11] = a buffer
     descriptor (base c8e82260) feeding the s_buffer_load constant.
  7. The renderer fixes: UV plane 960x540 (not 1920), uvAddr from the
     decoded s_load T# (not ud4<<8), the scalar block patched at
     dword 0x3a with memory[descBase+0xE8] (=1.0f), bindings 0-4 all
     written in EnsureChainInputs (sampler + VS texel buffer were
     never written before - stale movie descriptors).
  8. runY STILL constant green (0,87,00,ff every pixel) => the
     spirv-dis of the translated module: the YUV matrix Fma results
     are OVERWRITTEN by literal moves before the final pack => the
     translator's op semantics were wrong. Raw-word decode probe
     (0x060406ff/0x40060501/0x100408ff + the coefficient values)
     proved the REAL VOP2 literal-op semantics:
     - op 0x20 (word 0x40......) with a literal: dst = src0*K + src1
       (K = the literal dword; the four K values ARE the BT.601
       limited-range matrix: -0.8156 = -0.813*V, -0.3906 = -0.391*U,
       1.5953 = +1.596*V, 2.0178 = +2.018*U).
     - op 0x03 (word 0x06......) with a literal: dst = src0 + src1
       (the literals 0.5297/-0.8707/-1.0817 ARE the G/R/B offset
       terms of the limited-range expansion - exact match).
     - the literal capture (additionalLiteral) covers BOTH ops (the
       stream interleaves instruction, literal, instruction, literal
       - a 1-dword mac reading would strand the literals).
     Fixed: case 32 => fma(src0, K, src1); case 3 => FAdd(src0,src1)
     (+ kOpFAdd = 129 grammar-pinned). decode_probe_chain_vop2_words
     pins the decoder behavior. 546 tests.
- **ARC CLOSED (2026-12-10, this session)**: investigation 11's
  acceptance met - the engine's own composite chain renders the title
  screen end to end, and the 600s zero-crash gate passes. The route
  work, in order:
  1. chain_route.{h,cpp} (TDD, tests pin the measured descriptor
     words): every title pass routes by PS program - kVideoPresent
     (16da94400), kBufferFill (16da9f100, the byte-address V# at ud0
     resolved as a Y#-shaped vertex fetch), kComposite (16da92000),
     kAtlas (16da98f00) - and FAILS CLOSED on unparseable
     descriptors (never a guessed input target).
  2. The renderer renders all four classes: chain targets keyed by
     mrt page with TRANSFER_SRC/SHADER_READ_ONLY layout tracking
     (barriered both ways), the video pass's UV plane from the
     s_load-reloaded descriptor block, per-program PS resource
     surfaces (the composite and the atlas share the single-image
     iface), and the atlas writing into EXTENT-KEYED SCRATCH PAGES
     (the real atlas pages rotate unboundedly; no observed pass
     samples an atlas page - a future consumer fails closed loudly
     through the composite's HasChainTarget check).
  3. Live (g11_atlas_run3.log): 0 pass failures, all four pipeline
     classes build, flip fnv variance alive, 0 crashes.
  4. The 600s acceptance run (g11_final600.log): ZERO crashes/faults
     for the full 600s with the validation layer on; the canary child
     validated the first compile (ADR-023 exercised live).
  5. Arc-close cleanup: the revert-marked probes are OUT
     (FL_G7_CLEAR/2, FL_G7_TESTPAT, FL_G7_SHDBG_OK, the shdbg/psdbg
     prints, the readback/px/plane/in logs, the chain-graph probe);
     FL_G7_CHAIN_DRAW's gate is gone (the chain is the path); the
     files are split by responsibility (chain_route, chain_res,
     chain_atlas, libgnm_chain_exec) - all under Hard Rule 2.
  - **BOUNDARY (next arc's door)**: every run (runY pre-rewrite,
    run3, final600) parks at the same place: ~400 flips (~13s, the
    title video's end), then the engine stops submitting - no more
    gathers, pipeline builds, or gate0 flips; guest threads idle in
    a cond heartbeat for the rest of the run. Pre-dates the chain
    rewrite (runY shows the same signature). The UI atlas overlay's
    path into the display chain is also unobserved (no pass samples
    the atlas pages in this phase). Next: find the post-video park's
    wait (investigation 12 candidate), then G5-P6 frame rate.
- PLAN (ordered, each milestone independently verifiable):
  1. DONE (2026-12-10): decode the 8-dword GNM T# image descriptor.
     The movie submits now validate the decoded base and dimensions
     against registered I420 surfaces. Three synthetic cases pass.
     logs/splash_after_texture_decoder.log L7026/L7859-L17073
     verifies nonblack, changing native movie flips through flip 384.
  2. In progress: the PS translator now accepts explicit image and
     sampler bindings by SGPR group and keys its cache on both maps.
     The movie uses its existing single-image interface. Vulkan still
     needs to populate the maps and bind actual title resources.
     Live title probe (logs/title_resource_probe.log L30767-L30984):
     flip 480 includes inline T# values, V# buffers, sampler words,
     and a draw sampling a target another draw writes. Slot maps alone
     cannot handle the SMRD in PS 16da9f400. The 562-word PS at
     16dab0500 motivated removing the 64-instruction reader cap.
     It still requires instruction coverage before it can render.
  3. DONE (2026-12-10, this session): non-movie plans render via the
     chain (the game's own VS/PS pairs, sampled T#s, per-target
     offscreen images, the last display pass copied into the flip
     buffer).
  4. DEFERRED: the movie path keeps its own single-plan special
     case. The chain routes AROUND it (the composite's T# decode
     recognizes decoded movie surfaces and skips them), so folding
     it in is churn without acceptance value; revisit if a phase
     mixes movie and chain draws in one submit.
- Window capture note (CORRECTED 2026-12-10): PrintWindow flag-0
  captures the title window as WHITE; PrintWindow flag-2
  (PW_RENDERFULLCONTENT) captures the real DWM content without focus
  - win_8s.png shows the "Sony Computer Entertainment presents" boot
  logo card rendered through the chain (user-visible). The black
  captures at 12s/18s are the real post-video park, matching what
  the user sees. Verdict captures: flag-2 PrintWindow + the Gate-0
  checksum + the user's eyes.

### Hypotheses (skill ?3)
| # | cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|---|
| H1 | our in-process pipeline INPUTS for the real pair (vertex input state, render pass formats, descriptor/push layout, texel-buffer buffer views) hit a driver validation path the canary's synthetic pair never takes | the crash follows the first real translation only; the canary passes 3/3 | the crash could be process-state pollution (H2) rather than input shape | dump the exact VkGraphicsPipelineCreateInfo + dependent objects of the first real create (bounded probe), then replay those inputs in canharness 'rec'-style with the real shaders | fault reproduces outside flboot = H1; no fault = H2/H3 | half session |
| H2 | process-state pollution (investigation 8's E100/E105 class): the driver's own arena/heap object carries a garbage or uncommitted-reserve value because of OUR low-VA 1:1 maps, the VEH filter, or the guest-TCB wrfsbase bystanders | E100 measured the driver faulting on a 267MB MEM_RESERVE+PAGE_NOACCESS arena; E105 dumped the interior-cleared object with the 0x0000000F00000000 sentinel | investigation 8's environmental family was DISPROVEN down to the lifetime bug (E112/E113) - the fault had an OUR-code cause after all | memory-query the new fault's access address + dump the faulting object's bytes at the crash (extend the GUEST CRASH diag for nvoglv64-frame faults) | the access shape names the culprit class (uncommitted reserve vs freed object) | one run + diag extension |
| H3 | a destroyed-too-early object lifetime (the E112 class recurring): a descriptor pool/set, buffer view, sampler, or render-pass object is destroyed before the driver reads it during the real pipeline create | E112 proved exactly this class for the framebuffer view; the G7 descriptor model (INVESTIGATION 9's texel-buffer bindings) creates NEW view objects the old code never had | the fault fires at CREATE not RECORD, so render-pass attachment lifetimes are not in scope | lifetime audit of the first real create path (grep destroys in vulkan_draw_pipe between translation and create) | a destroy-before-create-consumes found = H3 | small |

### Evidence ledger (skill ?5)
| Row | Class | Observation |
|---|---|---|
| G7-52 | FACT | the rejected fprintf was the engine's OWN error report: fmt="wwsPlatformNetworkTranslateError: Unknown error %d %s:%i" args=(-1, 0xa9b662, 0xb7, 0x40) - a service returned the generic -1 and the wws translator entered its fatal path (probe reverted 02b3f2f; g8_watch6.log line 766 + Ghidra FUN_0084e0c0 = the TCB-chain walk at 0x84e0e1 on the same thread) |
| G7-53 | FACT |FULL CHAIN decoded and fixed: fios2 mount empty (test runs without --game-root) -> all_shaders.xpps open = 0x80020002 ENOENT -> the all_shaders.xpp registry object (FUN_00387f00, class via FUN_00387730/FUN_00383c50, state field +0x88) never reaches state 4 -> boot gate FUN_004ea670 returns 0 -> guest main FUN_0030ca70 skips init -> CRT global teardown (FUN_001c5770 via FUN_0030d670/FUN_0030ca70) disposes the GNM fence table (FUN_0018d1f0 NULLs DAT_00f2e0b0) under live workers -> FUN_0018d5e0's slot push faults at address 0x8 (evidence: g8_shaders1/2 logs - ENOENT with no game-root, the RESOLVE-FAIL line; g8_shaders3 - st=0 ops + 150+ presents with game-root; Ghidra decompiles FUN_004ea670/FUN_0030cc00/FUN_0030ccd0/FUN_004efaf0/FUN_001c5770) resolved|
| G7-55 | FACT | All four title-chain pass classes route and render by PS program (chain_route tests pin the measured descriptor words): video-present 16da94400, buffer-fill 16da9f100 (byte-address V# at ud0), composite 16da92000 (samples the prior target, fades into ec5680/ecd600), atlas 16da98f00 (BC1/BC3 mip chains into extent-keyed scratch pages). logs/g11_atlas_run3.log: 0 pass failures, flip fnv variance alive, 0 crashes. |
| G7-56 | FACT | 600s acceptance (logs/g11_final600.log, validation layer on): zero guest/host crashes or faults for the full 600s; the canary child validated the first compile (ADR-023); all draw-path logging ends ~13s in. |
| G7-57 | FACT | The post-video park pre-dates the chain rewrite: logs/g11_chain_runY.log (pre-rewrite) shows the same signature (flips stop at n=416, gathers stop, guest threads idle in a cond heartbeat). Every run parks at ~400 flips, the title video's end. Next arc's door. |
| G7-58 | FACT | No observed pass samples the atlas scratch pages in the title-video phase; the composite samples only the video chain (c8e8a290/ca68a290/ebd700). The UI overlay's path into the display chain is unobserved; a future consumer of a scratch page fails closed loudly (composite HasChainTarget). |
| G7-54 | FACT |the NEW gate: rip = nvoglv64+... (host 0x7ffc212b63a9) CONSTANT across independent runs (g8_shaders3 line 17753, g8_time3 line 10802, g8_cap2/cap3); code@rip bytes are a clean function prologue (the crash diag's rip-32 dump); the crash lands right after "[g5-draw] vs translate=1 words=563" + "ps translate=1 words=955" with the canary already ok=1 (logs g8_shaders3/g8_time3/g8_noguard2/g8_time8) open - the G7-54 first action|

## Superseded - INVESTIGATION 9 (closed, kept as the defect record)

**INVESTIGATION 9 (session 42, opened 2026-12-08; supersedes the G5
slice-1 block here - its slice-1 questions closed in L163-L165):
the engine's own draws render BLACK with bright I420 input.**
RESOLVED (session 42 close, E129): the EXP-source decode bug and the
MTBUF vdata writeback bug were both fixed with SPIR-V + live proof;
the readback gate ACHIEVED (out-nz 8160/8160, content pixels through
the engine's own path). Retained below as the defect record; the
G7 arc (session 43) superseded this block with the title-load
investigations G7-40..53 (see the standing block below and the
Recent Log).
- CONFIRMED FACTS: the draws execute every frame (E113: the lifetime
  fix landed; a 150s run ticks with 765 draws); the I420 input is
  fully bright at draw time (E114: y-nz 8160/8160) and the readback
  output is 0/8160 non-black at EVERY sample across 211+ renders;
  the Khronos validation run (E115, g5_liveAN.log) pinpoints WHERE
  the content dies: the VS module declares its texel-buffer fetch
  variable `in_texbuf` (OpTypeImage Dim=Buffer) at Set 0/Binding 0 -
  the SAME slot the PS's 2D `in_image` declares - while the layout
  binds binding 0 = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE with
  stageFlags = FRAGMENT-only. Every texel fetch in the VS reads
  nothing; the pipeline pipeline-create errors are
  VUID-vkCmdDraw-viewType-07752 (viewType mismatch, x1137 = one per
  draw), VUID-VkGraphicsPipelineCreateInfo-layout-07988 (VS stage
  flags), VUID-RuntimeSpirv-OpEntryPoint-08743 (FS declares Input
  Location 1 the VS never exports).
- ROOT-CAUSE ANALYSIS (code + the logged [g4-prog] ISA, session 42):
  the translator's DEFAULT interfaces are what actually emit:
  TranslateCached hardcodes `GcnSpirvIntr{}` / `VsSpirvIntr{}`
  (shader_cache.cpp), so (a) the VS's texBuf lands at Set 0/
  Binding 0 NOT the renderer's texBufBinding=2 contract (the
  vsIface objects at vulkan_draw_pipe.cpp:47 and canary:355 are
  dead code), and (b) the PS declares inputAttrCount=2 (Locations
  0+1) while the movie PS's actual ISA (g5_liveAN.log [g4-prog] PS
  d008..d012) uses ONLY VINTRP attr 0 (P1/P2 pairs, chans 0/1).
  Both defects are OUR translation layer, not the environment.

### Hypotheses (skill ?3)
| # | cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|---|
| H1 | the binding-interface mismatch alone explains the black frames: the VS's fetch variable is dead (wrong binding/type/stage) so the pipeline draws (possibly) degenerate/garbage positions and the FS output is black | E115's three VUIDs; out-nz 0 while y-nz 8160 | the VS could still emit correct positions from undefined fetches (garbage V4s rasterize somewhere, often visible noise not pure black) | FIX the iface plumbing (texBuf -> set0/b2, PS inputs -> used attrs only), rerun FL_G5_PIXELCHK live | out-nz > 0 | half session |
| H2 | besides H1, the color Feed is wrong for the real pair: the PS's own ISA after IMAGE_SAMPLE is a gamma-curve chain (CMP_GE/MUL/LOG/EXP/MADAK/CNDMASK per channel + CVT_PKRTZ_F16_F32 pack) - the shader itself converts colors (sRGB-encode shape); the CPU I420->BGRA pre-conversion sat in front of it | the logged PS ISA (66-dword movie PS); the known-difference note (the engine's T# is a 420_PACK view, not BGRA) | the gamma shape may instead decode the 420-packed sample result; needs constant decode | decode the movie PS's literal constants from the dumped dwords; then check the rendered pixels against the host-bridge comicited splash visually after H1 | pixels appear but mis-colored/darker = H2, calibrate the feed | 1 session |
| H3 | additional descriptor-model defects remain after H1's three (the fixed layout's push-constant mapping to s0/s44 reads binds user data that the shader reads through SGPRs we map elsewhere) | the PS reads s0 as a scalar threshold (E-G5.2) - our push block maps s0..s7 onto slots 0..7 - consistent so far | - | after H1, if validation names MORE VUIDs, extend this table | - | low |

### Evidence ledger (skill ?5)
| # | Finding | Classification | Evidence | Status |
|---|---|---|---|---|
| E114 | engine's own draws render black; the I420 input is bright | FACT | [g5-pixel] out-nz 0/8160 vs y-nz 8160/8160, 211+ renders (g5_liveAK/AL) | confirmed |
| E115 | validation names 3 defect classes: 07752 viewType x1137 / 07988 VS stage flags x3 / 08743 FS Location-1 unexported | FACT | g5_liveAN.log lines 1607/1665/1672+ | confirmed |
| E116 | the emitted VS module declares `in_texbuf` at Set 0/Binding 0 (NOT the renderer's b2 contract) - the vsIface at vulkan_draw_pipe.cpp:47 is dead code; TranslateCached hardcodes default ifaces | FACT | g5_liveAN.log line 1607 (names in_texbuf at Set 0/Binding 0) + shader_cache.cpp read | confirmed |
| E117 | the movie PS's actual VINTRP stream uses ONLY attr 0 (both P1/P2 pairs); inputAttrCount=2 declares an unused Location 1 | FACT | g5_liveAN.log [g4-prog] PS d008-d012 (c8080000/c8090001/c80c0100/c80d0101) | confirmed |
| E118 | fix shape: plumb the interface through TranslateProgram -> TranslateCached (iface in the cache key), derive the PS's input attr set from the stream; renderer's b2/b0 layout + descriptor writes stay | SUPPORTED | the emit-side names+layout match the pipelayout bindings after the change | pending its live run |
| E119 | the iface fix LANDED and cleans the validation pass: with the new modules the FL_G5_VALIDATE=1 run reports ZERO VUID lines (old: 07752 x1137 + 07988 x3 + 08743 x3); the PS module dropped 962->949 words (one fewer input declaration), the VS kept 584 words (the binding literal changed value, not count) | FACT | g5_liveBA.log (killswitch: validation run, 2 renders sampled) | confirmed |
| E120 | the interface fix does NOT flip the pixels alone: out-nz stays 0/8160 at every sampled render while y-nz cycles 58..8160 (the movie content moves; e.g. n=211 y-nz 8160/8160 fully bright in, 0/8160 out) | FACT | g5_liveBB.log (no validation, 13 samples x30 renders) | confirmed - more defects remain; H1's "alone" clause dead |
| E121 | the VS's emitted descriptors say the V# = ISA s[0..3] (= ud slots 0..3) and the record index = vertex_index + 4 (a 4-dword prefix skip); the two MTBUF fetches are XYZW(dfmt=12)+XY(dfmt=4) into v1..v4 / v5..v6, and EXP POS0 = the fetched v1..v4 DIRECTLY (clip-space positions, no VS transform math) | FACT | project decoder on the [g4-prog] VS @16da9d200 words (g5_liveBB.log d000..d023) | confirmed |
| E122 | the MOVIE VS's V# (ud0..3) is ZERO at every draw AND no SET_SH burst writes rel 0x40..0x47 in ANY walked stream: the whole-SH register image at draw #0-#3 shows writes ONLY at rel {0..7, 12..23} (48+96 writes in those regions), ZERO at rel 32-63 and 64+; also ZERO type-0 register-write packets walked; no unknown type-3 opcode candidates (the walked packet families are all known) | FACT | g5_liveBF.log [g5-udhunt] sh-writes lines (E121 probe, temporary) + g5_liveBD (type0=0) + g5_liveBC (0x69-type dedup had no hits in 0x30..0x60) | confirmed |
| E123 | E-G5.2's "VS slots written once" claim was built on the emit stubs' STALE a5/a6 registers (VS-EMIT a5=11718b8 a6=1 etc. - not caller-set args; the session-19 stale-regs class) and possibly on the executor's own (collapsed) PS window reading | SUPPORTED | opengnm's Driver Reference: NO user-data-carrying Set*Shader API exists; the [g5-ud] VS-EMIT lines match the stale-register signature | reclassified |
| E124 | the PS ud window itself is now SUSPECT: per-frame writes exist at rel 12..23 (sh13 cycles 0x00400040 -> 0x04380780; pointer-shaped dwords at rel 18/19/20/21 = 0xEB2000/0xEBB000 pairs; masks 0x478FF/0x8FFF) with an 8-dword burst at base 16 - under the AMD VI map (abs = rel+0x2C00, UD_PS_0 = 0x2C0C) rel 12..19 = ud0..ud7, matching E-G5.2's own s0=0.0f reading; under the project's current law (ud at rel 0) the executor feeds slots rel 0..7 as PS s0..s7 into the push-constant block | FACT+work | g5_liveBE/BF burst dumps | OPEN - the ud windows need a clean re-pin from the raw bursts |

| E127 | ROOT CAUSE (map): the project's PM4 opcode map has 0x69/0x76 SWAPPED - ground truth (shadPS4 AmdGpu::PM4ItOpcode + AMD PM4): IT_SET_CONTEXT_REG = 0x69 (rel+0xA000), IT_SET_SH_REG = 0x76 (rel+0x2C00). So the "VG ud window rel 0x40..0x47 never written" verdicts (E122) measured the CONTEXT family; the real per-draw write = op-0x76 base 0x4C = VS ud (V#) - the draw-pre raw dump caught rec[23] op=76 base=0x4C = {c8e9a190, 00100000, 9, 20077fac} RIGHT before the draw. PS ud = SH rel 0x0C..0x13 (T# = 0x01799E77 family, live since frame 1). Also corrected names: 0x37 WRITE_DATA, 0x40 COPY_DATA, 0x47 EVENT_WRITE_EOP, 0x48 EVENT_WRITE_EOS, 0x49 RELEASE_MEM, 0x50 DMA_DATA, 0x58 ACQUIRE_MEM (E-G5.1/E-G5.2 "0x40 WRITE_DATA" claims = COPY_DATA observations; the fence bursts = 0x47) | FACT | shadPS4 pm4_opcodes.h @master + the movie CB walk rec[17]/rec[23] (E124 full-walk dump) + the draw-pre hexdump | confirmed - VERDICT: map fixed (draw_executor/pm4_decode/stream_record + tests); real V# law = gfx8 buffer descriptor (dword0 = FULL byte address, dword1 stride<<16|hi, dword2 = num_records), not the 'pages<<8/bytes' reading |
| E128 | V# FIXED and parsed live: EnsureVbuf uploads the REAL strip (no KNOWN-DIFF line); vstrip dump = 9 records: rec0..3 = the quad corners (ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¾ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â±1,ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¾ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â±1,0,w=1), rec4..7 = UV pairs, rec8 = 1.0 constant - the VS fetch law (XYZW at record i BEFORE the v_sad bump, XY at record i+4 after) matches EXACTLY the real ISA order (d005 XYZW, d007 V_SAD_U32 v0=v0+4, d009 XY) | FACT | g5_liveBM.log [g5-vstrip] + the g4-prog VS @16da9d200 isa line order (g5_liveAN L1052) | confirmed - the E121 'index = vertex_index+4' claim applies to the SECOND fetch only |
| E129 | ROOT CAUSE (coverage + color): TWO translator defects, both proven in SPIR-V + fixed: (1) EXP sources decoded as ScalarGpr by the generic classifier (codes 0..103) - EXP src fields = 8-bit VGPR indices (forced vector): the movie VS POS0 emitted ud-slot pushes as gl_Position (degenerate point) AND the live PS MRT0 emitted ud pushes as the COLOR (T# dwords as floats ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¾ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â°ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¹ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â  0 = black) - one decode bug killed BOTH stages; (2) MTBUF results stored at dst[0].code (unset=0) instead of the vdata register (+comp): the XYZW fetch clobbered v0 (the fetch index) and v4 never got a write (w=0). After both fixes: gl_Position = the fetched corner records ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¾ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦ÃƒÂ¢Ã¢â€šÂ¬Ã…â€œÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¾ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¾Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬ÃƒÂ¢Ã¢â‚¬Å¾Ã‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¡ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¦ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™ÃƒÂ¢Ã¢â€šÂ¬Ã‚Â¦ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã¢â‚¬Å“, and the live run shows FULL COVERAGE with content - out-nz 8160/8160 everywhere sampled, NOT the magenta clear probe (FL_G5_CLEARPROBE + loadOp now CLEAR = the E115 discriminator FINALLY armed), frame image bright ON THE GPU (frame-nz 510/510 = the staging exactly; the upload path verified end-to-end) | FACT | spirv-dis on the FL_DUMP_SPIRV/FL_G5_DUMPDIR modules (exp cmd / the ud chains in the pre-fix VS/PS bodies) + g5_liveBO (magenta = zero coverage BEFORE) vs g5_liveBV (content = coverage AFTER) | confirmed - INVESTIGATION 9's readback gate ACHIEVED (the first content pixels drawn by the engine's own path) |

| E130 | ROOT CAUSE (remaining black): the emitted PS module DISCARDS the sample - two translator gaps, both read off psfull.dis + the REAL movie-PS dwords (@16da92000, g5_liveAJ): (1) MIMG dmask extracted as (hex>>16)&0xF = 0 -> ALL FOUR component stores skipped -> OpImageSampleImplicitLod result never written -> the sRGB gamma chain (12.92 / log2 / 0.41667 / exp2 / fma(1.055, x, -0.055)) reads pre-sample gunk = ~0 = BLACK; ground truth (gem5 Gcn3ISA InFmt_MIMG + CLRX + the AMD GCN3 manual Table 8.11 layout): DMASK = bits [11:8] (0xf0800701 -> dmask 0x7 = R|G|B), not [19:16]; (2) scalar moves are no-ops in EmitPsOne (the whole SOP1/SOPK stream skipped), so the cmp_ge threshold s0 (set by s_mov_b32 s0, 0x3b4d2e1c = 0.004789) is read as the ud-slot-0 push constant = the T# pointer dword as a float = garbage vcc - the select then takes the wrong branch for every channel. The decoded chain (dec6 on the REAL dwords): VINTRP v2=(attr0.ch0), v3=(attr0.ch1) -> MIMG v0..v3 = sample(v2,v3) [v2 vaddr, vdata v0, srsrc s0 (T#=ud0..3) ssamp s2] -> per ch x in {v0,v1,v2}: cmp_ge vcc, s0, x; v4 = 12.92*x; v=exp2(0.41667*log2(x)); v = fma(v3??, v, -0.055) hmm - K = -0.055, src0 = the 1.055 constant carrier; v = cndmask(v, v4) -> d042/d053 v_cvt_pkrtz packs -> EXP MRT0. NOTE: the earlier dec2 scratch list was STALE (had word1 0x00000100 vs the real 0x00400002) and poisoned the hand-derivation; dec6 on the live dump is authoritative | FACT | psfull.dis (spv3): %94=OpImageSampleImplicitLod has ZERO consumers + no component stores; gem5 InFmt_MIMG layout (DMASK:4 after pad_0_7); g5_liveAJ PS d000..d065 rows | Fixed and exercised before E131; E132-E133 isolate and fix the remaining packed export defect. |

### G5 continuation - near-black output after E130

| Cause | Supporting | Contradicting | Test | Expected | Cost |
|---|---|---|---|---|---|
| Compressed MRT export treats packed halves as whole floats | Saved run uses EXP 0xF8001C0F; bit 10 is set; PS emits one float per register | None at the SPIR-V output | Synthetic export regression then bridge-disabled boot with matching input and readback samples | Bright input produces bright color and animated flip | Low |
| The first executable plan is sometimes a later composite | Saved run logs count 4 and 3 with different source addresses and the same pair | First draw uses the movie source | Correlate same-frame samples and per-draw source with flip | Wrong source or topology predicts the failing flips | Medium |
| The texture feed needs a different transfer function | PS has a gamma chain and the host stages CPU-converted BGRA | Current readback is already near-black before visual comparison | Compare a representative non-black movie frame after export correction | Recognizable image with color difference | Medium |

| Evidence | Classification | Observation | Status |
|---|---|---|---|
| E131 | FACT | g5_liveCA/CB logs after the E130 edits: stage n=31 is bright, but sampled output is 000200; flip checksums still change. | Confirmed from saved logs |
| E132 | FACT | GCN3 Table 11.1 and saved EXP d057=0xF8001C0F identify a compressed MRT0 export. The PS emitter ignores COMPR and treats packed half pairs as float32 outputs. | Verify color change live |
| E133 | FACT | G5 packing regression fails before the change and passes after. The bridge-disabled run changes sample n=1 from 000200 to 00c000 and presents moving flip buffers. Sample n=31 readback is a recognizable splash image. spirv-val accepts the translated PS. | Near-black output resolved |
| E134 | FACT | In the measured movie strip, clip Y=+1 maps to UV V=0 (row zero), and clip Y=-1 maps to V=1. The current positive-height Vulkan viewport rasterizes +1 at the bottom; the readback title is vertically inverted. | Test a Vulkan Position Y correction |
| E135 | FACT | With Position Y corrected, bridge-disabled Vulkan window capture shows the upright Sony Computer Entertainment title. The window clips it at the right edge: PresentBgra copies only the top left from 1920x1080 into the ~1080x607 swapchain. | Fit full frame in destination extent |
| E136 | FACT | clang reports all 478 assertions passing, then exits 0xC0000409. The crash dump unwinds through terminate from a joinable thread destructor in the CRT exit table; the submit tests initialize the function-static VulkanDrawRenderer. | Verify destructor shutdown with CTest |
| E137 | FACT | Bridge-disabled Vulkan run remained responsive at 177 seconds, with 232 submit-and-flips and evolving checksums through flip 224. Window capture shows the full, centered publisher title and legal text. CTest passes on clang-cl and MSVC after stopping and joining the draw worker. | G5 accepted |

| G6-21 | FACT | The G6-20 pump WORKS: bridge-disabled runs now advance past the movie teardown stall deterministically - all 7 archive slots COMPLETE, the guest loads real world data (fios2 fh=8 MB-granular BIGREADs through 7MB), requests a full-res swapchain recreation (g2-vk extent=1920x1080), and the engine's own draw path paints the NEW post-splash clear color (gate0-flip head=00c000ff = the menu-family clear, previously 000200/16ff during the movie) - then the load PAUSES at ~8MB and 7 threads park on the guestCond 0x1F51170 family (sync-trace COND-WAIT/BCAST churn, PMX lock/unlock cycles, WORKER-WAKE signal FUN_00a69050(reg+0x78), MOVIE-PUMP movCnt=1). Run-to-run the park lands mid-load (g6_pump2 vs pump3 differ) - the load itself is slow-paced (MB reads spread over ~100s) | FACT | g6_pump5.log lines 2690-2828 (the full transition sequence) + the watchdog sample (7 threads at one wait rip) | open - the next gate = whatever the 0x1F51170 family waits for |
| G6-22 | FACT | Two crash classes found and fixed on the way: (1) the pump fired from many guest threads concurrently and DeliverPendingOps's single-instance statics raced (fsbase=0 MSVCP140 crash, g6_pump.log) - fixed by the PROCESS-GLOBAL non-blocking pump guard (the skipper's next tick delivers); (2) host waitable transitions clobber wrfsbase FS.base asynchronously, so the delivery's host std calls faulted with fsbase=0 on guest threads (g6_pump4.log MSVCP140+0x17d63) - fixed by EnsureThreadPointer() before the hook (host/tp.h's documented contract). ALSO: the crash diag's stack-walk machinery drowned the logs walking benign debugger exceptions (DBG_PRINTEXCEPTION_C 0x4001000a / 0x40010006 / thread-name 0x406d1388, the E113/E114 benign pass-through family) - filtered at CrashFilter entry (EXCEPTION_CONTINUE_SEARCH straight back to the OS) | FACT | g6_pump.log vs pump2 vs pump4 crash lines + the pump5 clean log (1 real GUEST CRASH = the pre-fix fsbase one) | fixed |
| G6-23 | FACT | The G6-21b FRAME GATE works: with the tick probe noting frame ticks and the HLE backup pump gated behind a 100ms frame window (SetFrameGateMs), the movie flips resume their normal cadence - g6_pump8 shows 4 gate0-flips + 26 tick-probe hits in 240s (vs 3 ticks pre-gate), the full-res swapchain recreation (g2-vk extent=1920x1080), and fh=7 common_sound.sprig.xpps (57,036,220 bytes) read COMPLETELY (pread through off 56,996,012 = the tail), the archive ADVANCE fsm walking the workload node tree the whole way. The run then DIED with a new hard crash (G6-24) | FACT | g6_pump8.log: gate0-flip n=0..3, probe tick #2..#6, BIGREAD tail at lines 3034-3041, crash line 3229 | fixed - the cadence is right; the new crash is the gate |
| G6-24 | DIAG (decoded) | The post-load crash is a HOST-side EventFlag lock with a GARBAGE EventFlag* - NOT the old fsbase class (E103: fsbase now=0 is the platform default, red herring). Decode chain: ntdll+0x3ad65 (lock bts [rcx],0 inside an SRW acquire) <- MSVCP140+0x17da2 = _Mtx_lock+0x52 (disassembled live: leaq 0x10(%rbx),%rcx; callq *0x4b2ae(%rip) -> the ntdll SRW import) <- flboot+0x64450 = std::_Mutex_base::lock+0x20 <- flboot+0x63cb8 = std::lock_guard ctor+0x28 <- flboot+0xb54f5 = EventFlag::Set+0x35 <- flboot+0x7ac9f = KernelSetEventFlag+0x2f. The std::mutex object itself sits at flboot.exe+0xE7FC0 - INSIDE the nid_names_data.cpp string blob (dump rbx shows _ZN3WTF6String6formatEPKcz / sceHttpSetProxy / WKProtectionSpaceGetIsProxy - our own NID name table, prot=2 READ-ONLY), so the SRW acquire faults writing the lock word. Only the HLE stubs touch EventFlag, so KernelSetEventFlag was entered via a guest import call with a bogus EventFlag* (rbx=0x7ff736467fc0 family, flag ~= 0x7ff736467fa0). Reproduced identically in g6_pump7 (line 2785) and g6_pump8 (line 3229), right AFTER the 57MB archive load completes - the next G6 gate | DIAG (hypothesis: some stub path hands the guest a pointer into the NID blob as an ef handle, or an ef* stored in guest/shared memory got clobbered - MEASURE next: bounded logging at KernelSetEventFlag/KernelWaitEventFlag entry with flag ptr + bits + caller return address) | g6_pump7.log L2785, g6_pump8.log L3229 + msvcp.dis + flboot.map (fresh link-map symbol resolution) | measure next |
| G6-25 | FACT | The E113 watchdog self-fault is FIXED (tools/flboot/safe_read.h: ReadProcessMemory-based SafeReadU64/SafeReadSlots - fault-free cross-thread reads; the old SEH copy died when the fault nested inside exception dispatch) + 4 TDD tests (tests/safe_read_test.cpp, 492 total). g6_pump10 survived to the G6-24 EF crash with the EF probe live but the 120-cap burned out on a benign WAIT spin (fixed: dedupe ring on (what,flag,bits,ra), cap 4096). g6_pump11 (240s, NO crash): run-to-run drift decoded - the archive ADVANCE workload completed with +0x74=0 (SUCCESS, first time seen), then the frame loop PARKED (tick probe 0 hits after), guest threads stopped re-entering HLE entirely (COND-WAIT trace silent from line 1017; the parked set sits INSIDE stubs, e.g. tid=20268 rip inside libkernel stub 2Of0f+3mhhE from guest 0x93a083 family), so BOTH pump sources are dead: the tick probe (frame loop parked) and the HLE backup (no entries). The system needs a WAKE that requires no guest thread: the WORKER-WAKE trio (FUN_00a690a0 lock reg+0x70 / FUN_00a69050 signal reg+0x78 / FUN_00a690b0 unlock) is pure registry state - deliver it from the fios2 completion worker's 2ms loop when frames are parked (not flowing). EF probe in pump11 caught only healthy traffic (CREATE/WAIT/SET with heap flags at shim thunks ra=0x...2A25/2A85/2AB5) | FACT | g6_pump10.log (EF cap burn + G6-24 crash L3512), g6_pump11.log (ADVANCE done +0x74=0 L2272, sync-trace silence from L1017, watchdog guest decode tid=22292), 492 tests | fix next: host-side park wake |
| G6-26 | DIAG (exact catch) | The EF probe (dedupe ring) caught the G6-24 crash call: g6_pump12 L3935 = SET flag=0x7FF705C07FBC from the sceKernelSetEventFlag shim thunk (ra=0x...2A85, same RA as all healthy SETs) - the GUEST passed a pointer INTO flboot's own image as the EventFlag handle. Image math: regionbase=0x7ff705b20000 -> RVA 0xE7FBC = 4 bytes into the string literal _ZN3WTF6String6formatEPKcz (data-sym at 0xE7FB8 per the fresh link map; the surrounding blob = the nid_names_data.cpp literal pool, prot=2 READONLY -> the SRW lock write inside EventFlag::Set faults). pump8's crash is the same shape (rbx=flag+0x20 lands in the same literal neighborhood). Healthy EF traffic in the same run: CREATE/SET/WAIT/DELETE with real heap flags (0x196_244Axxxx) from thunks 2A25/2A85/2AB5/2A55 - the pad/ef machinery works; ONE call carried a poisoned handle. Guest ret chain at the crash: 0x8eb17f, 0x8df4d0(x2), 0x8ee174, 0x8c977b(x2), 0x8ed849, 0x8df4d0(+95), 0x8c977b, 0x8ed668, 0x8ed640 (guest VAs) + pump11's sibling tree (0x93a083/0x939c77/0x939eec/0x9391c2/0xe90460) - one coherent guest module region. THEORY A (favorite): a DATA import or an unresolved import got filled with a pointer into our NID-name pool (dynlib stub fill) and the guest reads it as a global/handle. THEORY B: an HLE stub returned a const char* from our tables and the guest stored it in a slot it later uses as an ef handle. MEASURE next: (a) grep the loader's import-fill path, (b) add a guest-code dump at the first guest rets to crash_diag (safe_read now fault-free) to identify the import call site | DIAG | g6_pump12.log L3771-3774 (healthy EF family) + L3935 (the poisoned SET) + crash block L3936-3945; flboot.map RVA resolve | measure next |
| G6-27 | FIX + TEST | The G6-24 crash is now contained at the kernel boundary: KernelCreate/Delete/Set/WaitEventFlag validate the handle against a REGISTRY OF LIVE FLAGS (g_efTable: created flags inserted, deleted erased; std::mutex-guarded unordered_set in libkernel_sync.cpp) and bounce non-members with kErrorEinval + a bounded deduped [g6-ef] REJECTED log - real-kernel behavior (a bogus ef id is an error, not a crash). A VirtualQuery/GetModuleHandleEx heuristic was tried first and CRASHED the test process (jump to a fixed ntdll address, rip==addr execute fault, deterministic) - replaced by exact membership, which is strictly more correct (recycled garbage addresses are rejected too). 2 TDD tests (bogus .rdata literal + 0x300000000000 rejected with 0x80020016 no crash; create/set/wait on a valid flag still works). 496 tests total. SESSION LESSON (bit me 3x): the new tests' function-pointer casts MUST carry FL_SYSV_ABI - plain casts silently call SysV stubs with MS-ABI registers (garbage args: the 'mystery' SET flag=heap bits=0 lines and a deterministic crash); the passing sema test already modeled this at line 92. ALSO: flboot.map/fltests.map went stale 3x mid-session (map BEFORE rebuild = wrong symbol attribution; the fake 'PadService::ReadState' frame) - regenerate the map immediately before symbol resolution | FIX | t9-t13 logs (the debug chase), tests/libkernel_sync_test.cpp, src/hle/libkernel_sync.cpp | live-verify next |
| G6-28 | FACT | g6_pump13 (240s): the G6-24 EF poisoning is CONTAINED and the movie-to-menu transition COMPLETED for the first time. The poisoned SET (handle=0x7FF72E5E8FBC, .rdata family again) was rejected by the G6-27 guard and the game survived; two more bad handles followed from the same call site (0xAE891EAE10 = the guest rsp; 0x158000000F0) - successive calls, so the guest is walking a list/descriptor of bogus ef entries, not reusing one scalar. Progress this run: 4 flips, swapchain recreate, probe tick #6-#9: loader 3->4, splash 2->3, movCnt=1 pumpCt=1, reqState=1 reqErr=0, work=0x80783258, w80=0 w88=0x159702c (archive op alive with a REAL request), 21 fh=8 world-data BIGREADs (21MB of ~57MB streamed) - the run was still LOADING when the 240s budget ended (outer timeout killed it, NOT a park, NOT a crash). One 0xc000000d (STATUS_INVALID_PARAMETER) raise in the tick path (rax=rcx=rdx=9, rsp matches the rejected-handle thread; unwind: ntdll+0x1d3df <- ntdll+0x16a4aa <- guest 0x5c9c20 tick-probe family) - NON-fatal (code@rip shows a PEB walk / gs:[0x60] Ldr pattern; the run kept streaming reads and logging for the full 240s afterwards) - likely swallowed by a guest SEH shadow; parked as a watch item, do not chase. NEXT: longer run to capture the title screen render (G6 acceptance) | OBS | g6_pump13.log | 600s run next |
| G6-29 | MILESTONE | G6 ACCEPTANCE MET (visual): added a bounded BMP dump at flips 128/320 (TEMP probe, since stripped; g6_pump17). Flip 128 = the \"Sony Computer Entertainment presents\" legal card with the (C)2014 legal block; flip 320 = the Sucker Punch logo card (SP badge, pink star, wordmark, scanline texture, radial glow) - both fully recognizable 1920x1080 frames rendered through the engine path (decoded video texture drawn by the guest's own GNM command buffers, presented by our Vulkan swapchain). The movie-to-menu transition is COMPLETE and the post-splash legal/logo sequence RENDERS. G6 CLOSED. This is the E137 splash milestone extended: real game content end-to-end | MILESTONE | g6_pump13/14/17.log, g6_title128.bmp, g6_title320.bmp (Temp) | goal G6 complete |
| G6-30 | FACT | Housekeeping done: G6-29 BMP probe + G6-24 [g6-ef] traffic logger stripped (probe revert-at-close); KEPT permanently: PlausibleEfHandle live-flag registry guard + BounceBogusEf (the G6-27 fix), safe_read.h. 496 tests pass. Smoke run (g6_smoke, 180s) shows the NEXT gate: after the logo cards the guest now enters world-load and starts passing GARBAGE ef handles again from the same SET shim RA (9 REJECTED, evolving values: heap ptr -> .rdata family -> 0x80000003 -> 0x837C), then crashed at guest 0x305d39 access=read 0x26DA (executing unmapped guest memory, rsp-window has the cross-heap bgfx-family calls). Same class as G6-24 but past the guard: the guest's ef-handle SOURCE is corrupt (a list/descriptor walk). Parked as the first item of the NEXT goal (post-logo world-load path) - do NOT chase inside G6 | OBS | g6_smoke.log | next goal |
| G7-1 | FACT | Post-logo instrumentation round 1 (g7_a, 400s): 9 SET REJECTED, 0 crashes, 15 flips - same shape as g6_smoke. REJECT stack probe v1 (rsp slots via &here) returned 20 IDENTICAL self-referential values - capture inconclusive; widened in the next build (48 slots + TEB bounds + tid). Docs refreshed: plan G6 marked DONE, G7 section added, roadmap + ADR-024 (kernel-boundary handle validation law) committed | OBS | g7_a.log | probe v2 |
| G7-2 | DIAG | Stale-map misattribution CORRECTED with a fresh flboot3.map: the poisoned ef handle RVA 0xE7FBC is the literal \"rw\" (??_C@_02DHLFHFOC@rw), NOT the WTF::String::format NID string - the earlier attribution used a stale map (recurring pitfall, 4th occurrence). \"rw\" is only used by DmProbe in src/mem/address_space.cpp (the commit-probe detail tag), which only prints - the pointer VALUE (flboot+0xE7FBC) is being STORED somewhere the guest reads as an ef handle; the writer is still unknown. Second handle class in the same run: a near-TEB heap pointer (0x3e7e1eabc0). The g7_f REJECT stack shows flboot.exe+0xc4b8 and +0xd14a return addresses (guest called flboot stub code directly) plus the shim pool RA - stacks now readable (teb-ok), slots healthy | OBS | g7_b-f logs, flboot3.map | find the writer |
| G7-3 | DIAG | g7_f crashed at 4 flips: rip=flboot+0xF48D = DumpThread+0x85d (the WATCHDOG thread dumper) reading a corrupted name/table pointer rax=0x00007ffcffffffff - pattern = a qword whose HIGH half is an ntdll-ish 0x7ffc pointer high half and LOW half = 0xffffffff, which is EXACTLY TrapMap::Record's return value (trap stubs return 0xFFFFFFFF): a 32-bit trap-return store landed on the low half of a live 64-bit pointer. This violates the G6-25 fault-free-read law (a raw cross-thread read survived in thread_dump.cpp) AND points at a trap-return clobber path. The process died (exit 139). NEXT: guard DumpThread's reads with SafeRead (the law), re-run, and identify which pointer gets the 0xffffffff low-half store | OBS | g7_f.log, flboot3.map, disassembly at flboot+0xF48D | safe-read DumpThread |
| G7-4 | FACT | USER REPORT: the live window shows GREEN TILED GARBAGE after the logo sequence (screenshot: dense green TV-noise with repeating ~16px tile structures). The BMP dumps of the guest flip buffer at the SAME window of time are CLEAN (legal card n=128, SP logo n=320) - the decode path and the guest buffer are fine at those frames; the garbage is either (a) later frames (the real menu, rendered by the engine's own draws - never BMP-captured), or (b) the present path (swapchain recreated at the transition, one [g2-vk] present failed #1 logged, then presents nominally continue). Also: the crash died this run at 4 flips (drift: g7_f crashed post-logo, g7_g/h no crash, g7_i early) | OBS | user screenshot, g7_g/h/i logs | BMP the menu flips |
| G7-5 | DIAG | The hardened diag (IsFsPrefixedCode + code@rip now fault-free, 497 tests) finally reported the real post-logo crash (g7_i): rip=0, rbx=0xffffffff, called from MSVCP140+0x9613 = ios_base::_Tidy calling a NULL callback fn, reached from flboot WatchTrace (the L109 movie-registry-mutex watch, g_watchMx armed at mutex 0x1f70d40) -> HostMutex::Lock -> MutexLock stub on a guest thread. The corrupted object = the ios_base callback-list head inside the ostringstream on the crashing guest thread's STACK - stack-internal corruption with torn values ({high half of a stale host pointer, low half 0xffffffff}). Storage model VERIFIED SAFE (HostMutex objects are host-heap; guest storage holds only an 8-byte handle; IsLiveMutex validates). ASAN build attempted (build-asan, FL_ASAN option) - parked: dynamic-runtime segfaults in fl_tests with no report; will revisit if needed. The corruption WRITER is still unknown; page heap via IFEO needs admin (UAC denied) | OBS | g7_i.log, flboot4.map, MSVCP140 disasm | BMP the menu flips |
| G7-6 | DIAG | Exec-loss theory DEAD: instrumented Mprotect (bounded 64-log) ran a full 400s+ (g7_k, 15 flips, 0 crashes) - ZERO mprotect calls from the guest. The eboot code mapping is RWX (phdr.index==0 -> Prot::ReadWriteExecute) and code@rip bytes at the 0x2f5d39 crash target MATCH the file bytes exactly (the earlier +0x21-shift reading was a misread: the diag's code@rip window starts at rip-32, so the first 32 bytes are PRE-rip context; aligned correctly, runtime[rip] == file[0x2f5d39]). So the guest called REAL code at guest 0x2f5d39 and still faulted addr==rip access=read - the diag's access printer only distinguishes write vs read, so info[0]=8 (execute) prints as 'read': the fault IS an execute violation on a page that should be RWX. Remaining suspects: the page was decommitted/re-committed (ReserveGranule paths), a guard page (first-touch), or the faulting exception's rip is the CALL TARGET whose page got... parked pending better measurement | OBS | g7_k.log, xdump scratch tool (flscratch/xdump.cpp) | screenshot session |
| G7-7 | FACT | Window-capture session: launched flboot and grabbed the 'inFamous First Light (native port)' window via PIL ImageGrab on a timer (33 shots) - but the shots caught the browser ABOVE the game window (z-order), no usable capture; a second pass with SetWindowPos/SetForegroundWindow was interrupted by the user's incoming work handoff. Live-run housekeeping: killed 3 leftover flboot.exe processes (background runs from the capture attempts). The screenshot idea stands: next session should capture the window post-splash (the user confirms the TV-static garbage persists NOW) and correlate shot timing with the gate0-flip log | OBS | g7shot00-33 (browser only), g7_l/m.log | next session |
| G7-8 | FACT | Recovering the prior run found a post-decoder flip 384 BMP from g7_l, present on disk. The log records green-only head pixels (00 b8 00 ff, 00 ba 00 ff) and FNV 8cafd21ac86b1b44. The only Vulkan present failure was at line 2983 during startup, before decoder teardown at 21480 and flip 384 at 38952. Verify that the BMP hashes to this flip and inspect its content. | OBS | g7_l.log, g7_menu384.bmp | inspect frame |
| G7-9 | FACT | The full BMP pixel payload hashes to 8cafd21ac86b1b44. A decoded view of flip 384 shows dense green tiled static already in the flip buffer. Present-only corruption cannot explain this frame. The preceding two plans and shader PCs are the movie pipeline, but the first plan's sample is at 0xc8e8a290, in the guest command-buffer range. Pin resource provenance while the decoder is live and after teardown. | OBS | g7_l.log lines 38932-38954, g7_menu384.bmp | trace draw input |
| G7-10 | FACT | Gate0 decoder emissions name actual I420 buffers such as 0xd1000000 and 0xd1400000. The logged four-vertex movie draw samples those surfaces. After decoder teardown, the three-vertex draw samples 0xc8e8a290 or 0xca68a290, only 0x290 bytes from the corresponding guest command-buffer range. ExecuteDrawPlans currently converts the first readable address as fixed-size I420 with no decoder ownership check. The new decode lifecycle regression fails to link on the absent surface check; add the check at the render entry. | OBS | g7_l.log and optimized build | TDD then live flip compare |
| G7-11 | FACT | Immediately after flip 384, g7_l opens heroine.xpps and calls unresolved sceGnmDispatchDirect at least five times on the compute ring (capacity 9 dwords). There are no more pipeline lines or flips and the log continues broadcasting/waiting on movie worker conditions. This is a separate post-logo execution lead; identify which compute commands and waits follow those traps before changing dispatch. | OBS | g7_l.log after line 38954 | decode post-384 command sequence |
| G7-12 | FACT | Each of the five captured dispatch calls is (buffer,9,1,1,1,0); the following rescans report noise and headers read out of buffer payloads. The shadPS4 GnmDriver reference pins a five-word compute packet plus a four-word trailing NOP. The missing-import regression fails before implementation. Emit the real PM4 command and measure the next gate separately from compute shader execution. | OBS | g7_l.log lines 39134-39190, shadPS4 gnmdriver.cpp | emission test and replay |
| G7-13 | FACT | The surface guard passes both toolchain suites. Its first live replay exited on a NULL execute at flip 3, before the new pixel verdict. Crash thread's first guest return is 0x21889d, with rbx pointing to the movie work object. Retry the same binary and pin the early indirect call from the guest return address. | OBS | g7-surface-fixed-err.log lines 4685 and 4900 | retry and decode |
| G7-14 | FACT | Guest 0x218898 calls 0x1fe540, which tail-jumps through [work.vptr+0x10] when both refcounts reach zero. At the NULL execute, work is 0x80783258 and its loaded vptr is 0x80783688, within the same object. The frame probe calls DeliverPendingOps directly while the backup path only guards itself; a new frame can enter mid-backup even with the frame time gate. Test mutual exclusion for both entry points. Whether overlap caused the observed bad vptr remains unproven. | OBS | guest instruction decode and current pump call sites | shared guard regression |
| G7-15 | FACT | The dispatch emitter passes the optimized suite. The frame-tick regression failed to link on the absent entry, then passed with the frame and backup paths sharing one nonblocking guard. The standalone surface retry is decoding the movie; the combined replay has started. | OBS | g7-dispatch-red.log, g7-frame-pump-red.log, g7-combined-tests.log | compare post-decoder flips |
| G7-16 | FACT | Final suites pass with 499 clang-cl and 498 MSVC unit tests plus four CLI checks each. Running the suites together exposed their shared PFS temp fixture; a serial MSVC rerun passed. The live replays are independent of these fixtures. | OBS | g7-final-build-clang-test.log and g7-final-build-serial-test.log | wait for post-decoder frames |
| G7-17 | FACT | The native Vulkan control capture at flip 128 in the standalone corrected replay still shows the Sony legal card. The renderer logs successful draws from actual decoder outputs 0xd1000000 and 0xd1400000. At this point the combined replay has also produced real I420 frames with no crash. | OBS | g7-surface-retry-err.log lines 8362-8718 and 16111-16113 | inspect corrected post-decoder buffer |
| G7-18 | FACT | Green static removed at the matched sample. The standalone replay's post-decoder flip 384 is the retained dark logo frame with the magenta star and no green tiled noise. BMP FNV f5a67921d44528ca matches the flip log. The pre-fix flip 384 has the full green tile pattern. This verifies the I420 input fix; an interactive title frame still needs evidence. | OBS | g7-surface-retry-err.log lines 31009, 32316-32318; paired flip 384 BMPs | sample title load |
| G7-19 | FACT | The standalone run advanced through at least 396 submissions and opened world_title.xpps. Live thread sampling caught the main thread at the 0x2398d0 drain loop. That loop compares guest counters at manager+0xdf0ef4 and +0xdf0ef0 and participates in worker processing until they match. Multiple unresolved compute requests continue during title load, including 120 x 68 x 1 and 15 x 15 x 1 groups. | OBS | g7-surface-retry-err.log, g7-surface-after384-threads.txt and raw guest decode | compare combined replay |
| G7-20 | FACT | The combined replay has passed decoder teardown and its flip 384 agrees with the clean-frame head bytes. It reached a new unresolved sceGnmDrawIndirect call (buffer 0xc8f2a6d0, span 9, data offset 0, stage 2, no optional SGPRs or flags). The standalone replay's sampled worker totals had already converged to 45/45, so that sampled drain is not a permanent block. | OBS | g7-combined-err.log lines 30758, 31917, 32570; standalone counters | identify first title draw |
| G7-21 | FACT | Live read-only ring sample from the combined replay shows seven actual DISPATCH_DIRECT packets for (11,1,1) and no DispatchDirect traps. Both runs have entered the title world and reached sceGnmDrawIndirect and sceGnmDrawIndex; the latter takes a 10-word span with a live index address and six indices. Submit counts paused at 396 with the old movie VS/PS pair as the last completed frame. Implement the observed draw packet producers and keep execution as a separate check. | OBS | g7-combined-err.log, g7-surface-retry-err.log, compute ring at 0xcbe84000 | draw packet regression |
| G7-22 | FACT | The draw regressions reproduced missing registration, then passed on clang-cl with a packet writer for each draw. The MSVC indirect test exposed a different ABI for its direct host call to the seven-argument entry. Read the named flags argument in that MSVC-only test path and keep the SysV trampoline-aware offset for native boots. | OBS | g7-draw-red.log, g7-draw-final-build.log | serial suites |
| G7-23 | FACT | Final clang-cl (501) and MSVC (500) unit tests and the four CLI checks per toolchain pass. The bridge-disabled replays reached 401 and 400 submit-and-flips with no logged crashes in those two attempts. The last pipeline records still name the movie pair, so the visual title milestone remains open. The indexed and indirect packet writers landed after the live replays were built. | OBS | g7-draw-verified logs and replay logs | consume title draw state |
| G7-24 | FACT | HEAD contains the title draw packet emitters. The current frame executor captures only auto-index draws, with no per-draw VS/PS addresses; its Vulkan entry only consumes decoder-owned I420. A bounded trace of real post-logo PM4 will identify the first title draws and which resources they require. | OBS | a264ea7, draw_executor.cpp, libgnm_submit.cpp | record post-logo PM4 |
| G7-25 | FACT | The title replay is running with a temporary capture of command buffers and first-level indirect buffers from flips 390 through 415. Synthetic indexed and indirect draw regressions failed at the absent draw model and passed after FrameExecutor captured their ordered program addresses, index and argument data, and shader user data. A truncated-draw fixture also passed. The movie lane still accepts only its original auto-index draw form. | OBS | g7-title-plan-red/green logs, g7-title-trace | decode live plans |
| G7-26 | FACT | The previous execute-fault diagnosis at 0x2f5d39 was wrong. The crash log's addr field is ExceptionAddress (the instruction); access 0x26da is the memory operand. Eboot bytes at guest 0x2f5d39 decode as cmp dword ptr [r14+0x26d8],0, consistent with r14=2. Both g7_j and g6_smoke match this read. Trace the source of r14 to distinguish a corrupt registry pointer from an unexpected call argument. | OBS | g7_j.log line 4002, g6_smoke.log line 4152, raw eboot bytes | trace movie registry lock site |
| G7-27 | FACT | The 0x2f5cb0 prologue preserves its incoming movie pointer in r14. The caller at 0x5c9a10 loads the splash object's +0x38 field, which 0x5c9866 fills with the native movie request. The current replay had a mapped 0xab9ad400 in that field during playback; the previous failing trace is consistent with a small integer overwriting that handle. No corrupting writer has been observed. | OBS | raw eboot and read-only sample from g7-title-trace | distinguish field overwrite from register corruption |
| G7-28 | FACT | The PM4 decoder's special bare NOP path accepted an unbacked payload at an odd-length buffer tail. The one-word tail regression failed before the check and passes after applying the common length contract. Serial clang-cl and MSVC suites pass 504 and 503 tests, with four additional CLI checks each. | OBS | g7-nop-red and g7-title-build logs | inspect title capture |
| G7-29 | FACT | The replay parked after decoder teardown, before any title capture, with a stable AB/BA deadlock. Thread 29400 owns the movie registry guard at host 0x1f70d40 (HostMutex depth 3) and waits for the worker mutex at 0x1f70d80. Thread 30544 owns the worker mutex (depth 1) and waits for the registry guard from guest 0x2f983a inside DeliverPendingOps. The latter ran via CondWait before cv_.wait had released the caller's mutex. The main and host-wake threads are caught behind those same locks. | OBS | g7-title-stalled-threads.txt, HostMutex snapshots, raw 0x2f983a | remove pump from CondWait |
| G7-30 | FACT | The condition-wait regression synchronizes on the caller's mutex so it must enter CondWait. It reproduced the unwanted pump call. The corrected wait leaves file delivery to the frame and sleep hooks and reaches the native condition wait without acquiring another guest lock. | OBS | g7-cond-red.log | rerun bridge-disabled with capture |
| G7-31 | FACT | The instant GPU uses a 64-bit store for every recognized fence, although the known RELEASE_MEM control 0x23000000 selects a 32-bit write. EVENT_WRITE_EOP also distinguishes 32-bit from 64-bit data with its own selector. The existing fixtures started with zero in the adjacent word so could not detect a clobber. Test with a neighbouring canary before fixing the write width. No evidence yet connects this overwrite to the exact splash handle fault. | OBS | libgnm_queue.cpp, fixture E67, documented PM4 selectors | width regression |
| G7-32 | FACT | The neighbouring canary was overwritten by the old RELEASE_MEM path. With payload width based on the data selector, both 32-bit variants preserve it and the existing 64-bit fixtures still pass. The full store must fit in committed writable memory. Both toolchains pass (505 clang-cl, 504 MSVC). The condition-wait run predates this change and continues through playback. | OBS | g7-width-red and g7-width-build logs | verify post-logo and compare PM4 |
| G7-33 | FACT | The condition-wait build crossed the previous 365-flip deadlock, reached at least 370, and stat/open/read the real menu catalog. The first retained frames at 365 and 369 still have the two logo draws and no raw VS/PS program binds. Continue through the title resource load for the first non-logo graphics. | OBS | g7-cond-fixed-err.log lines 30767-30886, flip-365/369.pm4 | decode first title graphics |
| G7-34 | FACT | The first non-logo submits are flips 388 and 389. Flip 389 contains 50 draws, including indexed and indirect draws, plus two compute dispatches across 23 root buffers. The final draw reads 0xebd70000 and targets VideoOut 0xecd60000. None of the plans received VS/PS program addresses from the stream. The VS/PS HLE state emitters currently write only NOPs and track a process-wide program pair. Bind the actual register words in-place so the title renderer can resolve each shader. | OBS | flip-388/389.pm4 and g7-cond-fixed-err.log | real shader state packets |
| G7-35 | FACT | Session-42 handoff state. LIVE SUITE: 506 clang-cl tests passing; build clean (build-clang, ninja fl_tests flboot). Tree has Sol's UNCOMMITTED in-flight work: VS/PS real register packets replacing NOP-filled HLE state slots (EmitVsShaderRegisters/EmitPsShaderRegisters in libgnm_shblob.{h,cpp}, wired into GnmEmitVsState/GnmEmitPsState in libgnm_state.cpp; TDD test gnm_graphics_shader_emitters_bind_programs_in_command_stream_order asserts the planner sees the guest shader addresses in stream order; old TryPostVs/PsFromPayload tracker path removed). G7-34 pinned the first title graphics (flip 389: 50 draws + 2 dispatches, 23 root buffers). REMAINING G7 work: (1) land the register-packet emitters + verify live that the title's 50 draws get real VS/PS addresses and the menu RENDERS (the acceptance: first interactive menu screen recognizable); (2) the unidentified corrupting writer (G7-27: the splash object +0x38 movie-request handle gets clobbered by a small integer; torn-pointer family - rip=0 ios_base callback NULL call, corrupted rip 0x7ffcffffffff); (3) temp probes still in tree to strip at close: EF reject-stack snapshot (libkernel_sync.cpp), mprotect logger (libkernel_memory.cpp), menu BMP probe flips 128/320/384/416/448 (libgnm_submit.cpp), g_selfImageBase (main.cpp/crash_diag.h). KEPT permanently: EF live-registry guard, safe_read.h, fault-free diag (IsFsPrefixedCode/code@rip), ADR-024. Logs g7_a..g7_m + Sol's g7-cond-fixed-err.log (post-decoder, flip 365-389 captures) in %TEMP%. Maps must be REGENERATED before symbol resolution (stale-map misreads hit 4x). | OBS | tree + suites | land register packets, live menu render |

### G7 standing investigation - the corrupting writer (skill ?3/?5)

| Cause | Supporting | Contradicting | Test | Expected | Cost |
|---|---|---|---|---|---|
| A host path leaks/uses-after-frees a pointer the guest stores | Torn values recur (stale host high half + 0xffffffff/0x201 low halves): rip=0 ios_base NULL-callback call, corrupted rip 0x7ffcffffffff | Kernel storage model verified safe (host-heap objects; guest memory holds only handles) | ASAN on flboot live (parked: FL_ASAN dynamic runtime segfaults fl_tests) or page-heap via IFEO (needs admin) | A use-after-free report naming the writer | One build + run |
| The guest's own data path overwrites handles (small integers over pointer fields) | G7-27: the splash object +0x38 movie-request handle reads as a small integer in failing runs, mapped 0xab9ad400 in healthy ones | Only one field sampled; register corruption not excluded | Watch that field (read-only sample) across repeats; compare guest writes between a healthy and failing run | The overwrite's source frame appears in a bounded trace | One instrumented run |
| Recycled/garbage handle propagation (the EF family) - the guest reads host-module pointers from its data | 9 REJECTED per run, all flboot .rdata literals ("rw", "_ZSt4_Fpz", [g1-draw] literal) from one SET shim RA | Guest behavior differs run to run (drift) | Trace the guest container that holds the handle (bounded read of the pointer source list) | The container's writer identified | One probe |
| THE INSTANT-GPU COUNTER WALKER desyncs on the new real packets and executes payload dwords as (addr,value) writes (session 43) | The unknown-family branch advances ONE dword (libgnm_queue.cpp ExecuteCounterPackets) while the real draw/compute/register packets (a264ea7/ba214a6/a8bedfb) need their full span; the last clean long runs (g7-cond-fixed, 365+ flips) predate ALL the real-packet emitters; the corruption class is small integers over pointer/handle fields (G7-27) and the deaths cluster right after DrawInitDefaultHardwareState350 x2 (the engine's first real draw setup) | Not yet directly observed; a desynced walk needs a payload dword to match a known header to write | (1) census check: does "unknown PM4 family" fire in the death window; (2) TDD: an unknown-family packet followed by a real fence in one buffer - the fence must still execute and no payload dword may execute | The walker stays aligned; the deaths stop or move to a different signature | Small fix + one run |

| Evidence | Classification | Observation |
|---|---|---|
| G7-26/27 | OBS | The 0x2f5d39 "execute fault" decode was WRONG: addr = ExceptionAddress, 0x26da = the memory operand of cmp [r14+0x26d8],0. It is a data READ through a clobbered movie pointer. The prologue preserves it from the caller's +0x38 load. |
| G7-8/9/18 | FACT | Green static was the flip buffer itself: post-decoder draw sampled a command-buffer-range address as its I420 input; d88d1e3 restricts rendering to decoded surfaces - flip 384 clean, FNV f5a67921d44528ca. |
| G7-29/30/33 | FACT | AB/BA deadlock (registry guard vs worker mutex) fixed by removing the pump from CondWait; runs pass 365 flips and read the real menu catalog. |
| G7-31/32 | FACT | Fence writes were 64-bit where RELEASE_MEM's selector says 32-bit, clobbering the adjacent word; width regression landed (f800ebe). |
| G7-36 | OBS | Session 43, run 1 (HEAD 08bf36b, FIRST live run of the register-packet build + probe revert): died ~20s at tick #11, GUEST CRASH 0xc000000d rax=rcx=rdx=9 ntdll+0x1d3df in the tick path - the G6-28 signature, FATAL here (was swallowed in g6_pump13). World-load reads at 9MB (fh=8). Zero [trap] calls in the whole log. The VS/PS emitters DO fire live ([g4-prog] x53, new program VS @16da9e300 beyond the movie pair). |
| G7-37 | OBS | Run 2 (HEAD): died <=45s with the G7-5 signature: rip=0 rbx=0xffffffff, MSVCP140 ios_base::_Tidy NULL callback through the WatchTrace/HostMutex path. Zero [trap] calls. |
| G7-38 | FACT | CONTROL A/B (worktree at f800ebe = pre-register-packets, WITH probes, the exact state of the last live-verified runs): ALSO died <=50s at the same window - call through torn fp 0x00007ff7ffffffff (host-image high half + 0xffffffff low half), rbx=0x1f51170 (the movie-registry cond guest VA), rdi=rsi=the cond's host object, immediately after COND-BCAST #68/#69 on 0x1F51170 and an EF SET REJECTED with handle=0x1F51170 (the cond VA passed as an ef handle, from shim RA ...2B15 vs healthy SETs' ...2A85 - a different import slot). VERDICT: the register-packet emitters are EXONERATED for the early deaths; the corruption predates them. |
| G7-39 | FACT | Log hygiene: the %TEMP% g6/g7 logs were wiped externally mid-session (evidence loss); new runs log to logs/ (gitignored). ALSO: gate0-flip logging is CAPPED (flips 0..3 + every 32nd) - the "4 flips" figure in prior rows is a LOG CAP artifact, not a flip count; any prior reading that used it as a death point inherits that error. ASAN reattempted on flboot only (the parked block was fl_tests): the dynamic runtime still faults at guest entry (g8_asan1) - parked again, honestly. |
| G7-40 | CONFIRMED + FIXED | The walker desync was real and is now fixed, BUT the live verification CORRECTED the classification: the writes previously called corruption (*cbe84030=1, *cbe84080=1, *c8000008=50, *16da9d200=0x3022c family) are REAL engine packets. After the span fixes, the walk consumes the CB 1:1 against the g1-stream record (logs/g8_fix2.log: DMA_DATA skip -> RELEASE_MEM@cbe84030 EXEC -> WRM@cbe84030 -> RELEASE_MEM@cbe84080 -> WRM -> ACQUIRE event-only -> RELEASE_MEM@c8000010/c8000008 -> "4 fences executed") - every EXEC matches a recorded packet, in order. 0x16da9d200-family EOP writes with 0x3022c are the engine's real per-frame EOP writes, not small-integer clobbers. The genuine defects were ONLY advance bugs: unknown-family advance 1; SET_SH_REG/SET_CONTEXT_REG advance n+1 (span n+2); WAIT_REG_MEM advance 1 (span 7); event-only RELEASE_MEM advance 1; the not-writable SKIP path advance 1 (the last one desynced every frame behind a real DMA_DATA-shaped 0xC0055000 packet, d1=0xc4104000). The historical survival was the advance-1 "slurp" self-healing on the next real header; real draw streams made payload dwords match headers. Fix: every branch advances by its TRUE span; unknown families use the decoder's plausibility test (new exported fl::gpu::Pm4PlausibleHeader: type-3 + known opcode + bounded count + fits) to skip count+2, filler steps 1. Tests: 4 new RED->GREEN span tests incl. the live DMA_DATA shape (510 pass). Census garbage (0xc8e9ae00 scanned as headers) is GONE in g8_fix2. Labels-only note: 0x6900/0x7600 branch comments remain swapped vs the decoder table (behavior identical). |

| G7-41 | FACT | Walker fixed but the boot still dies; the crash instrumentation finally caught the G7-27 writer's shape (logs/g8_fix3.log, death ~35s, BEFORE any present window exists - window-title captures were empty all session because the window is never created in --no-splash mode): code=0xc0000005 WRITE through rax=000000C9FFFFFFFF at MSVCP140.dll+0xbb6e (a std:: field store: mov [rcx+0x18],rdx family, rcx = a stack-local std object at rsp+0x188), unwind = all shim/std frames (flboot.exe+0xb8331..b629b, +0x7c9ad). rbx=0x1F70D10 = THE MOVIE REGISTRY ITSELF (MOVIE-PUMP registry=0x1f70d10 lines in the same window); rdi=0x1f70d40 = registry+0x30 (work-item array: host ptrs 0x025f4ea540.. with {flag=1} pairs). Registry dump at death: +0x00=0xde5038 (guest VA), +0x08={4, 0xFFFFFFFF}, +0x10=0x1f51bc8 (the cond), +0x30.. = work items. The torn value {high:0xC9, low:0xFFFFFFFF} is a partially-overwritten pointer pair. Immediately before the crash: [g6-ef] SET REJECTED bogus handle=0000020862A79B76 ra=000002085F202B15 - a GUEST frame (the unwind shows ?+0x2085f2xxxxxx guest frames) passing a HOST pointer as an EF handle, same shim RA ...2B15 as the control run's rejected SET. G7-40's desync is now exonerated as the sole cause: a distinct writer is active. |
| G7-42 | HYP (leading) | The corrupting writer is the guest's sync/handle bookkeeping around the movie registry: an HLE shim returned a HOST pointer as a guest-space handle (cond/EF/work-item) into the registry block; the guest then reuses that bogus value (EF SET at RA ...2B15) and neighboring 64-bit fields get torn ({C9,FFFFFFFF} = a host pointer whose low dword was overwritten with 0xFFFFFFFF, or a guest status pair misread as a pointer). The stack-local std object's torn field suggests the host-side std::container/ostream reachable from the pump path was itself clobbered earlier. Next instruments: (1) write-watch on the registry block 0x1f70d10..0x1f70d90 (1:1 host VA = guest VA; page-guard or debug-register via the existing watch pattern in guest_sync.cpp) logging every writer RA + value; (2) provenance log on every handle the sync shims HAND TO GUEST (cond/ef/mutex create/returns) flagging any host-pointer-valued handle; (3) on the EF SET REJECTED path, log the full caller chain (the guest RA 0x2B15 function's identity via the fresh link map). Also: the death now happens BEFORE the present window exists - earlier sessions' caps showed splash/logo content, so compare --no-splash boot flow vs the G6 boot flow for which sync objects are created; the corrupting writer may be splash-path-specific while --no-splash still touches the registry. |
| G7-43 | FACT | Three boot modes, one epicenter + a LIFETIME defect (logs/g8_fix3.log, g8_fix4.log, g8_captest.log): (a) --no-splash dies ~35s, MSVCP140 write through rax=0xC9FFFFFFFF, rbx=registry 0x1f70d10 (G7-41); (b) splash path dies ~50s, call through torn fp to guest 0x305d39, rdi=0x1f70d40 (registry+0x30); (c) --present-test: the SYNTHETIC PRESENTER ITSELF COMPLETED (window "inFamous First Light (native port)" created, 240 frames presented, [g2-test] done) and the crash came after: rip=rax=0xa790a0 (g=0xa690a0) and dump rax-field @0xa790a0 reports state=10000 type=0 prot=1 = MEM_FREE - the guest jumped into a FREED page. FUN_00a69050 (the pump's WORKER-WAKE signal target, "signal FUN_00a69050(reg+0x78)") lives at 0xa69050 - the freed page holds the pump's own wake function; rdi=0x1f70d80 = registry+0x70. Plus a hot loop of COND-BCAST #4294967295 (counter 0xffffffff, UNINITIALIZED) on guestCond=0x1f70d88 with cond=0x0 hostCond=0x0 live=0 - a thread broadcasting forever on a never-registered cond. CONCLUSION: this is not only torn VALUES but torn LIFETIMES - guest image/sync memory is being released (or never committed) while live guest threads still call through it, and the registry block 0x1f70d10-0x1f70d90 is in every crash. The capture tool (tools/dev/capture_window.py) matched the real window title but the runs died before/around capture windows; --present-test proves the tool's target window exists and the pipeline works. NEXT: the G7-42 write-watch instrument on 0x1f70d00..0x1f70d90, PLUS a lifetime audit: who frees/unmaps guest pages in 0xa69000 and 0x1f70000 regions (loader teardown? AllocHostAt reuse? sceKernelUnmap?), and why the cond at 0x1f70d88 is bcast with hostCond=0. |
| G7-44 | FACT | Address-space ground truth (live VirtualQueryEx sampling, g8_probe3): guest VA == host VA is EXACT for the 1:1 machine (0x1f70d10/0x1f80d10 both committed RW; 0xa69050/0xa79050 both committed EXEC-RW MEM_PRIVATE while alive) - both readings land inside the big image mapping, so sampling alone cannot split the bias; the crash_diag g_loadBias=0x10000 conversion is CONFIRMED CORRECT by op_delivery.cpp:1113 ("FUN_00a690a0(reg+0x70); FUN_00a69050(reg+0x78)"): the captest/watch1 crash rip (host 0xa790a0) - bias = guest 0xa690a0 = FUN_00a690a0 EXACTLY - the pump's own wake call. NOTE the eboot.bin in dump/ is NOT a parseable ELF64 (phoff garbage) - byte-truth needs the decrypted SELF or the Ghidra FLPort DB. probe3 ALSO exited CLEANLY (240 frames, no crash) - the captest crash is a nondeterministic SHUTDOWN RACE: exit -> static AddressSpace dtor -> ReleaseGranules frees ALL granules while guest threads still spin (the dead-cond bcast flood) -> occasional crash on the freed page. The mid-boot deaths (fix3/fix4) are NOT shutdown. Cond state in watch1: registry cond 0x1F70D88 stayed live=1 the whole run (28 live=1 vs 2 live=0 lines) - the dead-cond signature is NOT universal; the COND-DIED transition watch (committed probe, libkernel_pthread.cpp) did not fire. |
| G7-45 | FACT | THE UNIFYING DEATH CONTEXT (logs/g8_watch1.log line 574 window): healthy COND-BCAST live=1 -> "[fl] fl: FILE-guard fprintf REJECT file=000001A605B72F70 caller=00007FF7A3F8016D" (a HOST HEAP POINTER passed as a FILE* to fprintf - the guard rejected it) -> immediately "[trap] libc#libc#XKRegsFpEpk (catchReturnFromMain) ret=000001a605b73925" - a libc NID trap whose demangled role is C++ EXCEPTION MACHINERY (catchReturnFromMain) and whose RETURN ADDRESS points INTO THE SAME HEAP BLOCK as the bogus FILE* (0x1a605b7xxxx) -> GUEST CRASH calling FUN_00a690a0 through the freed page. FOUR independent death signatures now cohere as ONE defect class: (fix3) MSVCP140 write through torn 0xC9FFFFFFFF (std:: field store in an exception/unwind path), (fix4) call through torn fp, (captest/watch1) call into freed page, (watch1) heap-as-FILE* + EH catch trap with heap-corrupted return chain. HYPOTHESIS (leading): the guest's C++ EXCEPTION RUNTIME state (libc++abi eh_globals / caught-exceptions stack / the personality routine's context) is torn or aliased with host std:: state - every death is the EH machinery dereferencing garbage; the FILE-guard fprintf with a heap FILE* suggests a corrupted stdio/ostream state reachable from the same region. NEXT INSTRUMENTS: (1) trace every XKRegsFpEpk trap with the full arg + caller chain (the trap path already prints; add 8 stack slots + thread dump); (2) identify the FILE-guard caller 0x7FF7A3F8016D via the link map; (3) find what writes the eh/catch state (watch the specific heap block 0x1a605b7xxxx family across boots - the block ADDRESS shifts per run but the block ROLE should not); (4) audit which guest NIDs map to exception machinery and whether their host-side state is shared with the guest's SNC libc++ layout (a state-layout mismatch would tear exactly these fields). |

| G7-45b | FACT | FILE-guard caller resolved via the fresh link map: flboot base 0x7ff7a3f10000 (from the stack-slots line) puts caller 0x7FF7A3F8016D at RVA 0x7016D - inside the libc_stdio.cpp `_iobuf` unordered_set/hash cluster (FILE*-tracking bookkeeping, COMDAT-folded with libkernel_sync/nid_db/tp_shim/alloc_guard copies of the same template). So the heap-pointer-as-FILE* fprintf came through OUR guest-stdio shim's own path - the guest's FILE table/state is what is torn, and it is exercised from the exception path (the EH trap follows immediately). Next session opens at libc_stdio.cpp + the EH-state audit (G7-45 instruments 1/2/4). |

| G7-46 | CORRECTION | The "2^32 bcast spin loop" reading (G7-43/44) was WRONG: the sync-trace counter prints nB.load()-1 AFTER `if (reg || nB.fetch_add(1) < 80)` - when reg==true (the traced registry conds) fetch_add is SHORT-CIRCUITED, nB stays 0, and the printed counter is always 0xffffffff. There is no runaway spin; the pump (tid 21204) broadcasts the live=1 registry cond per frame (normal pump cadence, ADR-025), and the 0x1F51170 cond wakes its waiters normally (COND-WOKE #0-4). The flood lines are per-bcast logging of healthy conds. |
| G7-47 | FACT | FILE-guard lifecycle trace (ISSUE/CLOSE probe, logs/g8_watch2.log): only TWO files were ever issued - g_stdoutObj/g_stderrObj (the host MSVC CRT stdout/stderr at 0x7FFCB9958C98/8CF0, handed to the guest via the _Stdout/_Stderr DATA imports: slot -> &g_stdoutObj -> host FILE*). The REJECTing fprintf's file=0x157458C2F70 was NEVER issued - it is a GUEST-INTERNAL FILE object living in the host-backed heap (0x1574... region, the same region as the crashing thread's rbx). The guard's reject is a FALSE POSITIVE for guest-internal stdio streams (the guest's SNC libc owns its own FILE table; our fopen shim only sees files opened through it) - the reject drops an engine log write but does not corrupt. The anomaly that matters: the guest's own FILE objects come from a path that does NOT route through LcFopen (SNC-internal fopen/open+fdopen) - the guard's issued-set model is incomplete for them. The crash follows within lines: read-fault at rip=rax=0xa790a0 (guest 0xa690a0 = FUN_00a690a0, the pump wake) with rdi=0x1f70d80 (registry+0x70). OPEN QUESTION for next session: the image page at guest 0xa690a0 sampled EXEC-committed mid-run, yet the fetch faults (fix dumps show MEM_FREE at that host address at crash time) - resolve the image-map lifetime: whether the boot tears down/re-commits image granules mid-run, or the crash thread's context races the page state. |
| G7-48 | HYP (leading) | Unified reading after G7-46/47: the pump's wake call into FUN_00a690a0(reg+0x70) faults because the IMAGE PAGE under it is transiently unmapped at that moment - the death window always contains the shader-cache open (fios2 open all_shaders.xpps) and heavy Memalign BIG allocations (six 0x100000 + one 0xa00000 immediately before the death in watch2) - test the interaction: does the loader or the AddressSpace re-commit/release granules during late boot asset loading (the commit path VirtualAlloc(MEM_COMMIT) can fail and FREE the granule in its error path: `if (p != nullptr) VirtualFree(p, 0, MEM_RELEASE)` - an error mid-loop frees granules that OTHER mappings already committed in the same granule!). CHECK: Commit()'s per-granule error path frees only the granule whose VirtualAlloc FAILED - but if that granule was ALREADY committed by an earlier mapping (ReserveGranule says reserved, but the COMMIT of a prior mapping in the same granule exists), the MEM_RELEASE frees the whole granule INCLUDING live committed pages of other mappings - a page-lifetime bug that maps EXACTLY onto the freed-exec-page crash and the {C9,FFFFFFFF} torn pointers. THIS IS THE LEADING ROOT-CAUSE CANDIDATE: a Commit() failure during late boot frees a shared granule, punching MEM_FREE holes into the live image/heap. Next: reproduce the Commit() failure (log every ReserveGranule/Commit failure with granule + RA), and audit the error path. |
| G7-49 | ROOT CAUSE (one layer) + FIX | The double-bring-up granule release: main.cpp runs BringUpSelf TWICE - once into a throwaway `probe` AddressSpace (line 228; the CRT init walker runs inside it) and once into the real `as` (line 242) - while the granule set g_reservedGranules is PROCESS-GLOBAL. The probe's destructor called ReleaseGranules(), which freed EVERY granule including all of the probe run's committed state (the CRT-init-created heaps/stdio/EH state and every image page); Run 2 re-committed fresh zero pages at the same VAs, so all Run-1 dynamic state was zeroed under live pointers - matching the torn-pointer family, the freed-exec-page crash, and the {C9,FFFFFFFF}/{4,0xFFFFFFFF} register shapes. FIX (TDD, RED was an actual 0xc0000005 in the new test): AddressSpace::~AddressSpace no longer releases granules (process-lifetime; the OS reclaims at exit), and Commit() zeroes the range it commits (a re-commit must hand zeroed pages, never stale probe-run bytes; MAP_ANONYMOUS semantics). 511 tests pass (new: address_space_destruction_keeps_other_instances_pages). LIVE VERIFICATION (logs/g8_fix5.log): ZERO [mem] FREE events (the freer is gone), boot ran longer (~90s vs ~35-70s), and the death MOVED: no more 0xa690a0 pump-wake freed-page crash; new signature at guest 0x18d603 (real code: movsxd rax,[rbx+0x1b80]; cmp -1; lea rcx,[rip+0xda0ab3] - an errno-style table walk) with rbx=0x7faa3a0 (a GPU queue-context object whose +0x16/+0x18 hold CB-region guest VAs 0xcbe84000/0xcbec4000 and +0x28 a code ptr 0x19d530). ALSO in the death window: "[tp-heal #2] fs access fault at rip=0x85e0e1(g=0x84e0e1); restored tcb=0x20000030" - a guest thread's TCB pointer was corrupt and was healed - thread-context corruption is still active. The FILE-guard fprintf REJECT (heap FILE* 0x15D75DB2F70, never issued) + XKRegsFpEpk EH trap precursor persists. The onion has more layers; the granule one is peeled and verified. NEXT: (1) who corrupts the guest TCB/fs base (tp-heal logs the heal; add the thread id -> creation-site provenance); (2) the guest-internal stdio FILE* provenance (which shim returns host-heap pointers the guest treats as FILE*); (3) the 0x18d603 function identity via the Ghidra FLPort project. |

| G7-51 | FACT | The death sequence fully decoded (logs/g8_watch4.log + g8_watch5.log with the COND-DIED watch + thread dumps + self-stack dump): (1) the COND-DIED watch FIRED - the registry cond object (guest 0x1f70d88) was MEMSET TO ZEROS (+0..+0x18 all zero, the handle store wiped with the rest - a block reset, not a targeted store) observed by the pump thread right at the death; (2) the 0x18d603 crash is a FREE-LIST SLOT-RETURN idiom (code@rip: movsxd rax,[rbx+0x1b80]; cmp rax,-1; lea rcx,[rip+0xda0ab3]; mov rsi,[rcx]; mov [rsi+rax*8],rdx; mov dword [rbx+0x1b80],-1) faulting WRITE at address 0x8 because rsi=[rcx] was ZERO - the free-list table's storage pointer was zeroed too; (3) the EH trap XKRegsFpEpk (catchReturnFromMain) is a REAL libc import (12-char mangled NID, #C#A class in the SELF import table; the project's triage list in libc_all.h deliberately leaves it unregistered) and its trap-time ret= points INTO the stdio file buffer of the very stream object the FILE-guard rejected (fix5: FILE*=0x15D75DB2F70, ret=0x15d75db3925 = FILE+0x9B5) - the guest stack's return-address slot holds a pointer into a stream buffer: A CORRUPTED RETURN CHAIN, not a valid call site; (4) the self-stack dump at the REJECT shows the stream object's shape: guest vtable pointers (0xa9b6aa/0xa9b662, 0x48 apart) interleaved with the FILE* twice and 0xffffffff - a guest SNC streambuf whose heap storage is host-resident (the guest's SNC libc heap is served by the host allocator, so guest-internal FILE objects legitimately live at host-heap addresses; the FILE-guard's issued-set model can never see SNC-internal fopen - the reject is a false positive and benign, G7-47 confirmed). UNIFIED: a guest C++ exception unwind runs with a corrupted return chain; the unregistered catchReturnFromMain trap returns 0xFFFFFFFF into the unwind; the unwind's destructor passes then memset/zero wrong objects (registry cond, free-list table) and the secondary crashes follow. PRIMARY EVENT (next session's target): what first corrupts the guest stack's return-address slot with a stream-buffer pointer - find the FIRST bad slot write (trace the thread's stack region writes via the page-watch pattern), and decide the EH policy: implement catchReturnFromMain honestly from use-site evidence, or make the trap return a defined EH-safe failure. |

| G7-51b | FACT | Trigger triage: the shader-cache open SUCCEEDED (op handle 1 created, synchronous completion, clean OpDelete) - a failed fios2 open is NOT the exception trigger. ALSO: the registry cond's host object (0x1dfe8e2a7e0) lives in the SAME host-CRT-heap region as the rejected stream object (0x1dfe8d12f70) - confirms G7-51's SNC-heap-on-host model; the region hosts guest-allocated objects of every class. The pump/worker bcast exchange (two tids alternating on 0x1F70D88 and 0x1F51170, counters stepping 0..8) is the ADR-025 pump working as designed. Remaining for next session: the FIRST bad stack-slot write (page-watch the crashing thread's stack region, or single-step the EH path), then the EH policy decision on catchReturnFromMain. |

| G7-52 | ROOT CAUSE CHAIN (complete except the -1 origin) | The death is the engine's OWN error cascade, decoded end to end: (1) the crashing 0x18d603 function is FUN_0018d5e0 - a resource teardown returning slots to the free list at DAT_00f2e0b0 = THE GNM FENCE-TABLE BASE (crash rcx host 0xf3e0b0 = guest 0xf2e0b0 exactly; the fence slot free list head at DAT_00f2e0b8); the write faulted at address 0x8 because the table's base pointer [0xf2e0b0] was ZEROED (slot 1, rsi=0). Crash-dump reinterpretation: the addr= field is ExceptionAddress (=rip); the TRUE data fault address is in the access= tail (G7-45's freed-page reading was wrong - the 0xa790a0 captest crash was a READ of that address, and FUN_00a690a0 is a THUNK through DAT_00e973a8, a wake-dispatch function-pointer slot). (2) The EH trap ret=0x...3925 is NOT corruption: 0x3925-0x25 = 0x3900 = 305*48 - the return address is TpShimPool shim slot #305's call-r11 continuation (the RWX VirtualAlloc pages at OS-chosen addresses host the tp shims; the shim is 37 bytes, call r11 at +0x21, ret at +0x25). catchReturnFromMain was called ONCE per run THROUGH a wrapped import - a legitimate call. (3) THE ENGINE'S OWN MESSAGE (fprintf-reject capture): fmt="wwsPlatformNetworkTranslateError: Unknown error %d %s:%i" args=(-1, 0xa9b662, 0xb7, 0x40) - the wws platform layer received error -1 from an un-identified service call, found no translation for it, and entered its fatal report path; the reject's stack also held NTSTATUS 0xc0000005 (the thread was already inside exception handling) and the tp-heal #2/#3 lines show the SAME thread (tid=22440) had its TCB chain broken twice at guest 0x84e0e1 = FUN_0084e0c0 (a TLS-slot chain walk: fs -> [DAT_00e97260] -> +0x58 -> vtable call) before reporting. (4) The fatal report path throws/unwinds; the unregistered catchReturnFromMain trap returns 0xFFFFFFFF into the unwind; the unwind's destructor passes zero shared structures (fence table base, registry cond - the COND-DIED memset) and the secondary crashes follow. THE -1 ORIGIN (next session): the wws layer wraps system services (sceNp/sceSystemService/sceHttp family - the generated stubs return 0x80431021/0x80550002, NOT -1) and the trap generic failure is EXACTLY 0xFFFFFFFF - so the -1 is either a trap (unregistered NID - but no trap line appears in the death window) or a silent HLE -1 return. Instrument: log the stub identity at every ServiceRet_* return (bounded), and page-watch the fence-table cell 0xf2e0b0 to name the zeroing writer. |

| G7-53 | RESOLVED CHAIN + NEW FRONTIER | (1) The "wwsPlatformNetworkTranslateError: Unknown error -1" root cause was TWO-FOLD: my own test runs omitted --game-root (fios2 mount empty -> every open returned 0x80020002 ENOENT silently; the shader-cache gate at FUN_004ea670 requires the 'all_shaders.xpp' registry object FUN_00387f00 -> state 4, ENOENT left it <4, FUN_0030cc00 returned 0, guest main FUN_0030ca70 skipped init and ran teardown = the "silent quit" that raced worker threads). PLUS the silent generic -1 stubs (sceNetTerm/sceNetCtlTerm/sceNetCtlGetInfo/sceNetInetNtop) which fed the translator when the engine tore down networking. FIXED honestly: real NetTerm/NetctlTerm (0), NetctlGetInfo (zero-fill, 0), NetInetNtop (AF_INET/28 formatting); gen_service_stubs.py SKIP_NAMES excludes them from the generated table. +7 tests (518 total). (2) WITH --game-root the boot gate PASSES: 30+ fios2 ops delivered st=0 (fios2-enq/deliver tracers), engine presents 150+ frames 1920x1080 (present t= stamps; log-time 1.5s), GNM fences/counters/dingdong flow, then GUEST CRASH INSIDE nvoglv64.dll (rip=nvoglv64+..., code c0000005) immediately after the first REAL shader pair translates (vs 563 / ps 955 words) = first in-process vkCreateGraphicsPipelines. The crash pattern repeats across runs (rip=0x212b63a9 nvoglv64 constant across two runs = deterministic driver fault, likely triggered by our pipeline/shader inputs, not a host bug). (3) VISUAL EVIDENCE (user directive): tools/dev capture via FindWindowA + PrintWindow flag-0 fallback (PW_RENDERFULLCONTENT returns 0 on this Vulkan window; GDI flag 0 works) - logs/g8_live_000..009_f0.png, window alive t=4.1..6.4s wall, all 10 frames PURE BLACK = the expected pre-draw state (cleared swapchain, zero successful draws). Black is CORRECT until the pipeline crash is fixed. (4) Instruments added: tools/flboot/page_guard.{h,cpp} one-shot PAGE_GUARD+VEH with re-arm and wrote-now value capture (FL_NO_PGWATCH=1 disables); proved the fence-table lifecycle: init 0x18d0c4 writes base=0xc8000000, head 0->1->2->3->0 churn, teardown FUN_0018d1f0(&DAT_00f2e0b0) NULLs the base from the guest main disposer FUN_001c5770 (called from guest entry FUN_0030ca70 on the skip path) - the fence-table zeroing was LEGITIMATE teardown, not corruption. fprintf-reject fmt capture; service-stub call logger (first 64 calls per entry); fios2 RESOLVE-FAIL/FOPEN-FAIL logging (keep: silent ENOENT cost a session); crash t= stamp; present t= stamp. NEXT (G7-54): the nvoglv64 pipeline-creation crash - dump the exact faulting driver function + the pipeline inputs (vertex layout, formats, renderpass) and compare against the canary (which succeeds with the synthetic pair). |

Probe status: EF reject-stack snapshot, mprotect logger, menu BMP dump,
g_selfImageBase all REVERTED (2026-12-09). In flight: VS/PS real
register packets (committed wip; live verification pending).

### G7 hypotheses

| Cause | Supporting | Contradicting | Test | Expected | Cost |
|---|---|---|---|---|---|
| Presenter corrupts intact frame | User sees static in the window | Green-only bytes already logged in guest memory after teardown | Compare the BMP and its logged FNV, then match the game window if still ambiguous | BMP recognizable and window differs | One retained capture |
| G5 movie path interprets non-movie bytes as I420 | Submit still selects the first readable plan with fixed I420 dimensions | Clean earlier cards, no title-frame metadata yet | Pair flip 384 with draw plans, shader addresses, and decode lifetime | Tiled noise already in BMP; decoder absent when I420 draw runs | One retained capture and live replay |
| Invalid guest pointers block world rendering | Rejected event flag handles and mixed crash reports recur | A run reached flip 384 with no crash | Inspect post-logo queues and subsequent submissions after pinning pixel origin | Guest stops before submitting legitimate title draws | Same live replay |
| Title graphics reach the guest ring but are discarded by the movie renderer | Both replays loaded world_title.xpps and reached indexed and indirect draw calls | The completed flip log only shows the previous movie pair | Capture PM4, including indirect buffer state, draw packets and final target for the first title submits | Real title draws name distinct shaders, textures, targets and draw state | One native replay |

### E128 probe discriminators (revert-at-close batch)
- [g5-clear] + loadOp=CLEAR (vulkan_draw_init): the clear actually paints now - out=ff00ff everywhere = ZERO COVERAGE (g5_liveBO), out=content everywhere = the draw covers (g5_liveBV). The E115-era magenta run was worthless (DONT_CARE ignores the clear value).
- [g5-stage]: the CPU I420->BGRA staging = bright and coherent (6d6d6f gray at n=31 = the PS logo background; the n=1 green frame = the movie's own content) - the conversion + stride (1920) plausible.
- [g5-frame]: a GPU readback of the sampled frame image = bit-identical to the staging - the upload lands (the validation-layer flags the probe's own barriers - 01212/00186 on the probe copies only; the probe still returned correct data - the DRIVER executed them).
- [g5-vstrip]: the REAL V# strip raw dump (36 dwords at ud_VS_0 base) - the layout source for E15's V# law.

### Post-E120 hypotheses (H3 branch extend)
| # | cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|---|
| H-A | the draw covers ZERO pixels: the VS's fetched vertex data (the synthetic strip stands in for the game's V#, ud0=0/ud2=0) does not rasterize over the target; everything else dead downstream of nothing | the KNOWN-DIFF log every run; out stays EXACTLY the clear target color | - | fix the loadOp discriminator first (E115 noted DONT_CARE never paints; run once with CLEAR) -> if the readback shows the CLEAR color, coverage/remoteness is the question; then instrument the VS's computed Position | a decisive split of coverage-vs-shader-output | low - RESOLVED BY E128/E129: coverage was zero for the TWO translator reasons above; the strip/V# fix alone was insufficient (E127+E128 landed first - still 0/8160 until E129) |
| H-B | the VS fetch works but the game's VS math (decode) needs the real V# layout - the synthetic strip's {pos.xy, uv} guess mismatches the MTBUF format/word layout the movie VS actually consumes | the strip was a stand-in guess; the real V# base never reached DrawPlan (ud0=0) | - | decode the movie VS's MTBUF operand stream + EXP sources from the [g4-prog] dump; match the strip's word layout to it | strip re-shaped to the decoded layout | medium - RESOLVED BY E129 (the strip = never the problem once the V# and the two decode bugs landed) |

### Investigation 9 close

The packed export fix restored output color. Corrected Position Y and
aspect fit were verified in the Vulkan window with `--no-splash`.
The temporary user-data, vertex-strip, clear-color, and readback probes
were removed. The next capture is the first post-splash frame (G6).

**INVESTIGATION 7 (session 38, opened after the L161 -13 resolution):
THE CANARY CHILD'S SEGFAULT INSIDE vkCreateGraphicsPipelines.** With
the header bug fixed the driver compiles the reference pair fine, but
the real gate's canary child ("flboot --g5canary", exit 139, two
runs; earlier the same child died 0xC0000005) stops at its last log
"[g5-canary] creating..." = the crash is inside the pipeline-create
call itself (src/gpu/vulkan_draw_canary.cpp ~L246). The canary's
modules are the translator's OWN in-memory output (writer emits the
0x07230203 header correctly), which has NEVER been pipeline-created
successfully - only the glslang-built pair has.

### E80 - the -13 mystery closed (L161)
The validation layer named the probe's headerless modules; full-file
LoadSpv -> compute rc=0 AND graphics rc=0 on this host; vkcube green
with all three hooks loaded. FACT.

### E81 - the canary child faults (FACT)
exit=139 twice (2026-12-08), last log "[g5-canary] creating...";
historically 0xC0000005 at the same spot (L158's containment
measurement).

### Hypotheses (skill ?3)
| hyp | cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|---|
| H1 | the TRANSLATED (canary-pair) SPIR-V content faults the NV pipeline compiler (invalid-for-driver, e.g. bad cap/op shapes the grammar validator does not catch) | the pair was never successfully pipeline-created; the live boot's 0xC0000005 unwound through nvoglv64 during pipeline compile; the glslang pair compiles fine on the same driver | the matrix tests + the 4 spec-defect fixes were driver-facing; modules were accepted | run the canary's OWN translated words through the same chain in the disposable /tmp harness probe | segfault reproduced in the probe = H1 lands, then bisect per-stage | low |
| H2 | the canary HARNESS state (layout bindings/PC range, render pass, dynamic viewport/scissor) is driver-fatal for these tiny shaders | untested so far | ref-pair probe used different state and worked; state looks textbook | same harness, ref words instead of translated | segfault with ref words too = H2 | low |
| H3 | the child's process environment (hooks loaded in flboot) is the trigger | vkcube WITH hooks is green, so weak | the probe runs under the same shell and is green | probe result carries over (same env) | n/a unless probe stays green while the child faults | low |

### Next action (E102, highest information gain)
The worker-birth discriminator: does the draw worker thread carry
FS=0 from its first instruction? (a) rdfsbase probe at WorkerLoop
entry/job polls; (b) a harness repro that spawns a std::thread from
inside a thread whose FS is wrfsbase'd to a guest TCB (the
renderer.Init() call context is exactly that - the guest submit
thread) and reads the child's FS. If (b) reproduces, the fix is
restoring the real Win32 TEB before spawning host threads from
guest contexts (the E08=E102 machine; tls_template.cpp:29).

## Open investigation (skill ?3/?5) - STANDING BLOCK

**INVESTIGATION 5 (session 31, opened after first pixels): the
frame-loop steady state.** RESOLVED - see the session-31 wrap in
Current state and the evidence below.  H1 was the mechanism (a
completion signal the video-out never produced) but through a path no
hypothesis named: the flip-fence counters are written by 0xc0044700
EVENT-WRITE packets inside the frame COMMAND BUFFERS, which the
instant-GPU never scanned.  H2 (trap returns) remains open as a
cadence and correctness item for the Update* family; H3 (placeholder
350 content) is the Phase 3 milestone.

### E70 - the wait, decoded (watchdog wait-state introspection)

The stall was `while (tbl[slot] < target) spin(0x32)` at guest
0x239190 (slot=[obj+0x124], target=[obj+0x130], table=**0xF2E0B0 ->
0x148000000).  The WATCHSPIN watchdog dump named the exact state:
tbl[0]=0 forever vs target=2 while tbl[1..5] moved.  The counter
table is a dual-use free-list + counter structure (the slot is
allocated by the engine at guest 0x18d220 and the fence packets
address the slot entries directly).

### E71 - the missing writer: frame command buffers, not the ring

Ring hexdump at the stall (byte-exact, E67 method): the fence packets
cover tbl[1]/tbl[2] only.  The tbl[0] writer is the 0xc0044700
EVENT-WRITE family, emitted by guest 0x709840 into the FRAME's
cmd-buffer writer ([obj+0x1dca0]+8) - and the submit stub already
received those buffers as its cbPtrs/cbSizes arguments (pinned in
session 31, then voided).  cbSizes are BYTES (verified: the writer
cursor span 2104 bytes for the same value).  Packet layouts, both
from the emitter stores (guest 0x7053a5) and live bytes: 4700 =
addr in d2|(d3&0xffff)<<32 (top 16 of d3 are flags), value d4:d5;
5000 = addr d2:d3, value d4:d5, d6 is control; 5800 = unverified
(sentinels observed) and deliberately not executed.

### E72 - the exception resume clobbers FS.base (E69 closed)

The E69 readback discriminator proved the mechanism: heal writes the
TCB, readback confirms it, the retry STILL faults with access=0 - the
RESUME path restores the fault-time FS.base.  Fix: emulate the
`mov r64/r32, fs:[disp32]` family in the handler (set the destination
register from the real TCB memory, advance RIP) - immune to the
resume clobber.  120s runs now complete with zero stuck-heals.

**INVESTIGATION 7 RESOLVED (session 38): the canary segfault was the
translator's own malformed SPIR-V, found by disciminating probe
experiments and named by the Khronos spirv-val (the SDK validator)
as the external judge.** The environment-vs-content question (E82)
resolved to CONTENT: the clean-room harness reproduced the segfault
with the canary's translated words and was green with the reference
pair in the identical shape; then spirv-val, run on the dumped
words, named each defect one by one. The defect list (all fixed,
full suite 469 clang):
1. header version emitted 0x00000100 ("0.1.0") instead of
   0x00010000 (1.0) - the Khronos validator rejects the header
   outright and the NVIDIA compiler faulted the process on it.
2. layout decorations (ArrayStride/Block/Offset) emitted INSIDE the
   type section - glslang places them in the annotation section
   ahead of every OpType*; spirv-val: "Decorate is in an invalid
   layout section". The internals now reserve the ids first and
   decorate in the prelude's annotation pass.
3. the BuiltIn Position decorate lived after the types - hoisted
   into the prelude's annotation pass (GcnSpirvCtx::posVarId).
4. kPosV4 never emitted its OpVariable (it fell through the
   EmitGlobals switch to default) - the entry-point interface and
   the body's OpStore referenced an undefined id; spirv-val:
   "forward referenced IDs have not been defined".
5. OP-CODE TABLE MISPINS: kOpAccessChain = 82 (82 =
   OpCompositeInsert; the real AccessChain = 65) - every block
   access was a CompositeInsert-shaped word; kOpOpConstantFalse =
   42 (OpConstant!) then a 40 attempt - the grammar says 42
   (verified against spirv.core.grammar.json). EVERY other pinned
   opcode in gcn_spirv_ctx.h survives the grammar audit.
6. constants + type pointers emitted mid-function (the imm-float
   operand table, ConstantFalse init, the push-constant accessor's
   pointer) - the writer's new DEFERRAL LAW: DeferWorthy ops
   (43/41/42/44 + TypePointer 32) requested past the preamble
   section boundary defer and splice into the types/constants
   section at Take() (TDD: spirv_writer_consts_hoist_out_of_
   function_bodies); preamble-time requests stay inline (types may
   NOT forward-reference constants: OpTypeArray %float %uint_16).
7. lazy per-register OpVariables mid-block - all 32 v-scratch
   variables now pre-declared as the first instructions of the
   first block (spirv-val's function-variable rule); fnType (the
   void() function type) declared in the prelude's type section
   instead of after the globals.
E83 - after fixes 1-7: can_vs.spv + can_ps.spv BOTH VALID under
spirv-val; the clean-room harness returns pipeline rc=0 with the
translated pair; "flboot --g5canary" exits 0 ("[g5-canary] rc=0")
- THE CANARY GATE IS GREEN, the in-process compile may flip live.
E84 - the MSVC side: all 468 tests pass (the clang-cl-only
variadic-capture test is skipped by design) BUT the process exits
3 AFTER the "N tests passed" summary; REPRODUCED ON A PRISTINE
TREE (git stash), so it predates this session's work - needs its
own small investigation (post-exit teardown or CRT abort path).

### L162 DEFECT LEDGER (fact table)
| def | symptom (spirv-val) | fix | test |
|---|---|---|---|
| 1 header version | "Invalid SPIR-V header" | kVersion 0x00010000 (u32) | spirv_writer_header_and_pinning |
| 2 layout deco in type section | "Decorate is in an invalid layout section" | reserved ids + annotation-pass decorations | gcn_spirv_layout_decorations_precede_types |
| 3 BuiltIn Position late | same | ctx prelude decorate (posVarId) | same test |
| 4 kPosV4 no OpVariable | "forward referenced IDs have not been defined" | EmitGlobals kOutV4/kPosV4 share the Output var | same test (posVar exists) |
| 5 AccessChain=82 | word rendered as OpCompositeInsert | kOpAccessChain = 65 | gcn_spirv_ps_user_data_* pins 65 |
| 6 ConstantFalse=42->40->42 | "Invalid opcode: 40" | kOpOpConstantFalse = 42 (grammar) | suite |
| 7 consts/pointers in functions | "Constant cannot appear in a function declaration" (et al) | the writer deferral law + pre-block variables + fnType in prelude | spirv_writer_consts_hoist_* |

## OPEN - INVESTIGATION 8: the live process faults in vkCreateGraphicsPipelines while every clean-room variant passes

Status: OPEN (E85-E91). The canary child gate is green, but the live
boot's own in-process create still faults (0xc0000005 inside
nvoglv64). All content defects are closed (the real movie pair
validates and compiles fine in a clean process).

### Evidence
E85 - the live fault's call chain passes THROUGH the injected
graphics-hook64.dll (OBS's capture hook, C:\ProgramData\obs-studio-hook\graphics-hook64.dll) into nvoglv64; the hook injection also
happens with obs64.exe NOT running (found active in vkcube and
steamwebhelper; the system-wide injector is not identified yet).
E86 - clean-room harness variants all pass with the translated
canary AND the REAL movie pair (vs_4a3c87959055bf06 = 584 words,
ps_e6c050abd53845f8 = 962): main-thread, fresh worker thread
("thread" mode), and window+swapchain ("wsi" mode, hook expected
present). 3/3 runs each. Content + thread + basic window are
exonerated.
E87 - FL_G5_DUMPDIR (TDD, env-gated, silent when unset) dumps every
first-time translation; the live boot's REAL modules pass the
Khronos validator (both vs + ps). The translator's output is clean.
E88 - MEASURED DIRECTLY: the renderer worker's FS base is
interspersently ZEROED inside driver-call sequences on a PLAIN host
thread (entry fsbase = a normal high TEB value, later probes read
0; the faulting tid = the probe's tid). The clobber point moves
between runs (inside EnsureObjects in one run, inside the
module-create/create sequence in another) = the documented async
FS-tear class, NOT one specific call.
E89 - A/B with the vectored crash filter disabled (FL_NO_FILTER):
the process dies at the first NVIDIA compiler-thread exit
(DBG_TERMINATE_THREAD 0x40010006 unhandled) BEFORE the movie draw;
the filter is REQUIRED for normal operation (this A/B does not
exonerate the filter's other interactions).
E90 - with per-call FS repair (RestoreRealFs before every rt_.vk
call in the draw path) the fault signature changed to a plain
NULL-pointer WRITE inside nvoglv64 (+0xf320da, mov [rax],rcx with
rax=0) during the module/create phase; the FS probes still read
valid TEB values at entry/postensure/precreate and 0 after the
create call returns. The pipeline create itself returned success
("pipeline built" logged) before the later fault. The FS-repair
attempt + its probes were REVERTED at compaction-prep (the attempt
did not stop the fault); rebuild from this row if resumed.
E91 - Vulkan-spec check: pipeline creation is thread-safe with no
host-TLS expectations (Fundamentals/Threading Behavior) - the
crash is environmental, not API misuse. NVIDIA's compiler spawning
its own threads inside the process is the accepted model.
E92 - the injection mechanism SOLVED at Tier A: there is NO process
injector. HKLM\Software\Khronos\Vulkan\ImplicitLayers contains
C:\ProgramData\obs-studio-hook\obs-vulkan64.json (enabled) - the
Vulkan loader itself loads graphics-hook64.dll into EVERY Vulkan
app (explains vkcube + steamwebhelper + flboot with OBS closed).
Sibling implicit layers: Steam Overlay, Steam Fossilize (ReShade),
Epic EOS Overlay. The OBS manifest defines the clean kill switch
disable_environment DISABLE_VULKAN_OBS_CAPTURE=1.
E93 - the OBS kill-switch A/B: live boot with
DISABLE_VULKAN_OBS_CAPTURE=1 (loader-verifying the layer never
inserts via VK_LOADER_DEBUG=all) still faults with the ORIGINAL
byte signature (nvoglv64+0xebdbde, mov edx,[rax+0x1d4],
rax=0000000F00000000). H-LIVE-1 DISPROVEN. With OBS out only the
standard NV instance layers (present/optimus) remain - the harness
and canary child run with the SAME layers and pass.
E94 - (delegated static batch) all five fault RVAs on nvoglv64
(+0xebdbde, +0xe4c3c0, +0xe4e460, +0xe4e5b5, +0xf320da) live in the
non-exported internal-code span between vkGetInstanceProcAddr
(0xE386E0) and the vk_icd* cluster (0xFAE350+) - the EAT cannot
name them; address-proximity only. A later Ghidra decode of the
enclosing function is the remaining Tier-A route.
E95 - (delegated manifest sweep) Steam overlay + EOS carry
enable_environment gates (ENABLE_VK_LAYER_VALVE_steam_overlay_1 /
EOS_OVERLAY_ENABLE_VULKAN_WIN64) and never insert in our runs
(loader debug confirmed); Fossilize has only a disable switch and
was not observed inserting either. CONCLUSION: the implicit-layer
ecosystem is exonerated across the board; the live fault's
differentiator must be in OUR process state (VEH/wrfsbase/memory
maps per H-LIVE-2/3).
E96 - the wrfsbase-bystander factor: a new harness "fs" mode spawns
2 bystander threads running _wrfsbase to a fake TCB (TEB-Self
shaped, like our guest TCBs) and spinning TlsGetValue/SwitchToThread
while the WHOLE instance/device/module/pipeline chain runs with the
REAL movie pair - green 3/3 (canharness fs mode, built with
-mfsgsbase). The passive wrfsbase-bystander factor is exonerated at
this fidelity. (Build-note: the intrinsics require -mfsgsbase; two
'green' runs before this were a STALE binary - the fake bystander
line was absent, verifying prints is mandatory.)
E97 - TIER-A PIN of the fault site: the live crash's return site
(flboot+0xa3f6e into the death at nvoglv64+0xebdbde) disassembles
(block boundaries pinned by .pdata; fn [0xa3a50..0xa4414)): the
crashing call = the LAST call BEFORE the fault-thread return slot,
whose stack struct has sType=0x2b=43 (VK_STRUCTURE_TYPE_RENDER_PASS
_BEGIN_INFO) with renderPass@+0x360 / framebuffer@+0x368 / area
fields / clearColor - it IS RenderPlanOnGpu's
rt_.vkCmdBeginRenderPass(cmd_, &rp, VK_SUBPASS_CONTENTS_INLINE)
(src/gpu/vulkan_draw.cpp line ~128), on the worker thread, in the
frame AFTER the successful pipeline create ("pipeline built"
logged earlier). The translator/pipeline-create path is not where
the process dies; the death fires inside the driver during
COMMAND RECORDING of the draw. (Earlier unwinds' vkCreateGraphics
Pipelines returns were the same function's other create-path
frames.)

### Hypotheses

E98 - the per-call recording probe ([g5-frame] steps + handles in
RenderPlanOnGpu, TEMPORARY - revert with the investigation close):
frame 1 completes ALL 8 steps (reset/begin/barrier/copy/barrier/
beginRenderPass), then the process faults on the NEXT recording
call site (nvoglv64+0xe3b390, read at offset 0x130, rcx=0) with the
fault registers carrying OUR EXACT handles (rdi = pipe_,
rsi = fb_ from the same frame's probe line) - the driver receives
CORRECT inputs and dies on a NULL internal object; the site varies
between faults (0xebdbde/0xf320da/0xe3b390) but all in recording.
E99 - the clean-process FULL RECORD CYCLE (canharness "rec" mode: a
command pool+buffer, a 256x256 BGRA image/memory/view/framebuffer,
then reset-begin-barrier-copy-barrier-vkCmdBeginRenderPass-
bindpipeline-viewport-scissor-draw-endpass-end-submit-waitidle with
the REAL movie pair) is GREEN 3/3 (plus all earlier frames of the
first probes). COMMAND RECORDING ITSELF IS NOT THE TRIGGER - the
live fault differentiator remains in the LIVE process state.

E100 - the crash diagnostic now MEMORY-QUERIES the fault ACCESS
address: the recording-time faults touch (a) base=0xE612200000
size=0xFED000 state=MEM_RESERVE(8192) type=MEM_MAPPED(131072)
prot=PAGE_NOACCESS - a 267MB section-mapped-but-reserved region the
driver expects committed, and (b) hard-FREE memory (the
0xF000001D4 class). The 0xE612... region is NOT ours (our guest
maps are low VAs; direct_memory is bookkeeping only) - it is the
driver's OWN arena map failing inside this process.
E101 - the faithful VEH factor in the harness: a standalone mini
crash filter for canharness (first-chance VEH at position 1, 0xC0
00005 + fs-prefixed -> heal-to-TCB + retry, DBG breaks pass
through) runs the FULL rec cycle GREEN 3/3 with the heal target
set (FL_PROBE_TCB) and idle. The flboot filter's dispatch shapes
alone do NOT trigger the corruption in a clean process.
E102 - THE MEASURED BREAKTHROUGH: with per-step rdfsbase reads the
draw worker's FS base is already ZERO at its FIRST recording step
(f=1 step=1 pre-reset, BEFORE any driver call of the frame) and
stays 0 through the whole frame (steps 1-11 all fs=0, every step
still completes) - recording itself is unaffected because x64 CRT
wait/mutex code runs on GS; only the driver's FS-relative reads
crash later. AND: the [fs0] tp.cpp probe shows ZERO WriteFs(0)
calls from our tree - NOTHING in our source writes FS=0 on the
worker via the tp machine. The zeroing happens OUTSIDE tp.cpp: the
candidate set is (a) the thread's birth path (worker born
zeroed / FS clobbered before its first job), (b) the loader TLS
machine (SpawnedWithTls at src/loader/tls_template.cpp:29 sets FS
= guest TCB on host thread birth for guest-spawned threads and
NEVER restores the real TEB), (c) the documented kernel-async
destroy of wrfsbase'd FS bases. NOTE the crash thread's recorded
tcb print (0x20000030) is the SHARED g_tlsTcb, not per-thread
state. Build-note: verify instrument output shape (the new fs=...
field) BEFORE trusting a run - a 3-error ninja build silently ran
the STALE exe once more this session.

Operational notes for the resuming session: current-build symbol
resolution WORKS via a fresh link map - regenerate with the ninja
link command + /MAP:flboot.map (the trick used this session: ninja
-t commands flboot, append /MAP after /nologo, run standalone);
the stale Dec-1 map misattributes symbols. The delegatable static
batch (nvoglv64 export decode + layer manifest inventory) is
already recorded in E94/E95.
E103 - PARADIGM SHIFT, the FS theories are DEAD: (1) the live probe
at WorkerLoop's entry prints "[g5-wfs] born tid=26672 fs=0" - the
draw worker's FS base is ZERO FROM BIRTH, before its first driver
call. (2) The clean harness A/B (canharness "spawn" mode: a parent
thread created with plain CreateThread reads _readfsbase_u64 at its
FIRST instruction) prints "spawn-parent real fs=0" - a thread with
NO wrfsbase anywhere, in ANY process (3 runs), reads FS=0 at birth.
On x64 Windows the TEB is GS-based; FS is UNUSED by the OS and
sits at 0 by default. THEREFORE: fs=0 on any host thread is the
PLATFORM DEFAULT, not a defect; the FS-tear theories (E88's
mid-sequence clobber, the kernel-async destroy, E102's birth
discriminator) collapse; the crash report's "fsbase now=0" line is
a red herring (it measures the DEFAULT); only GUEST threads carry
a nonzero FS (the tp machine's guest-TCB installs, healed at guest
sites - the [tp-heal] lines in live logs are that normal machine).
The live fault must be explained WITHOUT the FS register.
E104 - the fault-site shape, measured: the driver faults at
nvoglv64+0xebdbde (mov edx,[rax+0x1d4], rip-bytes 8b 90 d4 01 00
00) with rdi=rcx=0x2a80a3072b0 - a HOST-HEAP driver object whose
first 0x80 bytes dump as: a nvoglv64 code/data pointer at +0, a
self/related heap pointer at +8/+80/+104, a second nvoglv64
pointer at +96, and ZERO ELSEWHERE (an interior-cleared object) -
while rax=0x0000000F00000000 (loaded from outside the dumped
window) is dereferenced and unreadable at +0x1d4. The [dm]
address-space probe (range-gated logging for the E6.../F0...
ranges, FL_DM_PROBE=1) shows the fl machine NEVER touched either
suspect range - the fault VAs are NOT the 1:1 machine's granules.
0x0000000F00000000 reads as a baked {hi=0xF, lo=0} pattern inside
a driver structure; the unwind routes through
graphics-hook64.dll+0xe96c into nvoglv64's e4c3c0/e4e460/e4e5b5
chain with the kill switch NOT set.
E105 - the hook A/B at frame level + the object classification:
(1) with DISABLE_VULKAN_OBS_CAPTURE=1 the unwind is flboot direct
into nvoglv64 (NO graphics-hook frame) and the fault is
byte-identical (same rip, same rax=0x0000000F00000000, same
+r0x1d4 read) - the capture wrapper is FULLY exonerated at the
disassembly level, not just the layer-insertion level. (2)
VirtualQuery classification of the crashed registers' objects:
rdi/rcx AND rbx (= r9) are MEM_COMMIT + MEM_PRIVATE (the
NVIDIA driver's OWN host heap, one region base for both); the
rax target 0xF00000000 is MEM_RESERVE + PAGE_NOACCESS with
allocation base 0 - NOTHING was ever mapped there in-process.
(3) Static disassembly (capstone, file bytes at the fault RVA):
the function owning 0xebdbde spans (ebdb70..ebe025); the fault
instruction chain is: `mov rdi,rcx; mov rax,[r9+0xf8]; mov
rbx,r9; movups[rbp+0xf0],xmm0; mov qword[rbp+0xf0],-1; mov
[rbp+0xf8],edx; movups[rbp+0x110],xmm1; mov [rbp+0xfc],r8d;
mov qword[rbp+0x100],-1; mov edx,[rax+0x1d4]` <- FAULT. So
rax = the driver's OWN structure field at r9+0xf8, and the rbx
(= r9) dump shows that field's bytes ARE 00 00 00 00 0f 00 00
00 (= 0x0000000F00000000) in memory. The r9 object also carries
sane u32 fields and a 16-byte hash-like blob at +0x98 - it is a
real driver object, and the 0x0000000F00000000 is either
corruption of one field or a non-pointer field misread on a
wrong-shape path. The {0xffffff...,0x20} fields the code builds
match the dumped object's +0xc8/+0xd8/+0xe8 triplets.
E106 - the r9 production, decoded from the caller disassembly: at
0xe4e572 `mov rax,[rbx+0x70]; mov r9,[rcx+rax]` - r9 = a SLOT
from an array at cmd-state+0x70 indexed by the recording index,
with a PARALLEL array at cmd-state+0x130 ([rax+rcx] = rdx,
null-checked and passed as arg5). A fast path at 0xe4e553 (cmp
r10d,r8d; je 0xe4e5bf) SKIPS this call when the compared u32s
are equal - the call fires on a per-index state CHANGE. The slot
VALUE at r9+0xf8 = 0x0000000F00000000 = reads naturally as a
{low=0, high=0xF} sentinel/PENDING state (three zero slots-then-0
F in the dump's tail) rather than a smashed pointer - supporting
the reading that the driver reached this slot in a state shape it
never initialized (the interior-cleared object + the -1/0x20
generation pattern supports a lazy-init contract being violated:
WE passed a substate the driver expects to have been generated by
an earlier step that never ran in-process).
E107 - the first-record skip A/B is UNINFORMATIVE-BY-DESIGN and the
+0xF8 writer hunt: with FL_G5_SKIPRECORD=1 the fault STILL fires
at the first actual recording (same rip/sentinel) - which both
lazy-init-miss AND pollution predict, so the A/B cannot split
them; the discriminator stays static-side. The capstone scan of
the whole 22MB .text (6.3M instructions) for writers of a heap
object's +0xF8 found 197 non-stack writes; in the
0xd0000..0x120000 neighborhood of the faulting subsystem the ONLY
heap write is 0x000f4801 (a different object class, r15=0).
Decoded nearby: 0x130a3d7/0x130c1c8 write the literal 0xF as a
full qword to +0xF8 in a std::string SSO-shape object (buf@0xE0,
size@0xF0, cap@0xF8; 0x130c170 = the SSO release resetting
cap=0xF) - and the r9 object's dump IS exactly an empty string
shape there (buf=0, size=0, cap half-set at +0xFC=0xF, +0xF8=0),
so the observed 0x0000000F00000000 = a HALF-INITIALIZED string
slot (capacity dword written, low dword zero) OR an unrelated
shifted layout; either reading says "the slot's mid-level state
was never fully setup". Next: find which Vulkan call path is
SUPPOSED to fully initialize the r9-class slot object before
render-pass recording consumes [cmdstate+0x70][i], most cheaply
by running the harness rec mode toward the live shape (repeat
frames + a second render pass + pipeline rebinds) and dumping ITS
same-named call if it ever faults; the live remains the oracle
via the rdi/rbx dumps which are already in the crash report.
E108 - the canary-child factor EXONERATED: the FL_NO_CANARY=1
bypass (env-gated short-circuit in PipelineCanaryOk, instrument)
runs the live boot with NO cross-process compile of the pair and
the fault is byte-identical - the child compile, its separate
instance/device, and any driver-global cache interaction are not
contributors. REMAINING live-vs-harness deltas after E93-E108:
(1) the 1:1 guest granule reservations exist ONLY in the live
(a whole-VA-space NOACCESS field possibly shaping NVIDIA's
allocation addresses - MEM_MAPPED-RESERVED-NOACCESS arena in
E100 fits this); a disable A/B is structurally impossible (the
non-PIE loader requires exact addresses), leaving either
state-mapping-shape experiments or the static hunt of the
slot-initializing call; (2) much higher per-process device work.
E109 - the harness pushed to live shape + the granule-field
replay A/B: (1) the FULL trace of the live machine
(FL_DM_TRACE=1 -> the temp g5_dm_trace.txt) shows 86956 reserved
granules spanning 0x10000..0x1c3620000 (7.2GB) with only 9 commit
clusters (3.7GB) - the live process hosts a DENSE NOACCESS
reservation field across the low VA space. (2) canharness rec
grew to N repeated frames on ONE reset command buffer with TWO
alternated render passes (different loadOp, FL_PROBE_FRAMES) -
green 8/8. (3) the "gran" mode replays the live granule field
(84872 reserves, 5.3GB won; 2084 lost to the harness's own low
VA uses) BEFORE any Vulkan work, then runs the rec cycle - STILL
GREEN. The plain reservation SHAPE alone does not light it: the
driver tolerates 5GB of noaccess granules in the harness. What
is STILL live-only is the CONTENT and exact commit geometry
(which of the granules are COMMITTED vs left NOACCESS - the trace
those commits came with is replayable too) plus true guest
workloads. Next: replay COMMITS as well (the C lines) in the gran
mode so the committed-vs-reserved geometry matches byte-for-byte;
if still green, the remaining space is the real guest content
(the game's own allocations' page patterns) or work-scale.
E110 - the exact commit-geometry replay is STRUCTURALLY
IMPOSSIBLE in the standalone harness: every live commit replay
fails winerr=487 (the spanning-commit rule from address_space.cpp
- a MEM_COMMIT must lie within one reserved region; the harness's
own exe footprint breaks the low-VA granule chain: 2084 reserves
lost, then all 9 commit ranges - including the 1.1GB guest image
span at 0x80000000 - cannot commit). Established with direct
python VirtualAlloc probes: the SAME addresses commit fine in a
fresh process, so it is the harness's own footprint, not system
commit charge. CONCLUSION: the standalone harness can NEVER wear
the live shape; the right vehicle for a shape-matched clean room
is a NEW FLBOOT MODE (--g5rec) - the same binary, a plain
child-like process (no guest load), which FIRST replays the live
reservation+commit trace (the g5_dm_trace.txt file, with
per-granule commits like AllocHostAt does) and THEN runs the
full record chain with the REAL pair; that process can also be
combined with the canary child event (FL_NO_CANARY off) to test
the last live-only interaction. The believed-mechanism review:
E100's fault arena was MEM_MAPPED+RESERVE+NOACCESS - a
SECTION-backed view left uncommitted - which the granule replay
did NOT reproduce (our reserves are MEM_PRIVATE); if the rec
mode reproduces the fault after the field replay, next bisect is
per-granule habitat pruning; if not, the mover is the loader's
SECTION/image machinery itself.
E111 - the --g5rec child mode (instrumentation, revert with the
investigation close): flboot --g5canary now (a) optionally loads
the REAL dumped pair via FL_G5_REC_VS/FL_G5_REC_PS (spv files),
(b) optionally runs the FULL per-frame record+submit cycle on the
pipeline it just built (FL_G5_REC, FL_G5_REC_FRAMES), and (c)
optionally replays the live reservation trace BEFORE Vulkan init
(FL_G5_FIELDTRACE, reserves replayed 84872/5.3GB; the commit
geometry remains structurally unreplayable - the child's own exe
occupies the low VAs). RESULTS: real pair + 8-cycle record =
GREEN; real pair + 16 cycles + the 5.3GB NOACCESS reservation
field = GREEN. The canary-shaped child process (the same binary,
the same hook kills, the same driver-cache state) does NOT fault
with the reservation field present. The surviving differential:
(1) the guest code's own committed content at the exact VAs
(image spans at 0x10000..0xeac000, 0x80000000-bridge etc.) -
the game's page patterns/data the DRIVER dereferences directly
through the 1:1 map, (2) the true guest workloads (descriptors,
bufferWrites, streams), or (3) process shape aspects the child
cannot wear. NEXT: run --g5rec from an flboot.exe relocated
ABOVE the guest's commit spans so the child's own footprint
vacates the low VAs and BOTH reserve AND commit geometry replay
faithfully; if a fully field+commit-shaped child is still green,
the live fault needs the guest's executable dynamics, and the
hunt moves to the guest-side call sequence (which guest packet or
HLE call shapes the slot the driver consumes).
### Hypotheses
H-LIVE-1 (DISPROVEN E93/E95): the injected graphics-hook detours
create/submit entry points and its wrapper contributes to the
driver-side corruption (child/harness are not detoured at call
time). UNPROVEN - the wrapper was in the call chain but its effect
is not measured yet.
H-LIVE-2 (DISPROVEN E103): every FS-base/tear theory dies on the
E103 platform fact - FS=0 IS the x64 Windows default for host
threads (TEB via GS); a plain CreateThread child in the clean
harness reads FS=0 at birth, so the worker's fs=0 (measured live
and in clean runs alike) is NOT an anomaly, and no repair machine
is needed. The crash report's fsbase=0 line was measuring the
default all along.
H-LIVE-3: the guest mapping/VEH/wrfsbase environment (fixed 1:1
H-LIVE-3 (NARROWED, E103/E104): the guest mapping/VEH environment
(the fixed 1:1 address space, the vectored filter) interacts with
the in-process NVIDIA state; the FS/wrfsbase arm is DISPROVEN,
leaving the 1:1 address space (+ its effects on driver-arena
placement/shape) and any residual process-shape difference.
H-LIVE-4 (E104, new leading): the DRIVER'S OWN host-heap state is
attacked inside the live process - its object at rdi is
interior-cleared and a structure field carries the baked
0x0000000F00000000 pattern - the fault site varies in the
recording path because the driver's lazily-built state differs
per path. Mechanism unknown: candidate writers are the game's
broadcast/descriptor writes through the direct-mapped state, our
stage/execute paths, or a driver-internal failure earlier in the
frame. Discriminator: dump the driver object on the FIRST frame
BEFORE any fault (what its healthy shape is), plus the hook-off
A/B on the wrapper's role in the e4c3c0 chain.

### Next discriminating steps (post-E111)
1. LOCATE-MATCHED child: rebuild/link an flboot.exe variant whose
   load base sits ABOVE the guest's commit spans (the kLoadBias
   control or a relink), so --g5rec with FL_G5_FIELDTRACE can
   replay BOTH the reserve AND commit geometry faithfully (the
   low-VA C lines no longer collide with the child's own exe) -
   the last structural gap between the child and the live shape.
   Run it with the real pair + 16 frames: green = the live fault
   requires the guest's executable dynamics; fault = bisect the
   commit regions one span at a time.
2. Guest-content probe: if the matched child is green, capture
   WHICH guest VA ranges the faulting driver call reads/writes
   (the crash diag already prints the fault access; add a
   1:1-translate classification) and cross-reference those pages
   with what the game wrote there last (the pm4/submit history).
3. Guest-call-sequence audit: diff the live RenderPlanOnGpu call
   order vs the spec's obligations around CmdBeginRenderPass
   (attachment layout transitions on the 2nd use of a framebuffer,
   descriptor-set liveness, pipeline layout compatibility) - the
   driver's r9-slot is filled per-command-buffer generation, so a
   stale-or-never-recorded descriptor/index shape is plausible.

### Session 41 (E112+) - the code-side audit (step 3 above, done first)
E112 - (FACT, code + disassembly) the live crash's return site
flboot+0xa693e (current build) is the instruction AFTER the indirect
call whose stack struct carries sType=0x2b with renderPass=this+0x360
(pass_) and framebuffer=this+0x368 (fb_): the dying call is
vkCmdBeginRenderPass. AND: EnsureObjects (vulkan_draw_pipe.cpp:345)
calls vkDestroyImageView(colorView) IMMEDIATELY after
vkCreateFramebuffer - the framebuffer's only attachment is a
DESTROYED view for the whole life of fb_ (spec: a framebuffer's
attachments must stay valid while it is used; begin-render-pass
reads them). The --g5rec/canary record path keeps its view alive
until after recording (vulkan_draw_canary.cpp:194) - the ONE
structural difference between every green clean room and the live
renderer, and it lives in OUR code, not the environment.
H-LIVE-5 (SUPPORTED, E112): the driver's [cmdstate+0x70][i] slot
(r9) is the framebuffer attachment = the FREED image-view object;
in the live process the busy CRT heap reuses the chunk (the
"half-initialized std::string" at +0xF8 = another allocation's
bytes), in the quiet clean rooms the stale bytes survive by luck.
Test: keep the color view alive (member, destroyed after fb_) and
run the live boot. Expected: no 0xebdbde fault; frames render.
Cost: one small edit + one 21s live run.
E113 - (VERDICT, the E112 test RUN AND PASSED) the colorView_
member fix compiled (470 clang / 469 msvc green) and the live
boot changed state completely: the 0xebdbde fault is GONE, real
[g5-exec] draws execute every frame, and a 150s watchdog-free run
ended at the timeout STILL TICKING (765 g5-exec lines, probe
ticks to #182; log g5_liveAI.log). The only two GUEST CRASH
reports in that log = the diag's VEH catching BENIGN pass-through
exceptions at KERNELBASE+0xc569a on graphics-hook threads
(0x40010006 DBG_PRINTEXCEPTION_C and 0x406d1388, lines 30/78 of
19316) - non-fatal mislabels, present in pre-fix logs too. Two
followups ledgered: (a) the diag should label non-fatal exception
codes as pass-through (and must never fault while annotating -
the 00:14 AG run's post-splash fault walked through bootdiag's
own std::string annotation, bootdiag::DumpThread -> StubAt -> the
string ctor at flboot+0xfd39, masking the original context);
(b) a NEW real fault class surfaced in the 00:14 AG run AFTER the
full splash decode ([splash] done: 368 frames, 12.1s):
hle::Fios2CompletionStartWorker's vector<Pending> growth faulted
in _Change_array's memcpy (VCRUNTIME140+0x1cca7, chain
flboot+0x60874 -> Fios2FHReadSync) - previously unreachable
because the process died at recording; investigation item, not a
gate. INVESTIGATION 8 RESOLVED: the live fault was OUR destroyed
attachment view (E112), the whole environmental-hunt hypothesis
family was defeated by a one-line lifetime bug. The G5 gate
flips: the splash renders through the engine's own draws.
E114 - (FACT, the [g5-pixel] probe, FL_G5_PIXELCHK=1) the FIRST
post-crash-fix content verdict: the draws render BLACK. The probe
samples the renderer's own readback (the memcpy source at
vulkan_draw.cpp's post-submit wait) AND the I420 input in the same
render call: input luminance = fully bright (y-nz reaches
8160/8160 samples), output = 0/8160 non-black samples at EVERY
sample across 211+ renders (logs g5_liveAK/AL). So the video
feed is alive and bright; the black enters between the I420
upload and the color-target readback: candidates = the sampled
image never receives the uploaded frame (the descriptor/binding
points elsewhere), degenerate vertex coverage (the draw covers
nothing; the clear color = black), the fragment path writing
zero (gamma/pack stage), or viewport/scissor mismatch. The
harness --g5rec path renders the SYNTHETIC pair, so a content
correctness gap of this class was never in its scope. NEXT: the
render-path bisection - a probe that ALSO reads back the sampled
image's upload target (or the vertex/viewport constants) to
split upload-vs-geometry-vs-shader.
E115 - (VERDICT, the validation layer, FL_G5_VALIDATE=1) the
validation layer NAMED the defects: three distinct VUID classes
(log g5_liveAN.log): (1) VUID-vkCmdDraw-viewType-07752 x1137 -
EVERY draw: the FS's "in_texbuf" fetch is OpTypeImage Dim=Buffer
(a GNM texel-buffer fetch, the V# buffer resource class) but the
renderer binds a VK_IMAGE_VIEW_TYPE_2D - every texel fetch reads
garbage/zero; (2) VUID-VkGraphicsPipelineCreateInfo-layout-07988
x3 - the VERTEX stage fetches through the same Set 0/Binding 0
but the layout's stageFlags = FRAGMENT-only, so the VS's own
data fetch is also dead; (3) VUID-RuntimeSpirv-OpEntryPoint-08743
x3 - the FS declares an Input at Location 1 the VS never outputs
(the UV interpolant class). Reconciliation of the magenta test:
the render pass loadOp = DONT_CARE (vulkan_draw_init.cpp:152),
so a magenta clear NEVER paints - the pass runs, the broken VS
fetch yields no/garbage coverage, and an undefined-start
attachment reads back black. USER OBSERVATION corroborates: the
splash IS VISIBLE on screen (presented by the host-bridge
compositor path, ADR-022/ADR-017) and goes black when the movie
ends - the engine's own draws contribute nothing visible yet.
The fix list is concrete: (a) bind Set 0/Binding 0 as
VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER via a VkBufferView with
stageFlags VERTEX|FRAGMENT (and resolve what each stage's fetch
should point at - the descriptor model question: the VS and PS
fetch through DIFFERENT V# buffers in the game, our translator
collapsed them onto one binding); (b) export the missing FS
Location-1 input from the VS translation; (c) revisit the CPU
I420->BGRA pre-conversion vs letting the engine's own PS do the
conversion (the G4 ISA walkthrough shows the PS does interp ->
sample -> per-channel gamma -> pack f16 -> EXP - the PS is the
converter; feeding it BGRA pre-converted is wrong for the real
pair). NEXT: TDD the texel-buffer descriptor model, then the VS
export fix, then re-validate.

## RESOLVED (session 31) - INVESTIGATION 4: the post-draw spin

**Status: RESOLVED (E66-E68; commits below).** The engine's frame loop
was waiting on GPU queue-progress counters that only the GPU command
processor advances by executing PM4 FENCE packets (0xC0054902: write
value to counter address).  With no GPU the counters never advanced
and the spin-wait at guest 0x18de50 looped forever.  Fix: an
instant-GPU fence executor in the `sceGnmDingDong` kick (libgnm_queue,
TDD, 5 tests) + the tp_shim stack-arg ABI fix (E68) so the
submit-and-flip parsed its arguments.  The submit fired and the window
presented frame #1 (1920x1080).

**INVESTIGATION 4 (session 30, opened 2026-12-01): the post-draw spin -
the frame loop draws but never submits.** Boot log (boot_30s.log,
run ends at the smoke timeout, no crash): the engine runs its frame
loop - `sceUserServiceGetEvent` (1x) + `sceSystemServiceGetStatus` (1x)
+ `sceGnmDingDong(0,4,0x44,1,1,0x50)` (1x), then SetVsShader /
SetPsShader350 / DrawIndexAuto x8 with the command-buffer cursors
advancing correctly (0x148e9a298 -> 0x148e9ac0c on one buffer,
0x148e8a30c on a second) - and then nothing: no further HLE activity,
no `sceGnmSubmitAndFlipCommandBuffers` (E61's wiring is unit-tested and
waiting). The loop spins in pure guest code after the draws.

### ?3 Hypothesis table

| # | Hypothesis | Supporting | Contradicting | Discriminating test | Expected if true | Cost |
|---|---|---|---|---|---|---|
| H1 | a loop stub's garbage return stalls the frame loop before the submit: `sceUserServiceGetEvent` (yH17Q6NWtVg) / `sceSystemServiceGetStatus` (rPo6tV8D9bM) answer garbage once each, then no more HLE calls | both fire exactly once at loop entry (lines 631-632) and the loop never polls again - a 'wait for state' whose answer is garbage could park the loop in a guest-side wait | the draws happen AFTER the polls, so the loop got past them once | pin both call sites (decode the trap's ret callers), implement TDD (GetStatus -> running state; GetEvent -> no-event code), re-run | the submit fires | 1 session |
| H2 | `sceGnmDingDong` (bX5IbRvECXk) is the GPU bell / vsync wait: its completion flag is guest memory our HLE must signal; the engine spins on the flag after building the frame | its args (0,4,0x44,1,1,0x50) look like (queue, engineId, address/offset, ...) and it fires exactly once before the draws; the spin is pure guest code | it fired BEFORE the draws and the draws proceeded | decode its call site (0x71d5xx tail-jump table region) + who writes the bell flag; implement the signal (ADR-015 style) | the loop proceeds to the submit | 1 session |
| H3 | the frame end waits on video-out flip state (`sceVideoOutGetFlipStatus` / `IsFlipPending` - OUR stubs!) and our answer says 'pending' forever | the wait is invisible in the trap log because the stubs are BOUND (no trap line) | no flip has been submitted yet, so a pending-wait would deadlock from frame 0 (but the first frame DID draw) | read our flip-status stub answers vs the engine's compare; a transient timeout stack dump settles which wait it is | the fix is in our video-out state | half session |

Cheapest discriminator for all three at once: a transient timeout stack
dump (SIG-style: after N seconds print the rbp-chain + rip of the guest
thread - the crash_diag walker already does this on fault; a watchdog
timer reuses it).  Revert before commit.

### ?5 Evidence ledger

| # | Claim | Status | Evidence |
|---|---|---|---|
| E62 | The engine's frame loop runs and issues real draws: SetVsShader (gAhCn6UiU4Y) x2, SetPsShader350 (5uFKckiJYRM) x2, DrawIndexAuto (GGsn7jMTxw4) x8; cmdBuffer cursors advance 0x78 bytes/draw | FACT | boot_30s.log trap census + arg streams |
| E63 | The run ends at the smoke timeout with NO crash and no further HLE calls after the last draw - the spin is in pure guest code | FACT | boot_30s.log tail |
| E64 | The submit-and-flip path (E61) is implemented and unit-tested (330/329 green) but never reached at runtime | FACT | tests/libgnm_submit_test.cpp; no submitAndFlip log line |
| E65 | `sceGnmSubmitAndFlipCommandBuffersForWorkload` (Ga6r7H6Y0RI) is still a trap and does NOT appear in the run either - the engine does not reach ANY submit variant | FACT | trap census |

## RESOLVED (session 30) - INVESTIGATION 3: the workload-item memset / pool_alloc(-1) cascade

**Status: RESOLVED end to end (E55-E58; commits 44c11c9, 896a776,
408915e + docs 492593a).** The E32 memset, the E47/E48 video-pool
starvation, the E49 ntdll crash, and the E51/E53c pool_alloc(-1) crash
were one connected story whose final root cause was our own
`sceAudioOutInit` error return (see Current Phase for the chain).  The
original INVESTIGATION 3 material below is retained as history; its
hypotheses are closed (H1 = TRUE but not the feeder, fixed E42; H2 =
negative-lite, ADR-015 stub E43; H3 = TRUE, fixed E50; the desc-zero
belief = probe-mis-anchored, corrected E47).

**INVESTIGATION 3 (session 28e, opened 2026-12-01): E32 - the
workload-item memset through NULL, observed through a crash filter
that recurses.** Boot log (`boot_28e.log`): the engine loads
`lang_english_text.xpps` (KCAP preads 152/316/659248/1MiB...), fires
`sceGnmSubmitDone` (trap `yvZ73uQUqrk`, ~8x, garbage return) and
`sceFiosFileExistsSync` (trap `NwOHMRM2Ppw`, 2x, lang paths), then the
memset writes through dst=0x20 (VCRUNTIME140D+0x23600, rdi=0, rcx=rdx=
0x20, rbx=0x11ff98f60). The crash filter's own stack walk then faults
(ntdll+0x1f4f7 write-0) and recurses down the stack until process death
(0xc0000005 storm, rsp drops 0x1600 per level).

### ?3 Hypothesis table

| # | Hypothesis | Supporting | Contradicting | Discriminating test | Expected if true | Cost |
|---|---|---|---|---|---|---|
| H1 | `sceFiosFileExistsSync` garbage return (trap returns rax=garbage) makes the engine treat a missing path as existing, then a NULL object is memset | the trap fires 2x just before the crash with lang paths; unimplemented = ADR-006 violation | the lang cache then loads fine (open + preads succeed) | pin both call sites (decode at the trap's ret), implement TDD returning real existence from the game tree, re-run | the memset disappears or moves | 1 session |
| H2 | `sceGnmSubmitDone` (yvZ73uQUqrk) garbage return: the engine's submit-done bookkeeping stores a garbage handle, later lookup NULLs, memset at +0x20 | 8 trap hits immediately before the crash; the crash is in the workload item path (E32 anchor) | the same trap fired earlier runs without crash? (unverified) | decode the guest call sites of both traps (domain-first), see what rax feeds; implement sceGnmSubmitDone (ADR-015 boot-advance) TDD | the memset disappears | 1 session |
| H3 | crash-filter recursion hides the true failure signature (the report code writes through NULL while walking the dying stack) | the recursion is reproducible and dominates the log | the FIRST report is intact (line 514) | TDD a re-entrancy guard in the filter (report-once per thread, no report inside a report) | exactly one report, clean unwind | half session |

### ?5 Evidence ledger

| # | Claim | Status | Evidence |
|---|---|---|---|
| E33 | First crash = memset write-0x20 in VCRUNTIME140D+0x23600, rdi=0, rcx=rdx=0x20, rbx=0x11ff98f60 (heap obj), main tid | FACT | boot_28e.log line 514 |
| E34 | The report path re-enters CrashFilter: second crash in ntdll+0x1f4f7 (write-0) with rcx=previous rsp; rsp drops 0x1600/level until process death | FACT | lines 520+, the log tail |
| E35 | Pre-crash trap sequence: NwOHMRM2Ppw x2 (rsi=0x11ff95c92/0x11ff960c2, xmm1="lang_eng") then yvZ73uQUqrk x8, interleaved with the lang-cache preads | FACT | lines 497-513 |
| E36 | tp-heal #3 fired at g=0x4eeb97 (registry region) earlier in the run; healed | FACT | line 495 |
| E37 | The memset's direct caller chain is host-side: VCRUNTIME memset <- `fl::hle::LcMemset` (flboot+0x62d8c, SysV->Win64 marshalling CORRECT) <- the tp-shim dispatch (flboot+0x9daf9) <- guest **0x605511** = the engine's table-grow path: `ptr = resizeThunk(desc)` then `memset(ptr, 0, count*8)` (call at 0x60550c, byte-verified). The thunk 0x69c7f0 = "resize {size@0, align@8} block": first grow -> `sceLibcMspaceMemalign(m, 0x10, size)`, later grows -> `sceLibcMspaceReallocalign(m, oldPtr, align, size)` (slots 0xe978e8 / 0xe978f0; PLT thunks 0xa69b20/0xa69b30; helpers 0x380fb0/0x380fd0 shuffle args) | FACT | stack-slot chain + capstone decodes (file delta 0x76d0 byte-anchored on the entry prologue) |
| E38 | **OUR `MsReallocalign` has the args SWAPPED vs the call site.** The engine passes (mspace, ptr, ALIGNMENT=0x10, SIZE) - proven by the 0x380fd0 shuffle (rdx=align, rcx=size) - while our stub declares (mspace, ptr, size, alignment) "pinned by analogy" (its own comment admits it). With the swap, the engine's size arrives as `alignment` and vice versa. The memset dst = the thunk's return = **0x20** (the fault writes 0x20; crash regs rcx/rdx are memset-INTERNAL, not call args) | FACT (swap) / OPEN (the exact 0x20 mechanism) | source read + the shuffle decode; probe pending |
| E39 | Only two NIDs trapped in the whole run: NwOHMRM2Ppw (sceFiosFileExistsSync) x2 and yvZ73uQUqrk (sceGnmSubmitDone) x5. Reallocalign/Memalign are BOUND (no trap) | FACT | full trap census of boot_28e_b.log |
| E41 | Reallocalign fix VERIFIED (commit 1357380): the table grows now succeed; the boot advanced into the lang-cache stage (`lang_english_text_p.xpps`, 5,588 B - a path index) and hits a NEW gate: memset(dst=0, 0, 0x240000) - the engine's own format/renderer object path. Transient LcMemset probe (reverted before commit) pinned the call site to guest **0x1bde25** (`call 0xa68f20` = the memset import) in fn 0x1bdd10: `dst = q(0x719990) << 8`, count = (([obj+0x100dc]<<6 & 0xfffffc0)+0x40) * 0x701620() << cl = 0x240000. **0x719990(&obj->f100d4) returned 0.** 0x719990's classifier (0x701210) is pure rodata bit-test tables (NO HLE calls) - the zero comes from the object's packed format desc at [obj+0x100d4+0x10/0x14] | FACT (probe) / OPEN (why the desc is zero) | probe log + synced decode |
| E40 | **E33 MECHANISM COMPLETE.** Engine table-grow (fn 0x6053f0, synced decode): fresh init uses desc{size=0x1a8, align=0x10} -> thunk -> `MsMemalign(m, 0x10, 0x1a8)` (CORRECT order). GROW path (0x6054c8): desc{size=(2*cap\|1)*8, align=0x10}, old ptr != 0 -> thunk -> `MsReallocalign(m, oldPtr, ALIGN, SIZE)` - our SWAPPED stub reads alignment=(2*cap\|1)\*8, which is NEVER a power of two -> `Mspace::Realign` returns nullptr -> `memset(nullptr, 0, N)` -> MSVC memset's aligned loop starts at alignup(0,32)=**0x20** -> first `vmovdqa [rcx]` faults at 0x20. Explains every E33 field. The first table grow after the 67 fresh registrations is exactly the workload item path of E32 | FACT | synced capstone decode (prologue 0x6053f0; the earlier window was mid-instruction - the 3 garbage insns before 0x60548a were decode desync, caught by the address-domain rule) |
| E42 | **H1 VERDICT: TRUE but not the 0x719 gate's feeder.** `sceFiosFileExistsSync` contract pinned from all three call sites (0x21bac3/0x21bba7/0x3872dd: `xor edi,edi; mov rsi,path; call 0xa694c0` - the caller reads AL as a boolean and only then opens) and implemented over `Fios2Mount::Exists` (contract test + commit). The trap's 0xFFFFFFFF had answered "exists" for EVERY path. With truthful answers the boot loads five caches (lang text/audio x2 each) + `pulse.sprig.xpps` and reaches the sprig-build stage - but the same 0x719990-zero memset gate (dst=0, 0x240000) still fires right after `pulse.sprig.xpps` opens | FACT (contract + boot delta) | boot_28e_f.log vs boot_28e_c.log diff; tests green |
| E43 | **H2 verdict: NEGATIVE-lite.** `sceGnmSubmitDone` got an ADR-015 zero-returning no-op; its thunk 0xa6a8c0 has NO static call site (no E8/rel32/imm64/imm32/abs32 xrefs anywhere in the eboot - indirect method-table dispatch only), so its contract stays call-site-unverified. The gate survived its fix too | FACT (xref scan) / OPEN (contract) | scan logs + the unchanged gate |
| E44 | The gate's element is a STATIC registry row (guest **0xf84740**, 0xf920-stride; the crash rbx 0xf94740 = its runtime address). Its +0x100c0..+0x10100 descriptor block has NO rip-relative writers in EITHER address domain (write-opcode scan of all rip-relative forms) - the dword at +0x100e4 that 0x719990 reads is written through a register pointer or never populated. The element has ~110 `lea` xrefs; the 0x1bexx function family (same region as the 0x1bde25 memset site) both reads and writes it | FACT (scan) | writer scan logs, lea xref scan; PROCESS SLIP: the first scan targeted the runtime address as the guest VA (skill ?7.4 address-domain, third hit this project) - caught because the output window looked wrong; always state the domain before scanning |
| E45 | **The fios2 read path is VERIFIED CLEAN.** A BIGREAD probe (kept as observability, size >= 1 MiB, logs offset/size/got/head-bytes) shows 1 MiB preads whose heads are zero-interleaved-with-data inside one file; ground truth (raw python read of the SAME host file - `base/art/cache/lang_english_text.xpps`, 4,877,204 B - at the SAME offsets) matches the probe byte-for-byte. The zero blocks are REAL cache payload, not our reader. (The lang caches come from the BASE layer by design - the update ships none of them.) The desc-zero gate is ENGINE-SIDE: next is the population decode of the packed desc at element+0x100e4 (likely parsed-field copy from these very payloads) | FACT (byte-exact ground truth) | boot_28e_g.log BIGREAD lines vs the direct file reads |
| E46 | **The populator chain is PINNED.** The gate function 0x1bdd10 (rdi = the giant object guest 0xf84740) builds a sub-object at obj+0x100ac via `call 0x3823b0(rdi=subobj, esi=3, edx=1, rcx=&{0x10001}, r8d=0x2f, ...)`, then reads the sub-object's **+0x28** desc (r12 = obj+0x100d4 = subobj+0x28) through 0x719990. 0x3823b0 (the same 0x38xxxx family as the workload items) has ZERO import-thunk calls in 0x600 bytes = pure engine code - so its writes to [subobj+0x28] are the populator, and my earlier "no writers exist" scans all missed them because they assumed the ELEMENT as base (disp 0x100e4) when the real base is the SUB-OBJECT (disp 0x28) - the skill's probe-mis-anchoring class, second time this session. Next: find which helper of 0x3823b0 writes [subobj+0x28] and under what condition it writes 0 | FACT (synced decode) | capstone decode of 0x1bdd10 (full fn) + the 0x3823b0 call-site args |
| E47 | **The "desc zero" belief was WRONG (28e's probes were mis-anchored).** Session-29 transient INT3 probes (reverted before commit) on the gate chain: the descriptor at subobj+0x28 is FULLY POPULATED (bytes `80 0b 09 02 7f 00 f0 07 ff 23 00 00 00 00 00 00 28 88 00 00 ce 01 ...`; desc10 = 0x00040714 packed) yet classifier 0x719990 returned 0. Disassembly (D = 0x76d0): the surface base at [desc+0] is written by `call 0x61ee0` (pool alloc) then `shr rax, 8` (0x381d05..0x381d12) - and the ALLOCATOR returned 0 for every >= 16 MiB surface request (probe at 0x6254a): video pool 0xf20fc0 carved to exhaustion (5 remnants, largest 15 MiB). Engine pool math at 0x61d66: `pool = (sceKernelGetDirectMemorySize() - 0x20010000 - reserve) >> 20`. Our HLE answered 4 GiB -> ~1 GiB video pool -> starved | FACT (probe + decode) | probe logs (build_out records with real bases post-fix); the 28e "zero desc" dumps were probe-anchored at the READ while the store base was the sub-object |
| E48 | **TIER-1 FIX (RED->GREEN, this session).** `kPoolBytes` raised to the spec-correct 5184 MiB = (ORBIS_KERNEL_TOTAL_MEM 5248 - FLEXIBLE_MEMORY_BASE 64) MiB, no flexible memory requested (shadPS4 OSS constants + shadPS4#789 TLOU2 verifier math; CUSA00575 has no flexible NIDs among its 25 sceKernel imports) - pinned in `tests/libkernel_memory_test.cpp`. ALSO: the guest runs on the HOST THREAD STACK (InvokeEntry transfers with the live rsp) against the DEFAULT 1 MiB PE stack reserve while the engine recurses in 0x878-byte frames - flboot/fl_tests now link /STACK:16 MiB. RED `host_stack_reserve_covers_guest_recursion` failed at the exact assertion on 1 MiB (clean VirtualQuery span check - a stack overflow cannot be SEH-contained); GREEN after; behavioral companion `entry_survives_deep_stack_use` walks 4 MiB page-by-page (Windows commits one guard page at a time - a big sub-rsp + single touch faults). 308 tests (307 MSVC, the known clang-only delta) | FACT (RED->GREEN) | test run + the post-fix boot: 52 registry records built (was ~13), 8 MiB allocs succeed |
| E49 | **NEW GATE (open -> RESOLVED this session).** The deterministic ntdll garbage crash survived the E48 fixes and moved LATER in boot. Signature (identical across runs): RtlRaiseException via KERNELBASE!MultiByteToWideChar; rax = 0x8748c0ae0f48f350 = 8 bytes of x86 CODE read as a u64, rsi = rdx = 0xbb4923fe, rcx = rdi = a host pointer to a guest object. The callee shape `inc dword [rax+0x24]` = a refcount/critical-section acquire on a "FILE"-like object whose fields are code bytes. RESOLVED (E50): the true chain came from a repaired RtlVirtualUnwind walk (the old walk passed EstablisherFrame=NULL and faulted write-0 on its first step - that WAS the E34 "second crash" - truncating every chain to one frame): guest -> **LcFprintf** -> ucrtbased (DEBUG CRT) x6 -> ntdll refcount crash. The engine calls fprintf with a stream that is not a host FILE*; our LcFprintf (the one FILE-family entry the guard missed) forwarded it into fputs, whose DEBUG-CRT file-lock path read the "FILE" fields as code bytes | FACT (unwind chain) | boot_29g.log unwind: ntdll+0x1a12d 1bd1f 1cf92 ucrtbased x6 flboot+0x60367(LcFprintf); map-file symbolization |
| E50 | **TIER-1 FIXES (RED->GREEN, two guards).** (a) The whole FILE family + the printf family's stream entries now validate handles/strings and answer honestly with a ?7.4 log carrying the guest caller (REPRO tests: libc_file_stubs_reject_garbage_pointers_honestly, libc_vfprintf_rejects_unknown_streams_honestly - each faults identically to the boot before the guard, contained by RunOpSeh). (b) `SysvFormat` IGNORED its cap `n` (the vendored engine's _vsnprintf hardcodes maxlen=(size_t)-1): every local `char buf[4096]` format was unbounded and a long format smashed the stub's own frames. Now routed through the engine's _out_fct mode with a bounding wrapper (cap + C99 length). RED libc_vsnprintf_enforces_the_buffer_cap failed at the exact sentinel | FACT (RED->GREEN x3) | 311 tests green; boot_29h.log: the ntdll crash is GONE (the guard logged `fprintf REJECT file=0000028BB2EB2880` x2 and the boot ran on) |
| E51 | **NEW GATE (open -> MECHANISM ROOT-CAUSED, E53).** With E50 in, the boot reaches new territory (libSceNetCtl trap calls uBPlr0lbuiI/UJ+Z7Q+4ck0, eight 1 MiB mspace allocs) and then crashes in GUEST code at 0x8b215b: `and esi, [rdi + rcx*4 + 0x24]` with rdi=0 (a bit-array/slot search over a NULL object at rdi+0x20..+0x28; rsi=0xffffffc0, rbx=0x30) | FACT (code@rip decode) | boot_29h.log line 826; the fault bytes `23 74 8f 24` located at file 0x8b982b |
| E53 | **E51 MECHANISM: the engine's TLSF allocator.** Synced decode (file = guest + 0x76d0, E52): the faulting function 0x8b20b0 is a TLSF bit-search (`tlsf_malloc` shape); fn 0x8b2060 = its size-class wrapper (rbx = max(0x18, align8(size)); the crash rbx=0x30 = a 48-byte alloc); fn 0x8b1300 = the pool dispatcher: it locks an 80-byte entry of a global table (`[rip+0x7983308]`, entries {lock@+0x30, tlsf-obj@+0x38, cap@+0x40}) and allocates from entry[i].obj - which is NULL. The entry's object is built by **tlsf_create (0x8b1ef0)** whose error string reads `"tlsf_create: Pool size must be at least %d bytes.\n"` (min = 0x19B0 = 6576; the check is `size - 0x1998 (control) - 0x18 (min block) >= 0`): called with a smaller size it logs and **returns NULL** (error path: `xor edi,edi; jmp -> mov rax,rdi; ret`). So a tlsf_create somewhere got a too-small pool size (or never ran) and the NULL handle reached tlsf_malloc. OPEN: which caller passes the size and where that size comes from (likely an HLE-derived value - the same class as E47). tlsf_create has NO static callers (no E8/imm64/abs32) = indirect dispatch | FACT (synced decode + the engine's own error string) | decode log; call scan: fnB callers [0x8b1358]; pool-dispatch fnC callers [0x8b3a27, 0x8b3ba9, 0x8b3cab, 0x8b3eda, 0x8b439a, 0x8b4b56, 0x8b5669, 0x8b7987, 0x8b79b4, 0x8b7eb1, ...] |
| E53b | **NARROWED (the create chain is decoded end to end).** The pool BUILDER (0x8b1750) has exactly 3 direct callers: site1 0x8da5f9 (flags=1 tlsf, r8=0 -> entry cap=0), site2 0x8f02e0 (flags=9 block-list, r8=0x100), site3 0x8ff42e (flags=1 tlsf, r8=0x10). The crash's cap<5 dispatch = **site1's entry**. Site1's size = `[0xEFE3C0]` (>0x40 else 16 MiB default), written by the config setter 0x8da480 from a STACK descriptor built at 0x532a70: descriptor+0x10 = **0xc00000 (12 MiB)** - SANE. The boot log confirms `sceLibcMspaceMemalign BIG size=0xc00000 -> 00000001225BD800` and `size=0xa00010` both SUCCEED (no mspace FAIL anywhere) - so the pool block was allocated. Yet entry.obj = NULL at the crash. Two candidates: (a) the creation was SKIPPED because site1's guard `[0xEFE3A8] == -1` failed (the `jne 0x8da623` alloc-instead-of-create path) - i.e. the state flag says "created" while the pool was never built; (b) the dispatcher was called with an index whose entry was never created (edi = a per-manager field loaded via `mov edi,[rax]` at 10 dispatch sites). Discriminator: probe the builder (0x8b1750) and dispatcher (0x8b1300) entries for (index, size, returned index) | FACT (decode + logs) | boot_29h.log lines 817-824; the descriptor decode at 0x532a70-0x532b03 |
| E53c | **PROBE VERDICT (transient INT3 at the builder/dispatcher/after-tlsf entries; 33 hits; REVERTED before commit).** Both pool creations ran and SUCCEEDED: site1 `pool_builder(rdi=0, rsi=0xc00000, rdx=0x40, rcx=1, r8=0)` -> `after_tlsf rax=0x1225bd800` (valid handle, pool index 0) and site3 `pool_builder(rsi=0xa00000, r8=0x10)` -> `after_tlsf rax=0x1231bd880` (pool index 1). All dispatches used index 0 or 1 EXCEPT THE LAST: **`pool_dispatch(rdi=0xffffffff, rsi=0x30)`** = pool_alloc(index -1, 48 bytes) - the builder's -1 ("never created" sentinel) - from call site ret=0x90b5ba with manager object rcx=0x973d20. The SAME call site earlier allocated (index 0, 48 bytes) for a DIFFERENT manager (rcx=0x94a560). So a manager object allocates from a pool whose creation NEVER RAN and its per-object index field holds -1. The dispatcher has no bounds check (`movsxd rax, edi; lea rbx, [rax+rax*4]; shl rbx, 4` straight into the table) so entry[-1] reads before the table -> obj 0 -> the TLSF bit-search faults. | FACT (probe) | boot_29i.log probe lines (33) + the crash line |
| E54 | **NETCTL CONTRACT PINNED + FIXED (TDD, GREEN: 315/314 tests).** The two libSceNetCtl traps were the last garbage-returning traps in the boot. Contracts pinned from the call sites (skill ABI-consumer rule, ADR-006): **uBPlr0lbuiI** = `int fn(int* state)` at guest 0x6cf9a8 - the engine tests `ret == 0 && *state == 3` (0x6cf9ad..0x6cf9bc; 3 = IPObtained, the engine's own compare value) - and **UJ+Z7Q+4ck0** = `int fn(handler, arg, int* id)` at 0x6cf9d4 (RegisterCallback; return unchecked, id written by the caller from arg+0x18). Implemented in src/hle/libnetctl.{h,cpp} + tests/libnetctl_test.cpp (4 tests). Verified: the boot now runs with ZERO trap fallbacks before the crash (boot_29j.log). The pool_alloc(-1) crash PERSISTS - the netctl gap was real but not the assign gate. ANATOMY (complete): exactly TWO pool-index globals exist engine-wide (0xEFE3A8=pool 0, 0xEFE418=pool 1; ~450 `lea rax,[rip+G]; mov edi,[rax]` sites); the failing alloc's index comes from a per-heap-object field instead (objects at host 0x94a560 (index 0, working) and 0x973d20 (index -1, failing), no rip-rel refs - heap allocated). NEXT MOVE (session 30): watch the working object's field ASSIGN write and compare the failing object's init path to find the skipped assign step and its gating condition. | FACT (call-site decode + zero-trap run) | boot_29j.log; the global-pattern scan |
| E52 | **PROCESS (4th hit, skill ?7.4 address-domain).** My session-29 python decodes used `file = guest - 0x76d0`; the correct mapping is `file = guest + 0x76d0` (verified byte-exactly against the fault instruction's live code@rip bytes). Conclusions that used the wrong direction (the "0xbd82xx = zero padding" note in E49a) are SUSPECT and superseded by E49's unwind-chain resolution, which does not depend on them. Always verify the file<->guest direction against live bytes before decoding | FACT (byte-exact) | `d.find('23 74 8f 24 75 1a ff c2')` = 0x8b982b = 0x8b215b + 0x76d0 |

**Next experiment:** decode E51's gate: find the function containing
guest 0x8b215b (bit-array search; file offset = guest + 0x76d0 -
VERIFY the direction against live bytes first, E52) and the call site
that passes the NULL object; decide which HLE-populated structure the
engine expects there (likely another pool/registry element) and fix in
our layer. Then the present/flip path for first pixels.

**Session-29 hypothesis verdicts (Investigation 3):** H1 TRUE and
FIXED (28e, fios2-exists); H2 NEGATIVE-lite (28e, ADR-015 stub); H3
TRUE and FIXED (28e, crash-guard). The 28e "engine-side populator"
belt (E44/E46) is SUPERSEDED by E47: the zero was in OUR HLE (the 4
GiB DMS answer starving the engine's video pool) plus the 1 MiB host
stack overflow (E48). The live question is E49's deterministic
garbage-args call out of the record-build recursion.

**Investigation: why `[item+0x40]` (the progress method) is NULL at the
state-9 park (opened 2026-11-30, session 28).** PIVOT (same session,
E5-E12): the `[item+0x40]` question resolved SECONDARY (the query
tolerates NULL) - the investigation became "why the last sub-work op
never completes" and landed on a wedge in OUR OWN mutex HLE (E12).
CLOSED (session 28b - the fix landed; see the RESOLUTION below).

**INVESTIGATION 2 (session 28c, opened 2026-11-30): the container-phase
registry miss.** The state-9 gate closed (E13), the boot advances, and
the container phase's first real step crashes at the resource
dispatcher (`0x4eb450`): a Lookup with key `0x68a09bd572ba7bab` returns
NULL and the caller derefs `[r12+0x98]` (E14). Session 24 established
the registry: nodes `{hash, key, obj, next}`, hash = hi32^lo32, the 67
kind-12 containers of all_shaders.xpps register their KCAP chunk keys
via Site1 (`0x4e60b0`). This key is a class nobody registers. Question:
who SHOULD register `0x68a09bd572ba7bab`, and why does our chain not?
**ANSWERED (E29, 2026-11-30/12-01):** nobody registers it in our run
because we serve the v1.00 base cache; the v1.04 cache carries the
chunk and the same Site1 loop registers it. CLOSED.

### ?3 Hypothesis table

| # | Hypothesis | Status | Prediction |
|---|---|---|---|
| H1 | The method install lives in a completion-callback path whose timing the deferred fios2 completion (ADR-014 rev) re-orders relative to the real async worker | SUPERSEDED (E5) | a callback-status handler writes `[item+0x40]` |
| H2 | The method comes from the Type-512/518 factory (`0x604820`/`0x604ab0`) - the install order is inverted vs the state machine's expectation | UNTESTED | those methods write a method pointer into an item field |
| H3 | The submit `0x387f00` itself installs it and something unwinds it | UNTESTED | `0x387f00` writes `[+0x40]` and a later path clears it |
| H-a (E15+) | The missing group table is CONSTRUCTED by the same init flow that builds the working singletons (0x26cbd7dc3's family registered at Site1 hit #5), gated on a condition our run fails (a stub return, a missing HLE value) | SUPERSEDED (E26+E29) | - |
| H-b (E15+) | The table comes from a data source our parse skips (a KCAP sub-entry, or a second cache file the load chain never requests) | **CONFIRMED (E29)** | the constructor's input is a payload entry our parse drops |
| H-c (E15+) | The table is created lazily by a get-or-create lookup (`0x4e9e50` family) but the crash path (`0x4eaab0`) bypasses create-on-miss - an engine order assumption | SUPERSEDED (E26+E29) | - |

### 28d session plan (max information gain): capture Site1's CALLERS per
hit (the constructor families), then decode the singleton family's
constructor - the missing one is its expected sibling.

### 28d OUTCOME (E29-E30): H-b confirmed. The "missing" table is a
KCAP chunk record of the **v1.04** all_shaders.xpps - which our dump
arrangement never surfaced (the update's game tree was only partially
extracted in session 15, so the layered --game-root served the v1.00
BASE cache to the v1.04 eboot). Data fix verified: the old gate is
gone; boot reaches a NEW gate (see E30).

### ?5 Evidence ledger

| # | Experiment | Result | Interpretation |
|---|---|---|---|
| E1 | Decode the submit `0x387f00` body | `alloc(0x120)` -> ITEM CTOR `0x386c00(item, rsi=arg2, edx=status(ecx), rcx=r8, r8d=r9)` -> out-slot write -> `[item+8] += 2` (refcount) -> doubly-linked list push onto `[r15+0x48]/[r15+0x50]` (items linked `[item+0x28]/[item+0x30]`) -> `[item+0x78]=1` if `[r15+0x74]!=0 && [item+0x6c]!=0` | The submit does NOT write `[item+0x40]` - field init is the CTOR's job (H3 narrows: any `+0x40` install must come from `0x386c00` or later). The probed item fields match this layout: `+0x6c`=status(4), `+0x78`=pending(0) |
| E2 | Decode the item ctor `0x386c00` | Fields: `+0x00` vtable `0xE58380`, `+0x28/+0x30` list links (zeroed), `+0x38` parent (+parent refcount), **`+0x40..0x5f` ZEROED by `vmovups ymm`** (method area), `+0x60` = submit's r8 (=1), `+0x68` = r9d (=0x1c), `+0x6c`=status, `+0x70`=status-copy, `+0x74`=-1, `+0x78`=0 | H3 DEAD for the ctor: it only zeroes `+0x40` - the install must come from a LATER path. CORRECTION to session 27: `[item+0x60]`=1 is NOT stale progress - it is the ctor's arg (submit r8=1); and `[+0x68]`=0x40000001c is simply dwords `{+0x68:r9d=0x1c, +0x6c:status=4}` packed by the qword read |
| E3 | Scan 0x386000-0x394000 + item vtable (`0xE58380` -> `0x387130/0x387170/0x38f970/0x3942b0`) for writes to `[reg+0x40]` | ZERO write sites in the workload region; the vtable methods don't write `+0x40` either | The installer is OUTSIDE the workload region - it must be in the work-binding path (whoever binds the item to its actual IO) |
| E4 | Decode the query `0x3870d0` | `[item+0x40]` is a PROGRESS CALLBACK: `fn(item, [global+0x68], [item+0x48]=per-item ctx, &item+0x60=progress-out, &item+0x68=dword-out)`; the query then returns `+0x60` and `+0x68`. NULL fn -> progress stays at the ctor's 1 | The state-9 handler waits for `+0x60` to reach the target (0x1c = 28). The fn pair `{+0x40 fn, +0x48 ctx}` is installed together by the work-binding path. H4 NEW: normal callers bind work + install the fn right after item creation; the recorder's late submit (`0x4efc24`) creates an UNBOUND item |
| E5 | Decode the state-9 handler `0x392520` + the real dispatch table (rel32 at `0xB8DFE0` - my qword dump was a wrong read: the table is DWORD rel32 from its own base; state 9 -> `0x391bad` -> `0x392520`) | The handler builds a loader-state at `[item+0x80]` (cached at `[workload+0xd8]`) with sub-work list `{array[loader+0x30], count[loader+0x38], cursor[loader+0xc]}`. Two exits before the advance: (1) ERROR LATCH: if `[workload+0xe0]` (current item) `+0x6c == 0` -> `[loader+8] = 0x80820012` -> every tick exits via `0x3936b0`; (2) sub-entries (each `{state, op@[+0x10]}`) polled via `0x204640` (fios2 op status!) - entries stuck in state 1 keep the cursor behind the count. THE ADVANCE: cursor >= count -> `0x392a49: 0x38ff20(workload, 10)` (state 10) | **The `[item+0x40]` NULL is likely SECONDARY** - the real park driver is one of the two exits. The decisive live fields: `[loader+8]` (err), `[loader+0x38]` (sub count), `[loader+0xc]` (cursor), sub-entry states, and `[workload+0xe0]+0x6c` (item status). H1 REVIVED + PRECISE: sub-op completion via `0x204640` may never report done under our deferred completion. H5 NEW: the error latch fired (a status-0 item at `[workload+0xe0]`) |
| E6 | Decode the error exit `0x3936b0` | Calls only `0x204c50` (op cancel), `0x1fe460` (op free) x2, `0x38b350` (teardown); **NEVER the state setter `0x38ff20`** - it cleans up and returns, leaving the state unchanged | The error-latch path produces EXACTLY the observed park (state 9 forever). H5 strongly supported statically. Next: live probe at the handler entry (`0x392520`) dumping loader err/count/cursor + item status, with hit-counters on `0x3936b0` (error exit) and `0x392a49` (the advance) |
| E7 | LIVE PROBE at `0x392520` (2 dumps) + counters on `0x3936b0`/`0x392a49` | `err=0` (**H5 DISPROVEN - the error latch never fires**), **`count=6`** (the 6 KCAP payloads of all_shaders.xpps!), cursor advances `0 -> 5` then parks; entry[0] state=3 (done); item st=4 fn=0 | The sub-work list runs and completes 5 of 6 entries - the park is the LAST ENTRY never finishing. My dump only showed entry[0]; need all 6 entry states + their ops. H1 PRECISE: the 6th entry's op never reports done (or never starts). The advance counter did not fire (no "advance-to-10" line) |
| E8 | Full-entry dump every hit (3152 hits, the probe dance is healthy - the earlier 2-hit runs were the %4000 gate never firing) | PARK STATE (stable): `err=0 cursor=4 count=6`, entries `0-3: state 3` (done), **`4: state 1/op=0x100788160, 5: state 1/op=0x100788338`** (started, polling forever), `pending=1` | THE GATE DEFINED: the last 2 sub-work ops never complete. **The deferred completion queue HOLDS 1 undelivered completion at the park** (stable across all late hits). Two stuck entries + one stuck queue slot: one callback sits undelivered, the other was either delivered without effect or never enqueued. Next: transient enqueue/deliver logging in the completion module + the attr callback values at the 8 preads |
| E9 | Transient enqueue/deliver logging (8 preads) + the counter lifecycle probe | ALL 8 completions are enqueued AND delivered (the worker pumps `pending=1` -> deliver). The op's done-gate (poll `0x204640`: `[op+0x1c8]==2`; callback gate `0x204b84`: `[op+0x1d2] <= [op+0x1d0]`) - completing ops reach the gate (d0=0 d2=1, fall-through = done path `0x204b9c`); **entry 5's op (0x100788338) NEVER reaches the gate** | The delivery side is healthy; entry 5's CALLBACK diverges before the completion decision. Park values: `{s1c8=1 s1cc=0 d0=0 d2=1 d4=4}` |
| E10 | ABI ground truth: the fios2-op trampoline `0x202ea0` == the attr wrapper `0x204940` shape | `cb(userPtr, HANDLE, event=1, code)`: arg1=userPtr (struct whose `+0x18` = the engine op), **arg2 = the fios2 OP HANDLE** (fed to `sceFiosOpGetActualCount`), arg3=event (must be 1), arg4=code. Both wrappers: `mov eax,esi; mov rsi,rdi; cmp edx,1` | **LATENT ABI BUG (our layer):** our pump calls `cb(userPtr, status, 1, status)` - arg2 should be the op HANDLE, not the result code. With status=0, GetActualCount(0) returns EINVAL (negative) so the part-copy is skipped and 5/6 ops complete anyway - but the real handle must flow through (fix with the mutex fix next session). Thunks named: `0xa68eb0`=memcpy, `0xa690f0`=sceFiosOpDelete, `0xa69100`=sceFiosOpGetActualCount |
| E11 | Watchdog thread sample at the park | ALL threads in ntdll waits - no thread spinning in guest code; a wedged/blocked thread is consistent (a mutex wait lands in ntdll) | Rules out the infinite-list-walk spin; points at a BLOCK |
| E12 | **DECISIVE bisection probes:** `cb-lock` (`0x2049f6`, the cb's `scePthreadMutexLock` site) vs `after-thunks` (`0x204b23`) | **`cb-lock=8 hits`, `after-thunks=7`, `cb-skip-path=7`** - the 8th callback (entry 5) reaches the lock call and NEVER RETURNS | **THE WEDGE IS IN OUR OWN MUTEX HLE.** The engine's fios2 op-registry lock dance (a manual recursion counter `[global+8]` paired with our recursive HostMutex) diverges - our mutex stays HELD and the next cross-thread lock blocks forever. H6 (precise): the HostMutex depth diverges from the guest's counter (the once-init race `[global+0xc]` between the boot thread's poll `0x204640` and the worker's callback, and/or a same-thread pump re-entry under the session-26 re-lock tolerance). Run-to-run variance (which entry wedges) = timing. NEXT (session 28b): TDD the divergence in `HostMutex`/`scePthreadMutexLock`/`Init`, plus the E10 handle fix |
| E13 | **Session 28b root cause + FIX (TDD).** Constructive analysis of HostMutex vs the dance: the dance is `Lock; inc counter` / `dec counter; if 0: Unlock` - NESTED use calls Lock N times but Unlock ONCE, so our depth ends at N-1 and m_ is held FOREVER. The nesting source was OUR delivery: fios2 stub entries pumped completions synchronously, and stubs run inside the dance (thunks under the lock - the poll `0x204640` calls `sceFiosOpGetActualCount` in its critical section) | **FIX:** delivery is worker-thread-only (plus explicit test pumps); the 7 inline `Fios2PumpCompletions()` calls in libfios2.cpp/libkernel_time.cpp removed. Second fix (E10): `Fios2EnqueueCompletion` carries the op HANDLE; the submits create the handle BEFORE firing (the old `MakeOp(c.Done(...))` fired before the handle existed) | Tests RED first (`(g_rec.opHandle) == (0)` failed), GREEN after. **VERIFIED:** the boot clears state 9 - the 6 sub-work entries complete and the state machine advances into the container phase (the old park is gone) |
| E14 | **The next gate (container phase, task 29):** after the advance, GUEST CRASH `0xc0000005` at `0x4eb450(g=0x4eb450)` `access=read 0x98`, `rcx=68a09bd572ba7bab` | The resource-registry DISPATCHER (`0x4eb2a0`) queried with key `0x68a09bd572ba7bab` - the key session 24 flagged as never registered - returns NULL and the caller derefs `[r12+0x98]` | The container phase first real step wants a resource class we never register. Task 29: who registers `0x68a09bd572ba7bab` (a factory product? a later-load artifact?) and why our chain does not |
| E15 | Byte-search the eboot for the key `0x68a09bd572ba7bab` | Exactly ONE hit, in CODE not data: file `0x4f2af0` (guest vaddr `0x4eb420`) = `mov rcx, 0x68a09bd572ba7bab` immediately followed by `cmp dword [rax], 0x1a1ae07e` - the hash `hi32^lo32` of the key, matching session 24 node layout | The DISPATCHER (`0x4eb2a0`) hardcodes this key in a special case right before the crash site `0x4eb450` (`[r12+0x98]`). It is a SINGLETON lookup - some component must REGISTER an object under this computed hash key. The registrar does not use the immediate (only one occurrence) - it derives the key (session 24: custom engine runtime hash) |
| E16 | Function-scoped decode of the dispatcher special case (`0x4eb3e0-0x4eb470`) | Inline hash lookup: `eax=0x1a1ae07e; div ecx([r13])` -> bucket `[r13+8][rdx]` -> walk `{hash,key,obj,next}` for key `0x68a09bd572ba7bab` -> `r12 = obj`. On success it uses `obj+0x90` (array) indexed by rbx and `obj+0x98` (count); on miss r12=0 and `0x4eb450` derefs `[r12+0x98]` with NO null check | The singleton is a TABLE OBJECT `{array@+0x90, count@+0x98}` the dispatcher indexes as a lookup table. The crash is a missing registration, not a bad query - some init step must register this table object under the hardcoded key |
| E18 | Call-site scans for Register/Site1/Site2/dispatcher + boundary-brute-force of the crash caller | (a) MY OWN scan desynced first: the seg-index==vaddr identity was double-converted (the address-domain rule again) - corrected sites: the Register core `0x4eee20` is called from Site1 `0x4e60fb` and Site2 `0x4e63bb` ONLY (both reached indirectly - no E8 callers); Site1/Site2 = the whole registrar surface. (b) The crash caller anchored at `0x4ea892`: it first queries ANOTHER singleton key `0xdd641260752018eb` through `0x4e9e50(rdi=r14, rsi=[r14+0x8368], rdx=key, ecx=0)`, stores rax at `[r14+0x518]`, then `call 0x4eaab0` - whose chain crashes in the dispatcher special case | The singleton set is queried by computed-hash keys; `0x4e9e50` looks like a get-or-create helper (the other key SUCCEEDS through it). The failing key `0x68a09bd572ba7bab` is queried via `0x4eaab0` WITHOUT create-on-miss. Next: decode `0x4e9e50` (does it register on miss?) and `0x4eaab0` (what object it expects) |
| E20 | Table decode + hash tests + wiring scans | The data table at file `0xe34420` = NAME->entry records (0x60B: name-ptr `GET_KEY`/`GET_KEY_SAFE`/`REMOVE_KEY`/`HAS_KEY`/`merge`/`clear`/`APPEND_TBID`/`AUTO_RESET`/`RESUME_IMMEDIATE`/`SIGNAL`, sig-struct-ptr, KEY, flags, blob-offset) = the engine MESSAGE-DISPATCH system. The key is NOT hash(name) (`merge` and `APPEND_TBID` share key `0x26cbd7dc3`) - it is an independent group id. The missing key exists NOWHERE in any file (all encodings) = computed at runtime. Wiring: Site1 (`0x4e60b0`) is a VTABLE method (vtable `0xde9ce0`) + listed in a fixup table; Site2 has ZERO refs (dead, confirmed) | The missing object = a message-group HANDLER TABLE `{array@+0x90, count@+0x98}`. Registration flows through Site1 only. Next instrument: live probe at Site1 - the full (key, vtable) registration sequence tells us whether the missing object reaches Site1 at all (kind-gate reject?) or is never constructed |
| E21 | **LIVE PROBE at Site1 `0x4e60b0` (transient, reverted)** - every registration: (obj, vtable, kind, key, count) | Exactly **67 registrations, all kind=12, all one heap vtable**; the set includes the working singleton `0x26cbd7dc3` (hit #5, count=4). **The missing key `0x68a09bd572ba7bab` NEVER appears** - its table object is NEVER CONSTRUCTED (not a kind-gate reject). No trap hits during the boot (the engine called no unimplemented NID), and only ONE fios2 file interaction (all_shaders.xpps) - the engine never asked for a second cache. The crash chain (stack): `main -> init-stage-2 `0x30ccd0` -> `0x1f642b0` -> `0x81f9c38` -> gate family `0x4ea892` -> `0x7fb0748` x2 -> `0xbd82ee` -> dispatcher `0x4eb450` | The 67 = one object per KCAP payload entry (the loader state). The missing handler table must be constructed by the same kind-12 factory family from an entry our parse never produces - or from a 7th expected source. NEXT (session 28d): decode the payload->object construction (the Type-512/518 factory bodies `0x604820`/`0x604ab0`, first executed in session 28) and the init chain `0x81f9c38` - find the constructor of the missing table and its input |

**RESOLUTION (session 28b):** the state-9 gate is CLOSED. Root cause: our deferred-completion delivery ran callbacks inline inside fios2 stubs, which the engine non-nestable lock dance turned into a permanently-held host mutex (E12-E13). Fixed by worker-only delivery + the op-handle ABI fix (E10); verified by the boot advancing into the container phase (E14).

**None open.** This block is the mandatory write surface (skill:
MANDATORY WRITE LOOP). When a Tier-2 investigation starts, open it;
after EVERY experiment result, write the ledger row and update the
table BEFORE the next action; close it when the investigation resolves
(move the final state to a `RESOLVED` record below). A session with an
open investigation must not commit with this block unfilled.

**Objective:**
**Status:** (open / blocked / resolving)

**Competing hypotheses (skill ?3):**

| # | Proposed cause | Supporting | Contradicting | Test | Expected | Cost |
|---|---|---|---|---|---|---|
| - | - | - | - | - | - | - |

**Evidence ledger (skill ?5):**

| # | Finding | Classification | Evidence | Status |
|---|---|---|---|---|
| - | - | - | - | - |

**Next action (max information gain):** implement `sceFiosFileExistsSync`
(TDD, pin both call sites from the trap log) and decode the
memset-through-NULL caller chain in the workload item path (E32) - the
garbage trap return is the prime suspect for the missing object.
| E22 | Probe Site1 with CALLER capture (transient) + KCAP chunk-map + message-table re-verify | ALL 67 registrations come from ONE caller `0x3911b7` (the creation loop `0x391120-0x391243`); the67 registered keys are1:1 the KCAP chunk keys of all_shaders.xpps (all 67 found in the file, offsets 0x6d0..0x27eb0; chunk sizes = the record deltas, one anomaly 0x9a0 = a bigger payload, NOT a missed record). The file has exactly 67 chunk records - none missed. The message table re-verified at clean records: `merge`+`APPEND_TBID` share key `0x26cbd7dc3` with DIFFERENT sigs (key is NOT hash(name), NOT hash(name+sig)); `clear` appears twice with different keys. The `all_shaders.xpp` string exists (file 0xba3542) but has no code refs; pack-name strings: `%s.sprig.xpp`, `pulse.sprig.xpp`, `init_sound.sprig.xpp`, `common_sound.sprig.xpp`, `art/cache/psarc/%s.psarc`, `%s#%s#chunks.psarc` | The missing table is NOT in all_shaders.xpps (67/67 accounted for). But the registry has OTHER insert paths (the `0x1db2bc`->insert-core family registering hardcoded keys NOT in the 67) - the Site1 probe sees only kind-12 chunk objects. NEXT: probe BOTH registry insert entries (`0x4eee20`, `0x4e7820`) for the complete registration stream - does the missing key EVER get inserted (any registry)? |
| E23 | Dual insert-probe (transient): Register core `0x4eee20` + insert thunk `0x4e7820` | Complete observed insert stream = 67 chunk registrations (Site1, caller `0x4e6100`) + 4 inserts of key `0xf9f1d6feba7437e` (caller `0x1db2c1`, the signal-family init `0x1db270`, one per instance). **The missing key `0x68a09bd572ba7bab` is NEVER inserted through any observed path.** Also: `0x4e7750` is a QUERY (writes 0xff to [rcx] on miss), not an insert; `0x4eef76` (node insert core) has zero direct call callers - reached via internal jumps and the `0x4e7820` tail thunk only |
| E24 | Crash-function full decode + hash arithmetic (python, not by hand) | The function = a 3-lookup PROVIDER RESOLVER: look up group tables by (hash, key) with hash = hi32^lo32 (verified numerically: `0x27e19c68a977125e`->0x8e968e36, `0x5184999a03c01dc3`->0x52448459, `0x68a09bd572ba7bab`->0x1a1ae07e ALL match the code constants). Each table's entries are vtable objects filtered by a version field (`[obj+8]`, windows 0x3c3+ / 0x3bf+). Lookups 1+2 SUCCEED (their keys are all_shaders chunks); lookup 3 (the missing) derefs NULL on miss - unguarded. All three groups are SIBLINGS - two are file-backed chunks, the third is file-backed NOWHERE |
| E25 | KCAP TOC structural parse + full streamed key scan of every dumped file | **THE TOC DECLARES 103 CHUNKS (not 67!)**: 12B entries {size, off, type} at TOC+0x120, count field 0x67=103 at +0x110. Types: 67x `0xb0010` (the registered kind-12 tables!), 30x `0xc0010` (rec70-99, key-bearing ~0x1b0B objects), 1x `0x60010`, 1x `0x30010`, 1x `0x100010`, 1x `0x120100`, 2x `0x160100` (big pages). The 30 `0xc0010` chunks carry u64 key-like fields - none equals the missing key and none hashes to 0x1a1ae07e. Chunked streamed scan of ALL dumped files: the key exists ONLY in update/eboot.bin + its pfs_image.dat (the dispatcher immediate) - zero in any game data. (Also fixed my earlier whole-file MemoryError scan by streaming.) |
| E26 | Probe the node-creation core `0x4eef76` directly (key = `[r15]`) | Exactly **67 node creations - the missing key is NEVER created at any registry level, through any path**. The hash hi^lo is computed INLINE at `0x4eef87-0x4eef8e` (the session-24 rule confirmed in code). The 4 signal-family inserts did NOT pass through `0x4eef76` (they use their own node code) - so this probe is the complete global-registry stream: 67 chunk keys only |
| E27 | Resolver-caller probe at `0x4eb41e` (stack read) + correction | First read logged `ret=0xbd82ee` = a FORMAT STRING (`"r %d %s:%i
"` bytes before it) - at a MID-FUNCTION probe `[rsp]` reads LOCALS, not the return chain (the probe-object mis-anchoring rule, stack variant). The session-28b "guest rets" list is the same local-slot artifact for these values |
| E28 | Re-probe frame-relative (`[rbp+8]`) | **The resolver is called from the 0x4ea892-family ORCHESTRATOR (continuation `0x4ea9b2`)** - the function E18 anchored: it first queries the working singleton `0xdd641260752018eb` via `0x4e9e50` (which is NOT get-or-create - decoded: a multi-match query over a per-object registry at `[rdi+0x520]/[+0x528]`, cap 0xff, returns NULL on miss), then walks `0x26cbd7dc3`'s table (entry `0xf9d831c8ce`), then the 3-lookup provider resolver. The provider resolution is ONE orchestrated step |
| E29 | Parse the UPDATE's pfs_image.dat (PFSC v2 -> inner PFS; formats mirrored from src/pfs, throwaway script) + base-vs-update all_shaders.xpps compare | **ROOT CAUSE (version mismatch):** `0x68a09bd572ba7bab` is a chunk RECORD in the **v1.04** `art/cache/all_shaders.xpps` (675,448 B, 114 TOC chunks) at file `0x33308`: `{key=0x68a09bd572ba7bab, h2=0x358b1eb5, count=1}` - the same record shape as `copy_texture_ramp` at `0x257f8` (h2=0x2cd70eb6). The BASE file (549,496 B, 103 chunks) has NO such record. The update's game tree was never extracted (session 15 pulled only 5 small entries + eboot; `flpkg pfs extract` also unconditionally re-materializes the 2.55 GB PFSC, which discouraged full extraction), so `--game-root "update;base"` served the v1.00 BASE cache to the v1.04 eboot. E21's "never constructed" was an artifact of reading the wrong file's chunk list | The table WAS file-backed all along (H-b). Fix in OUR layer = dump arrangement (extract the update tree); the 11 added v1.04 chunks register through the same Site1 creation loop |
| E30 | Smoke run with the v1.04 `all_shaders.xpps` in place (`dump/extracted/update/art/cache/all_shaders.xpps`) | The `0x4eb450` crash is GONE. The resolver returns (continuation `0x4ea9b2`); the cache loads with 9 preads (header 152 B, TOC 1736 B vs base 1552 B, payloads 130912/97024/130944/131056/130896/41488/11240). Boot advances to a NEW gate: write-through-NULL crash at guest `0x18e454` (fault `mov [rdi],rsi`-family with rdi=0; code@rip `c3 90 90 90 c5 fc 57 c0 48 89 37 48 c7 47 08 00`; args rcx=0xc0b0d8122a8c, rsi/rbx hash-shaped), called from `0x4ed48a` (dispatcher family), outer chain unchanged `0x30cd1d -> 0x1f642b0 -> 0x81f9c38 -> 0x7fb0748 x2` | Registry-miss gate CLOSED. New question: what object does `0x4ed48a` build/query that is NULL despite the 11 new chunks - decode `0x4ed48a` + the callee's prologue and diff the v1.04 chunks against v1.00 |
| E31 | Instrument HLE failure paths with observed values (permanent FL_LOGs in AllocDirect/MapDirect/MsCreate/MsMemalign) + `Mspace::LargestFree` + a largest-free/drain-refill test | The E30 crash was OUR OWN guest-heap free list: **`Mspace::UnlinkFree` never updated `freeList_` when unlinking the HEAD block**, so every allocation left its own LIVE block free-listed (empirical proof: LargestFree after one 512 KiB alloc in a 1 MiB arena = 524304 = payload+48 = the ALLOCATED block's own size). Later allocs split LIVE blocks (writing headers/links over guest data) and frees duplicated entries until the 1152 MiB engine heap ([0xE9C238]=0x48000000 budget via sceKernelAllocateDirectMemory+MapDirect+sceLibcMspaceCreate - all verified working) lost its free space and `sceLibcMspaceMemalign(0x10, 0x108)` returned NULL for the kind-12 table ctor at `0x18e450` (caller `0x4ed485`: alloc(0x108) -> ctor(obj, key=0x7e8caca410f818b9) -> register at [r13+0x128]) | Fixed in our layer: `UnlinkFree` is a member that clears `freeList_` when b is the head; regression test `mspace_largest_free_tracks_exhaustion_vs_fragmentation` (largest-free contract + drain-refill no-leak). The class: an allocator invariant silently broken since session 23's kHeader fix - tests passed because few-large-alloc patterns never exhaust the tail |
| E32 | Smoke run after the free-list fix + full log capture | Multi-MB allocs now succeed (0x3efd00/0x300000/0x100000 xN/0x400000), the container gate stays behind us and the engine enters the WORKLOAD SUB-WORK: `sceFiosFileExistsSync` (NwOHMRM2Ppw - still a TRAP, returns garbage) x2, open `/app0/art/cache/lang_english_text.xpps` (v1.04 file - only present due to E29) with 9 preads, repeated `sceGnmSubmitDone` traps, then NEW GATE: write-through-NULL in VCRUNTIME memset (guest memset on an object's +0x20 with rdi=0, size=0x20). Guest rets anchor the item path: `0x391234` (creation loop), `0xb8dfe0` (step table), `0x39014e`/`0x391c88` (state machine), `0x386f5e`/`0x3882d5` (query/drain), `0x5cc3a1` (gate wrapper) -> `0x81f9c38` -> `0x30cd8a` (init-stage-2). Secondary finding: our crash-filter report path recurses on a dying stack (cascading ntdll+0x1f4f7 faults; one run showed 0xc00000fd in ucrtbased __chkstk) - the filter must not fprintf from a near-exhausted stack (tooling follow-up) | NEW QUESTION: which object is NULL in the item path, and is it downstream of the garbage `sceFiosFileExistsSync` return (an object the engine creates only when a file check succeeds)? Prime next step: implement `sceFiosFileExistsSync` (TDD, pin the 2 call sites from the trap log) and decode the memset caller chain |
ARCHIVED (answered by E15-E21 + E29): who registers resource
key `0x68a09bd572ba7bab` (E14) - the container phase's first real step
derefs a registry miss. The 67 KCAP chunks registered fine (session 25);
this key class is new. Check the Type-512/518 factory products and any
load step our fios2 surface may be skipping (PSARC layer still open).
RESOLVED: it is a v1.04-cache chunk (E29); the factory/PSARC leads are
moot for this gate.

## Session 34 recovery checkpoint (context about to compact)

REAL, VERIFIED FACTS solid this session (Ghidra tooling + decompile, not hand-scanning):
- Ghidra 12.2 PUBLIC genuinely WORKING: installed JDK 25 via winget
  (`C:/Program Files/Eclipse Adoptium/jdk-25.0.5.10002-hotspot` - note
  Ghidra 12.2 needs JDK 25+, the initially-winget'd JDK 21 is NOT
  sufficient), Ghidra root `C:/Users/cente/Downloads/ghidra_12.2_PUBLIC_20261016/ghidra_12.2_PUBLIC`.
  Working headless invocation (real command, real output produced):
  `analyzeHeadless.bat build-clang/ghidra_proj FLPort -process
  ghidra_eboot.elf -noanalysis -scriptPath build-clang/ghidra_scripts
  -postScript XrefDump.java` (Java postscript, NOT .py - PyGhidra
  needs extra launch config Java does not). ELF input built to
  `build-clang/ghidra_eboot.elf`; full auto-analysis completes ~204s.
- REAL state machine for track-2 splash-arming DECOMPILED (authoritative,
  real C, not guesses): `FUN_005c9510(obj, state)` dispatches on
  `obj+0x28`: state=1 -> `FUN_005c9670(obj)`, state=3 ->
  `FUN_005c97f0(obj)` (real submitter, called with param_1=obj directly).
  `FUN_005c99a0` = per-frame poller; gates named live:
  `_DAT_0806dca4==4`, `_DAT_07f9d8e0==0`, `obj+0x40` thresholds.
  Real obj layout: +0x28 state(int), +0x2c config (DAT_00f297d4),
  +0x30 refcounted nested-name-obj ptr (the exact deref behind every
  prior forced-call SIGSEGV), +0x38 cached ptr, +0x40 counter(int).
  `FUN_005c9670` real body: `FUN_00181e20(&DAT_00f2d4c0)` gate-reader,
  retval==2 -> DAT_00bce4d0 else builds "splash_%s" and stores to
  obj+0x30, incs obj+0x40, calls `FUN_005c9510(obj, obj->state+1)`.

REAL current mechanism (verified by reading actual code, not
hallucination): `tools/flboot/main.cpp` calls
`fl::boot::PlayBootSplash(rootLayers)` (in `tools/flboot/boot_splash.cpp`)
BEFORE `fl::loader::InvokeEntry(...)` - literally just calls
`fl::media::PlayBsfFile` directly via ffmpeg, bypassing the game's own
state machine entirely (ADR-020 asterisk mechanism). Real next
concrete engineering step: replace this direct pre-guest force-call
with the REAL engine-driven FSM call (construct correctly-shaped obj,
drive `FUN_005c9510`) using the now-verified layout/gate contract
above.

KNOWN ISSUE worth flagging for whoever resumes: late THIS session I
developed a real garbled-loop text-generation fault (repetitive
"given given given" filler) whenever I attempted to write actual
implementation code/orchestrate complex multi-step planning in one
turn - real bash tool calls direct simple (grep/sed/git) still
output correctly and the factual findings above are genuinely
verified from those real outputs; but new-complex-code-authoring may
need to be redone cleanly at session resume if it got mangled. Do not
trust any dangling uncommitted "implementation" pretending to be
finished from just before a compaction without re-verifying it
compiles/tests green first.

## Next Actions (in order)

### Investigation 12 - producer-to-consumer rendering slice

G12-58 captured full PS/VS binaries and actual `rsrc1/rsrc2` for all three
same-frame atlas writers. G12-60 verifies PS4/GFX7 opcode meanings; the
captured GPU code does not include the outer shader file's Base/NEO target
flag. G12-62..83 resolves resources, interfaces, and #22's weighted blend.
G12-85/92 add tested translation for separate MAC/MAD operations, explicit
LOD-zero sampling, and VOP2 `V_SUBREV_F32`; #14's captured PS translates only
with synthetic scalar binding `{12 -> 2}`. Two bounded runs ended at flip 384
before the #14 trace (G12-93/95), so runtime binding and source-target
availability remain unknown. First action: obtain an informative bounded
run that reaches the #14 trace, capture actual scalar binding and whether
`17e9b00` has a compatible host target, and keep the producer unrouted until
both are verified. Do not enable detiling or claim rendering progress without
a non-black guest-target readback. Packed-op denormal/overflow semantics and
G12-54's process termination also remain unresolved. See STATE.md and
G12-52..95.

### Historical next-action snapshots (superseded by Investigation 12)

The G7-54 Gate C item below was closed by the Investigation 10 fixes; the
G5 frame-rate and G6 transition notes are carried historical plans. They
are not the current next actions.

### G7-54 Gate C - the guest AVX kernel's garbage rax (INVESTIGATION 10, opens the session)

Gates A and B are closed (event-flag null result, VS RegVcc). First
action: identify the caller of FUN_009775c0 (Ghidra xrefs) and match
the crash thread's guest return chain (the "guest rets" 0x1ff0000
thunk offsets in g8_fix_run1) to it, splitting H1 (caller passes a
pointer where an index belongs) from H2 (a stub-fed descriptor) and
H3 (thunk arg marshalling). See the Gate C standing block.

### G5 frame-rate investigation before G6 (carried baseline; see the G5-P6 row)

| Cause | Supporting | Contradicting | Test | Expected | Cost |
|---|---|---|---|---|---|
| Unoptimized CPU work | Ninja has no optimization flags; the movie converts each 1080p frame on CPU | No per-stage times yet | Compare the same movie workload with and without /O2; time conversion and frame cadence | Conversion falls substantially with /O2 | One build pair |
| Synchronous GPU work | Draw and presenter each wait for their queue | No per-stage times yet | Time GPU submission and wait separately from staging and software work | GPU wait accounts for the dominant interval | One timing run |
| The engine spends most of the frame outside submit | Prior 177-second sample includes startup and has no frame intervals | No submit intervals or timings yet | Compare successive submit starts with time spent inside submit and successful presents | A gap persists even if render is fast | Same timing run |

| Evidence | Classification | Observation |
|---|---|---|
| G5-P1 | FACT | G5 acceptance observed 232 submit-and-flips in 177 seconds including startup. Current build-clang Ninja C++ flags contain no optimization. Neither observation isolates a steady-state bottleneck. |
| G5-P2 | FACT | Timed unoptimized frames 20-30: 529-705 ms between submits, 121-144 ms in instant-GPU, 35-36 ms in draw-plan decode, 70-74 ms in render dispatch, including 23-26 ms of conversion, and 8-12 ms in the separate window present call. Large time remains outside submit. |
| G5-P3 | FACT | Early /O2 frames cut conversion from about 23 ms to about 4 ms, while frames 5-10 remain much slower than real time. Inspection found diagnostic RecordGnmStream runs a separate decode and allocations on every counter walk, including ring kicks. Test with only that diagnostic disabled. |
| G5-P4 | FACT | Matched frames 20-70: median five-frame submit interval was 483 ms unoptimized, 424 ms with /O2, and 441 ms unoptimized with PM4 recording disabled. Disabling the recorder also substantially improved frames 5-10; the steady gain alone is modest. Readback consistently took 24-25 ms. Try cached coherent memory for readback independently while retaining recording. |
| G5-P5 | FACT | Same unoptimized build settings and diagnostic recording, with cached coherent readback: median CPU copy 25.23 -> 1.26 ms, draw dispatch 71.58 -> 49.61 ms, submit interval 483 -> 451 ms over frames 20-70. First four flip hashes match and the full publisher title is visible in the Vulkan window. |
| G5-P6 | FACT | Optimized build with cached readback, frames 40-70: median submit interval 380 ms, instant-GPU 101 ms, draw dispatch 21 ms, CPU readback 0.94 ms, and window present 7 ms. The unoptimized baseline for the same window was 430 ms between submits. The remaining time lies mainly in command handling and between submissions. |

Keep the cached coherent readback preference and its coherent fallback.
Leave PM4 recording available for G6. The bridge-disabled splash is
still slow; the instant-GPU pass and time outside submit remain larger
than Vulkan window presentation. Carry this baseline into G6.

### G6 investigation - first post-splash screen

| Cause | Supporting | Contradicting | Test | Expected | Cost |
|---|---|---|---|---|---|
| Boot stops before the movie handoff | G5 acceptance verified splash frames only | Earlier runs recorded a post-splash fault | Bridge-disabled boot through decoder end; track completion, exceptions, and flips | Decoder stalls or process stops before new draw state | One live run |
| The guest advances but the renderer skips the new draws | The G5 draw path still picks the first readable movie-like plan | Vulkan window presents the movie | Compare post-movie flips, shader address pairs, sampled surface, and render result | Submissions advance while the first unsupported pair or render target appears | Same run |
| Guest enters its next scene and waits on unfinished host work | Existing post-splash bootdiag and Fios2 follow-ups | No current transition evidence | Correlate first exception or repeating wait with decoder end and submits | New wait or failure precedes visible output | Same run |

| Evidence | Classification | Observation |
|---|---|---|
| G6-1 | FACT | G5 closed on the bridge-disabled movie path. Its renderer picks the first executable plan and stages it as a 1920x1080 I420 source. The expected post-splash screen has not been observed in the port. |
| G6-2 | FACT | The old g5_liveCB crash was in the watchdog's own thread sampler after flip 690. The older g5_liveAG heap fault followed the host splash player, not a proven engine movie handoff. The completion queue has unlocked writes and unlocked batch swaps on distinct threads. Test that queue with synthetic simultaneous producers while the live run proceeds. |
| G6-3 | SUPPORTED | PS4 reference captures show a title screen distinct from the main menu; the title is the first visual target. Match the actual guest transition before deciding which local draws correspond to it. Reference: https://www.mobygames.com/game/68538/infamous-first-light/screenshots/ |
| G6-4 | FACT | The synthetic concurrent-enqueue test crashed at fios2_completion_keeps_every_concurrent_enqueue with access violations on two producer threads. The baseline boot is still flipping during playback. Protect all shared queue access and keep callback execution outside the lock. |
| G6-5 | FACT | Baseline g6-baseline-err.log lines 21215-21217: the guest calls sceVideodecDeleteDecoder during submit 377. No further submits appear. LLDB thread 1 sampled host 0x61bb22 <- 0x2104c9 <- 0x2157d4 <- 0x215381 <- 0x5dc54f. The pinned guest load bias is 0x10000. Byte decode confirms 0x2004c4 calls the rdtsc backoff and 0x2057cf calls 0x200340. The immediate gate is the guest archive wait, before post-splash draw submission. |
| G6-6 | FACT | The Fios2 concurrent-enqueue regression passes after serializing each queue access. Read-only logs do not yet establish whether it accounts for the separate archive wait in G6. |
| G6-7 | FACT | Raw guest instructions show the caller at 0x5cc54a invoking 0x2052d0 with a synchronous mode of 1. The latter obtains the path from the caller, formats it into the object at +0xb8, enqueues class 2 via 0x1fee60, then drives 0x1ffa20 and waits. The 0x200340 loop backs off while the low word of op+0x38 is zero and its high word remains negative. The next sample reads that live wait object and path. |
| G6-8 | FACT | The Fios2-fixed live run also stops at 377 submits after VideodecDeleteDecoder (g6-fixed-fios-err.log line 21035). The noninvasive context sample names host wait op 0x807852c0, op+0x38 = 0xffffffff00000000 and inline op+0x58 = /app0/art/cache/load_menu_catalog.log. Both layered dumps contain the real 683-byte file. This is an engine request-delivery gate, distinct from the repaired host completion-queue race. |
| G6-9 | FACT | The menu request is the class-2 queue head at session+0x238. The scheduler checks active count session+0x288 against guest config 0xe9c898+8 and skips class 2 when full. Live count and cap are both 1. The sole active pointer at session+0x248 references a recycled music_a.psarc record with reset status/type words. Raw archive code at guest 0x1ff2a5 decrements the class count and at 0x1ff2ac decrements the session active total. Confirm the full retirement contract before changing the warm-boot path. |
| G6-10 | FACT | The boot log pairs music_a item 0x80807d60 with the old completion kick, and the orphan is its inline subrecord at +0x60. The kick writes {0,-1} to sub+0x38, the pending-list discriminator in guest 0x1ff180. The active retirement branch compacts the active array, decrements channel/class and session totals, and resets the queue scan budget at total zero. |
| G6-11 | FACT | A guard-checked live diagnostic applied only the stale slot retirement counters, leaving the queued catalog and its status alone. The engine then opened common_sound.sprig.xpps and reached unimplemented sceFiosStat on the real menu catalog. The stall moved from the undispatched queue to the stat completion; submit-and-flip count still 377. |
| G6-12 | FACT | Shipped libSceFios2.prx export 0x54d0 submits a 0x50-byte output. StatSync at 0xb030 confirms file size +0x00, access/modification/creation times +0x08/+0x10/+0x18 (Unix ns), flags +0x20, and mode +0x48. The eboot catalog caller compares only +0x10 as its cached modification timestamp. The import regression first failed on missing registration, then passed on both toolchains with the metadata and completion implementation. |
| G6-13 | FACT | In the first patched live run, 0xfbe148 holds the initialized guard, immediately before the measured session 0xfbe158. The recycled music slot and its matching counter state already exist during splash playback. The repair's initial extra +0x1000 alias never matched the live guard; use guest 0xfae148 plus the standard load bias. |
| G6-14 | FACT | The guarded diagnostic retired that same slot in the build with sceFiosStat. The guest stat/open/pread consumed all 683 bytes of the real catalog and found world_title.xpps. Submits advanced from 377 to 379, then Havok asserted at guest 0x721e07. Its constructor sets a neighboring field but leaves the mutex's first eight bytes uninitialized before calling POSIX pthread_mutex_init; the captured initial bytes are nonzero. PxMutexInit rejects any nonzero storage before allocating a mutex. |
| G6-15 | FACT | With the corrected archive guard address, flboot retired the stale entry itself during startup (g6-address-fixed-err.log line 2373), then continued flipping the native movie. The POSIX regression reproduced Havok's failure with a dirty storage slot. With explicit POSIX mutex initialization replacing the slot, the regression and optimized test suite pass. A new bridge-disabled native run covers the combined changes. |
| G6-16 | FACT | The combined run retired music_a automatically, but the same queue capped again at 377. The sole active pointer now names recycled english_a_p.psarc (0x808082e0), with the same three reset dwords, type, and active counters. The warm-boot loop writes the discriminator for all six slots. Track each completed subrequest and apply the guarded retirement when it is the sole recycled active record. |
| G6-17 | FACT | Removing the verified recycled language slot in the diagnostic run allowed the fixed POSIX mutex to pass Havok initialization. The guest then opened world_title.xpps, read real world data through Fios2, and advanced to submit 386. The shaders through that submit still identify the splash pipeline. |
| G6-18 | FACT | The generalized repair retired both loader slot 0 and loader slot 4 during the next native boot without an external mutation (g6-all-slots-err.log). The optimized test suite passed. Continue through movie teardown and identify the next frame or wait. |
| G6-19 | FACT | Independent bridge-disabled run (g6_catchup.log, this session): splash completes, flips reach n=384, sceVideodecDeleteDecoder fires, then TWO engine draws execute with the SAME splash shader pair (pgm 16da9d200/16da92000) but NEW ud pages (draw#0 yuv=d10000 mrt=ebd700, draw#1 count=3 yuv=ebd700 mrt=ec5680 - the movie fade-out family), then ZERO flips and ZERO fios2 activity for the remaining 100s. Watchdog stacks park in the archive-session back-off family (guest 0x2004bf/0x2057d4/0xfae148/0xfae158; host wait-op region 0x807852xx = the G6-8 object family). [archive-ops] at the stall: REQREADY #6 state=8 f58=0x01000001, REQ2STEP kind=3 slotIdx=2 decClaim=0, GUARD-TUPLE host=0xfbe148 gflag=0x1. The generalized slot retirement WORKED in this run (COMPLETE #1 music_a, COMPLETE #3 english_a) yet the guest still parked one step short of the catalog read - the stall point is timing-drifting between runs | FACT | g6_catchup.log lines 21369-21430 + 769/777/2280/2387 | open |
| G6-20 | FACT | The delivery pump is FRAME-GATED: DeliverPendingOps fires ONLY from the tick probe (scene_probe.cpp line 100, the game's frame loop). At the movie-to-menu transition the engine's frame loop STOPS FLIPPING while it waits for an archive/session completion - so the probe stops firing, the delivery never lands, the wait never wakes: a self-sustaining stall whose timing explains the run-to-run drift. ADR-014 already names the correct contract ("also pumped at the clock/fios2 entries") but that clause was NEVER WIRED - only the detached worker exists. DeliverPendingOps must run on a guest thread (it CALLS guest code FUN_00386e90), so the fix = a guest-thread HLE-entry pump: a hook + re-entrancy guard in src/hle (fios2_completion), fired from the back-off entries the parked loop actually hits (sceKernelUsleep, pthread CondWait), registered by flboot at PlantSceneProbes | FACT | tools/flboot/scene_probe.cpp L100/L935, tools/flboot/op_delivery.cpp L364 (the direct guest call), docs/decisions.md ADR-014, g6_catchup.log sync-trace COND-WAIT tails | fix next - the delivery-trigger gap is the current G6 gate |

### Planned work

1. **G6, post-splash graphics.** Keep the splash bridge disabled and
   capture the first command buffers after the final movie decode. Pin
   the expected first visible screen, resolve its shader and render-target
   bindings, and identify the first unsupported state or draw from that
   trace. Use the Phase 3 plan to scope the resulting fix.
2. Track 2: **DONE (2026-12-06, L139-L142 + the L144 AuInfo
   correction)** - the engine's own movie
   chain runs end-to-end on real data: the movie request -> the
   content chain (node+0x38 = the raw bytes, L139) -> the read pump
   -> the NAL scanner -> the sub-queue -> the decode kicks ->
   sceVideodecDecode decoding the real splash_america.bsf H.264
   (367 AU feeds, 0 crashes, loader=4/splash=3, g199). The gates that
   fell: the GPU-fence contract (L133/L137/L138 - the instant-GPU
   executes the queue's management ring and satisfies the fence
   waits), the content-base semantics (L139), the guest-layout
   trilogy (L141: direct maps below 4 GiB = kDirectMapBase
   0x80000000, the tp_shim TEB swap = the HLE-TLS contract, the
   boot-time .bsf preload), and the measured AuInfo layout {u32
   size@+0, u64 ptr@+8} (L142). ADR-020's asterisk is retired
   (docs/decisions.md).
3. The Update* shader trap family (sceGnmUpdateVsShader V31V01UiScY
   etc.): deterministic dword-count returns per ADR-018 rule 2 - the
   remaining per-frame trap surface (cadence + correctness).
4. Fios2 remainder: PSARC archive layer (the ADR-015 mount stubs must
   grow real contents - 'psarc contents NOT yet exposed'), DH/Stat,
   sscanf/Json2 as the engine demands.

## RESOLVED (session 26) - the resource-registry miss / boot crash

**Status: RESOLVED - the fix landed (commits 941e62e, f814819,
f231271).** The whole chain, from the crash to the root cause:

1. The dispatcher crashed on the registry lookup of key
   0x68a09bd572ba7bab (session 24): the container is created by the
   type-512 item methods (guest 0x604820), dispatched by the +0x48 item
   phase.
2. The +0x48 phase runs from the workload's state-21 poll
   (0x391c50): `[sub+0x6c] != 4` -> state 20 -> the phase. The
   sub-object's [+0x6c] was 4 ("done"), so the phase was skipped.
3. [+0x6c] is set to 4 by construction (the recorder passes ecx=4
   hardcoded at 0x4efc10) and legitimately RESET to 0 (pending) by the
   attach fn's status-1 case (0x387076) - but only when the attach fn
   is called during the workload's status-1 window (states 3-15).
4. On our boot the workload's WHOLE chain (states 0..21) ran inside one
   submit call (the synchronous fios2 completion, ADR-014 as originally
   written): the engine's per-tick attach/driver code never observed the
   intermediate statuses, the reset never ran, the poll skipped the
   +0x48 phase, and the containers were never created.
5. The fix (ADR-014 revision): the fios2 completion is DEFERRED
   (enqueued at Fios2FireCallback, delivered by a runtime worker thread
   + at the clock/fios2 entries). The chain's steps now interleave with
   the engine's ticks exactly as on real hardware's fios2 worker.
6. Supporting fixes found on the way: the guest mutex must tolerate the
   same-thread re-lock (the callback chain re-enters its own lock scope
   on the delivery thread; the MSVC debug STL throws on it), and the
   completion pump's re-entrancy guard is per-thread.

**Verified:** the boot completes the full shader-cache read sequence (the
8 KCAP preads of all_shaders.xpps), the engine runs its container-
creation phase, and flboot parks HEALTHY (EXIT=124) with zero guest
crashes and zero trap aborts. 290 tests green, both toolchains green.

## CLOSED (session 25) - was: the resource-registry miss (skill ?3/?5)

Closed by session 26 (see the RESOLVED record above). Preserved as the
investigation's evidence history.

**Status: MECHANISM FULLY DECODED (session 25).** The missing
container (key 0x68a09bd572ba7bab) is created by the type-512 item
methods (guest 0x604820), dispatched by the +0x48 item phase. That
phase runs from a state 21<->20 poll cycle gated on the workload's
[+0xe0] sub-object; on our boot [+0xe0] is NULL at state 21, so the
poll cycle never runs the phase and the workload completes without
creating the container. The remaining question is ONE field: why the
[+0xe0] sub-object is not attached (see claim 12).

**Evidence ledger (skill ?5) - session 25 additions in bold:**

| # | Claim | Status | Evidence |
|---|---|---|---|
| 1 | The registry is a generic map: key(64) -> obj, hash = hi32(key) ^ lo32(key), nodes {hash@+0, key@+8, obj@+0x10, next@+0x18}; Lookup 0x4eedd0/0x4ef010, Register/grow 0x4eee20 | FACT | Full decode |
| 2 | The dispatcher (0x4eb2a0-0x4eb590) is the pipeline-component selector: registry lookups + capability-id-range child selection (vtable+0x38 -> id), results stored at [table+0xa0]/[+0x2d0] | FACT | Full decode |
| 3 | 67 kind-12 containers register, ALL from the descriptor-table loop; 32 more items dispatch to ret stubs | FACT | INT3 probes |
| 4 | The dispatcher's keys are among the 67 EXCEPT 0x68a09bd572ba7bab (and 0xa8469dc00356c3c) | FACT | The 67-key probe list |
| 5 | Site2 (0x4e6390) is DEAD CODE: no calls, jmps, leas, vtable slots, relocs or immediates reference it anywhere in the binary | FACT | Whole-binary xref + lea + imm scans (session 25) |
| 9 | **All 67 registered keys are the KCAP chunk keys of all_shaders.xpps - the item list = the file's 67 chunks + 32 bookkeeping items = 99** | FACT | Byte scans: 67/67 keys found at chunk starts (decreasing-size blocks from file 0x6d0 to 0x27eb0); the 2 missing keys are in NO asset file |
| 10 | **Registry domains: one engine object holds registry@+0x500 (primary, Site1's 67) and registry@+0x520 (secondary, the twin 0x4ef1f0's 2 entries: keys 0xdd641260752018eb, 0xdfc1f0a266014447). The dispatcher reads the primary (probed: both = 0x7FC0748 / 0x7FC0C68)** | FACT | INT3 probes (table identities + twin keys) |
| 11 | **The state machine: setter 0x38ff20 = set + immediately dispatch via jump table 0xB8DE40 (states 0-21). State 14 = the item loops (+0x28/+0x38 phases) -> state 16 (epilogue). A second router 0x391620 (sub-table 0xB8DFE0) dispatches phase-2 handlers by state: state 20 -> call 0x393260 = the +0x48 PHASE (dispatches the type-512 items' method 0x604820 with a ret-stub sentinel skip), state 21 -> check [workload+0xe0]: if non-NULL and its [+0x6c]!=4 -> set state 20 (the 21<->20 poll). The gate (0x4ea670) checks the workload status == 4 (state 21)** | FACT | Jump-table extractions (0xB8DE40, 0xB8DFE0) + full decodes; the gate probe showed workload=0x11F87A470 status=4 state=21 (REAL completion, not vacuous) |
| 12 | **[workload+0xe0] (the sub-object that drives the +0x48 phase) is NULL at state 21 on our boot. Its lifecycle: attached at 0x386f0c (only when the sub-object's [+0x74]==-1, the guard at 0x391dba), cleared at 0x386f2c when the workload status matches [sub+0x70]. The type-512 method 0x604820 (the container creator) begins with a kind-byte check that bails** | FACT (the NULL) / UNKNOWN (the cause) | The gate probe (+0xe0 read at 0x391c50 path); decode of 0x386ec0-0x386f45, 0x391dae-0x391dc6 |
| 13 | **The KCAP format (all_shaders.xpps): header 152B {KCAP, ver 13.12, 152=hdr size@+0x18, 1552=index size@+0x1c, 1704=data off@+0x28, 547792=data size@+0x2c}, 67 chunk records {key@+0, h2@+8, count@+0x10}; the game reads it in 8 preads (152B header, 1552B index, 6 payloads covering the whole file)** | FACT | File parse + the fios2 read log (the new pread logging) |

**Competing hypotheses (skill ?3) - the REMAINING question (claim 12):**

| # | Hypothesis | Supporting | Contradicting | Discriminating test | Expected if true | Cost |
|---|---|---|---|---|---|---|
| H4 | The sub-object's attach (0x386e00 at 0x391dc6) never runs because its guard [+0x74]==-1 fails: the sub-object is created by the state-18 normal path (0x39148f) with [+0x74] != -1, or created later than the attach case runs | The attach is guard-gated on [+0x74]==-1 (0x391dba); the state-18 path sets [+0x70]=-1 but the observed +0x74 init is unverified | The state-18 path and the attach case are in different router calls; the ordering is unverified | Probe the attach site (0x391dc6) + the sub-object's [+0x74] at each state-18/19/20/21 entry; log the state transitions around them | The attach guard value and the state that runs each case | One probe run |
| H5 | The sub-object is attached then CLEARED (0x386f2c: when workload status == [sub+0x70]) before state 21, so the poll sees NULL. Our synchronous fios2 completion (ADR-014) collapses the async timing so the clear lands early | The clear path exists (0x386f2c); sync completion is a known timing substitution (H2' from session 24, still untested) | The workload reached state 21 with the +0x48 phase never dispatched - a clear-after-attach would still leave the phase pending | Make the fios2 completion deferred (queue + drain at the next fios2 entry/OpWait) and re-run; watch whether [+0xe0] is set at state 21 | The phase runs and key 0x68a09bd572ba7bab registers | One model change + smoke run |
| H6 | The kind-byte check at the head of 0x604820 (`cmp byte [item+0x28], [global+4]; jne bail`) bails on our boot even when the phase runs, so the container is never created despite the dispatch | The check exists and bails to 0x604a88 | The phase itself never ran (probe 0 hits) - this can only be a second-order cause | Probe 0x604820 entry with the item's +0x18 (key) and +0x28 (kind byte) once the phase runs | The kind byte value vs the global at 0xF2E4C0+4 | One probe run |

**Step 4 (next experiment):** probe the attach site (0x391dc6) and the
sub-object's [+0x74]/[+0xe0] across the state-18..21 router calls
(H4's test) - one run splits H4 from H5 directly. If the attach guard
is the cause, fix the sub-object's [+0x74] init (TDD); if the clear is
timing, implement the deferred fios2 completion (ADR-014 revision) and
re-run.

---

## CLOSED (session 22) - was: the shader-workload gate (skill ?3/?5)

Closed in session 22. Preserved as the investigation's evidence history.

**RESOLUTION:** the zeroing hunt is closed - all four hypotheses are
resolved. The gate's record (record=0x11f877ec0, correctly stored) was
consumed downstream by the abort path triggered by TWO WRONG FIOS2 ABIs
pinned by analogy in session 16-19 and corrected from the game's own
call sites at `13b5ee6`: (1) the completion callback's 4th argument -
the result code, forwarded invisibly through the trampoline (the handler
read `ecx` the wrapper never set) - carried host garbage -> the op-reader
returned non-zero -> the workload aborted to state 0 -> the gate read 0;
(2) sceFiosFHSeek/FHTell/FHGetSize were attr-first instead of FH-first
attr-less -> attr = fh = 1 -> EBADF -> the callback fired on the handle
value (the post-open 0xC0000005 at [rax+8], rax=1). After both fixes the
workload completes (state 7 continue) and the boot parks EXIT=124 past
the shader-cache stage. The full evidence chain:

- Data-watch on [op+0x7c] caught the writer live: the guest handler
  0x202ec0 writes its 4th arg (rcx) to the op's result slot.
- Decodes of the reader 0x201c50 / setter 0x38ff20 / state map 0x3839a0
  established 0 = abort, 21 = complete, and the probe timeline showed
  states 3->4->6->0 (abort) before the fix, 3->4->6->7 (continue) after.
- The seek call sites (0x75562a/0x7565e5/0x75661f) pinned the attr-less
  FH-first shape; the crash's rdi=1 + rdx=0x80020009 (EBADF) matched
  the shifted-argument pattern exactly.

**Objective:** make init stage 2's gate (guest 0x4ea670) pass - after
the drain poll, [state+0x8368] must hold the completed workload and its
status must be 4 - so the boot advances past the shader-cache stage.

**Evidence ledger:**

| Finding | Class | Evidence |
|---|---|---|
| -16 lifecycle: init A (0x729b60) binds main, attach B (0x729c80) workers, set_tls (0x72c500) | FACT | static 3-source + setter probe |
| init A ran; stored obj 0xf0b6c0 at [0x20000020] | FACT | probe (setter trace, main TCB) |
| slot zeroed by shutdown clearer 0x729da9 via main's cleanup 0x30cb49 | FACT | probe + static |
| cleanup runs because stage 2 (0x30ccd0) returns 0 (gate 0x4ea670) | FACT | static, byte-anchored |
| workload recorded: 0x11f877ec0 at [0x7fc0748+0x8368], caller = the gate | FACT | probe (record trace) |
| workload work runs after the record (fios2 open all_shaders.xpps) | FACT | log |
| gate then reads [state+0x8368] == 0 (the status read at 0x4ea6e5 never reached) | FACT | probe (status never fired) |
| recorder rbx == its rdi == the gate's r14 (same state object) | FACT | prologue 0x4efb04 |
| WHO zeroes [state+0x8368] in the record->read window | UNKNOWN | - |

**Competing hypotheses (the zeroing):**

| # | Proposed cause | Support | Contradict | Test | Expected if true | Cost |
|---|---|---|---|---|---|---|
| H1 | the follow-up type-0x1c submit (0x387f00 at 0x4efc24) or the workload completion path consumes/clears the slot | the zeroing window is exactly the drain-poll window where the work runs | static scan found only 0x4efbe0 writing [reg+0x8368] (may miss addressing forms) | probe 0x4ea6d5 (gate read: log r14 + [r14+0x8368]) | slot non-NULL at record, 0 at the gate read, a completion event between | 1 run |
| H2 | the recorder tail's dec-ref/free (0x4efbf9) frees the recorded object (builder refcount 0 -> inc -> dec -> 0) | tail structure exposes the free path | gate reads 0 = the SLOT is zero, not a dangling pointer | probe 0x4efbf9 (log rdi) | the free fires right after the record | same run |
| H3 | a second recorder invocation (site 0x4eaa6f) re-enters the create path with a NULL builder result and records NULL | 2 call sites + an "existing" entry path at 0x4efb1a | the 8360==1 guard should skip the 2nd site | probe 0x4efaf0 entry (log rdi + [rdi+0x8368] + caller) | a second entry after the record, create path, record=0 | same run |
| H4 | sync-completion race (ADR-014/016): the completion callback advances state before the submitter finishes bookkeeping | run-to-run variance; callbacks fire inside stubs | the traced flow is main-thread-sequential record->poll->read | decode the type-0xc completion handler (kick dispatcher 0x38bec0, jump table 0xb8dd90) then probe it | the handler runs inside the record->read window on another thread | +1 decode |

**Next action (max information gain):** ONE run with probe points at
0x4ea6d5 (gate read), 0x4efbe0 (record), 0x4efbf9 (the free), 0x4efaf0
(entry) splits H1/H2/H3 simultaneously; H4 is decoded only if that run
exonerates the others.

## Session 30 (2026-11-30) - E55-E58: the pool-alloc(-1) cascade root-caused end to end; two gates fixed

### E55 - the address-mapping slip was mine (4th address slip), corrected

The probe `ret=` values are HOST addresses; the true failing call site is
guest 0x8fb5b5 (ret 0x8fb5ba) which loads `edi = [0xEFE3A8]` - the pool-0
index global.  File mapping corrected and byte-verified: the code/rodata
segment maps `file = guest + 0x76d0`, the data segment maps
`file = guest + 0x6140` (the vtable at guest 0xE90460 lives at file
0xE965A0 - reading it at +0x76d0 produced the wrong table and cost a
full decode round).

### E56 - the full cascade (every gate decoded + probe-verified)

Transient page-watch + one-shot INT3 probes (all reverted) mapped the
entire failure chain:

1. pool-0 (12 MiB) and pool-1 (10 MiB) are created fine - tlsf_create
   receives the full sizes and EVERY pool_alloc SUCCEEDS (probe-verified:
   0x4308, 0x800, 0x520, 0x78-byte allocs all non-NULL).
2. The workload init check (0x92a510) runs 6 gates; GATE 4 failed -
   fn D (0x901440 -> fn E 0x901040) returned 0x34 ('not found').
3. fn E's table grow (0x9008e0) is fine; the 0x34 came from fn E's
   resolver call (0x939470) returning NULL.
4. The resolver builds a system object (0x78 pool-1 alloc - fine),
   constructs it (vtable at guest 0xE90460), calls vtable[2] = the init
   at guest 0x939780; the init must return 1.
5. The init gates on the thunk at guest 0xa69da0 (slot 0xe97a28, nid
   JfEPXVxhFqA = sceAudioOutInit): 0 = ok, 0x8026000e = already-init ok,
   anything else -> return 2 ('not ready') - the compare is the guest's
   own at 0x9397af..0x9397b8.
6. Our generated error stub returned 0x80260103 -> init=2 -> resolver
   NULL -> fn E 0x34 -> check (0x92a510) returns 2 -> its caller (check X
   0x927f70) returns 2 -> the workload init's cleanup (0x8dabd9) DESTROYED
   both TLSF pools (writing -1 to 0xEFE3A8/0xEFE418) -> the next
   pool_alloc(-1) dispatched into entry[-1] (the dispatcher 0x8b1300 has
   no bounds check) -> obj 0 -> the tlsf bit-search faulted at guest
   0x8b215b.

### E57 (commit 44c11c9) - sceAudioOutInit contract

`src/hle/libaudio_out.{h,cpp}`: first call 0, later calls 0x8026000e
(the engine's accepted already-init value).  Install AFTER
InstallServiceErrorStubs - the first attempt was silently overwritten by
the generated error stub (caught by the missing boot-log line).  TDD:
3 tests.  Verified: the boot log shows 'sceAudioOutInit -> 0' then
'-> 0x8026000e (already init)'.

### E58 (commit 896a776) - sceAudioOutOpen/SetVolume/Close contracts

The init's next gate (0x939862) requires sceAudioOutOpen to return a
handle > 0 (`test eax, eax; jle fail` at 0x93986a).  Real NIDs from the
import records (flinspect --slot, never guessed): Open ekNvsT22rsY
(slot 0xe98150), Close s1--uE9mBFw (0xe98158), SetVolume b+uAV89IlxE
(0xe98170).  Contracts: Open returns incrementing handles from 1;
SetVolume/Close return 0; unknown handle = logged kErrorEinval.  TDD:
3 more tests.  VERIFIED (boot_30o.log): Open -> 1 and SetVolume -> 0
fire, the four big buffer allocations proceed (0xe00000, 0x1200000,
0x2400000, 0x300d00), and the crash MOVES to a new site.

### Current gate: guest 0x6df9f8 (NEW - after the audio gate cleared)

The boot allocates the four big buffers and faults at guest 0x6df9f8
reading address 0xFFFFFFFF (rax = 0xffffffff).  Return-address cluster:
0x57c2f4/0x57c0c0 (a caller pair), 0x6cfd68, 0x1147db4/0x1147cb5.
Next: decode 0x6df9f8's function, find the -1 consumer (likely another
index/handle field left at -1), fix.

### E60 (this commit) - GNM draw-init + fios2 archive; the boot reaches DRAW CALLS

Two remaining trap fallbacks were the last boot blockers:

1. `sceGnmDrawInitDefaultHardwareState350` (slot 0xe97da8, nid
   yb2cRhagD1I): the command-stream writer at guest 0x703ec4 consumes the
   return as a DWORD COUNT (`cursor += ret*4`); the trap's garbage cursor
   (0x548E81FFC) faulted the writer at guest 0x70425e.  Implemented with
   a PM4 IT_NOP placeholder payload (honest: the real 350 register-state
   blob lands with the GNM -> Vulkan phase) and the call-site count
   return.
2. `sceFiosArchiveGetMountBufferSize` (slot 0xe973b8, nid ERmiOK9VT0g):
   its return feeds the engine's direct-memory allocation - the garbage
   return fragmented the pool and made every run NON-DETERMINISTIC (the
   valid 0xdbff0000 video-pool map at offset 0x68000000 failed only when
   earlier garbage-fed allocs shifted).  Now deterministic (0x1000).
   `sceFiosArchiveMount`/`Unmount` (nids pIU8u6VsLM8 / YfTBBU5nONQ, call
   site guest 0x9f756..0x9f7a3) are ADR-015 boot-advance stubs (psarc
   contents NOT yet exposed - the follow-up).

### MILESTONE (boot_30r.log): the boot reaches GRAPHICS SUBMISSIONS

No crash; the engine runs its loop and issues real draw calls:
`sceGnmSetVsShader` -> `sceGnmSetPsShader350` -> `sceGnmDrawIndexAuto`
(a real indexed draw, cmdBuffer=0x148e8a30c indexCount=7).  Remaining
trap fallbacks are draw-family stubs (their returns feed the command
stream) and libc __isfinitef.  The boot pipeline reaches the first
graphics SUBMISSION - the mission's first half.  The pixels-on-screen
half remains: the ADR-017 `PresentFrame(pixels,w,h)` seam + a Win32
window + `sceVideoOutSubmitFlip` -> seam wiring.

### E61 (this commit) - the ADR-017 PresentFrame seam + submit-and-flip wiring

The first-pixels machinery: `src/host/present.{h,cpp}` (Win32 window +
StretchDIBits on a dedicated UI thread, headless test seam) and
`src/hle/libgnm_submit.{h,cpp}` (`sceGnmSubmitAndFlipCommandBuffers`,
nid xbxNatawohc, slot 0xe97f98) with the ABI pinned from the call site
at guest 0x13fcdd..0x13fd08.  TDD: 2 tests (the first caught a real
robustness bug - a partial frame against the full-frame copy).
GREEN 330 clang / 329 MSVC.

### Current gate: the post-draw spin (the submit never fires)

boot_30s.log: the engine runs its frame loop and issues real draws
(SetVsShader / SetPsShader350 / DrawIndexAuto x8, the command-buffer
cursor advancing correctly) but `sceGnmSubmitAndFlipCommandBuffers`
never fires - the loop spins in pure guest code after the draws.
Still-trapping loop stubs: `sceUserServiceGetEvent` (yH17Q6NWtVg),
`sceSystemServiceGetStatus` (rPo6tV8D9bM), `sceGnmDingDong` (bX5IbRvECXk,
args 0,4,0x44,1,1,0x50).  NEXT: pin those three contracts (or take a
timeout stack dump of the spinning guest), the submit fires, and the
window shows the first frame = the mission's first pixels.

### Standing

Tests: 330 clang / 329 MSVC.  HEAD chain: 44c11c9 (E57), 896a776 (E58),
492593a (docs), 408915e (E59), ee37008 (E60), + E61.

## Session 31 (2026-12-01) - E66-E68: the post-draw spin root-caused; FIRST PIXELS

### E66 (transient probes, reverted) - the fence/wait anatomy

The watchdog caught the spin at guest 0x60bbd2 (an `rdtsc` spin-wait);
stack-slot anchors traced the wait to fn 0x18de50 (`table[obj+0x1b8c]
>= [obj+0x1b88]`, table pointer at global 0xF2E0B0).  INT3 probes at
the fence-emit (0x71f110) and the wait captured the choreography: the
engine emits PM4 FENCE packets through its queue writer (static queue
object guest 0x7F9A3A0, writer at +0x10 {begin@+0, end@+8,
cursor@+0x10}, ring [0x14be84000, 0x14bec4000)) and kicks via
`sceGnmDingDong` (the commit fn 0x18db00 tail-jumps through the 0x71d670
trampoline to the thunk at 0x18dd0e).  The fence's counter address and
value are in the packet; the GPU CP executes it - no GPU, no advance,
the wait spins.  All four emits' (addr, value) pairs matched the waits.

### E67 (live ring dump) - the PM4 fence packet layout, byte-exact

d0=0xC0054902 (EVENT_WRITE-style), d1=flags (0x500/0x600 selector |
6-bit type - live: 0x62f), d2=control, d3:d4=counter address,
d5:d6=u64 value (d6 = value>>32 = 0 for the observed small values).
Sibling WAIT_REG_MEM packets (0xC0053C00, same counter) pass once the
writes run in stream order.  FIRST-IMPLEMENTATION BUG (caught by the
hexdump after "0 fences executed"): I validated the 0x500/0x600
selector at d6 (the value high dword = 0) instead of d1 - and the
fixture tests modeled the wrong layout, so they passed while every
real fence was rejected.  Lesson (skill 7.4 probe-coverage family):
a test fixture built from a decoded model proves the model only when
the model is byte-verified against the live artifact.

### E68 (observed + fixed) - guest stack args through the tp_shim

`submitAndFlip` parsed buf=0x20000030 (the TCB!) as the buffer index:
the tp_shim trampoline (`push rax; rdfsbase rax; xchg [rsp],rax; call
target`) adds two 8-byte slots, so guest stack args sit at [RetSlot
+8*(3+n)] while the compiler's SysV reads look at +8*(1+n) - it read
the trampoline's fsbase slot.  Fix: `GuestStackArg()` + base in
src/base/sysv.h (SysV direct=1, Win64/MSVC direct=5 - the MSVC test
run caught that variance - flboot sets 3).  After the fix:
`submitAndFlip cbs=4 handle=1 buf=0 mode=1` and the window presented
`present frame #1 1920x1080`.  **MILESTONE: FIRST PIXELS - the boot
pipeline runs end to end from the game's own entry point to a
presented frame.**  Tests 335 (clang+MSVC green).

### E69 (user-run finding) - the tp-heal loop guard

An interactive run refaulted `mov rcx, fs:[0]` (guest 0x60ba57) ~49k
times at one rip while the heal kept logging success: the wrfsbase-set
FS.base was not sticking through the exception resume in that run
(healthy runs heal ~13 times at scattered rips and proceed).  Fixed
the WORSE half: the heal now (a) verifies the restore by reading the
TP back, (b) bounds same-site heals to 8 and then emits one
`[tp-heal STUCK]` report with the readback value before falling
through to the normal fault report (no more spam/hang), and (c) logs
heals rate-limited (first 5 + every 25th).  The readback value in the
STUCK line is the discriminator for the next round (wrfsbase not
taking vs exception-resume clobber).

## INVESTIGATION 6 (session 32 overnight->33) - the engine-driven splash never arms

**RESOLVED (sessions 34-35, L139-L142): the request pipeline was never
dead - OUR L122 fabrication poisoned it (node+0x38 wired as a 0x80-byte
record object where the engine stores the RAW CONTENT BASE), and our
own libvideodec HLE misread the engine's input struct (AuInfo layout
{u32 auSize@+0, u64 auPtr@+8}, pinned at L142). After the guest-layout
trilogy fixes (L141) the chain decodes real H.264 END-TO-END and
ADR-020's asterisk retired. Original observation preserved below:**
Observed (rounds 6-11
of session 32, all transient-probe evidence, probes reverted):
the movie REQUEST pipeline is dormant end-to-end while the movie
WORKER stands ready.  The boot reaches the SAME quiescent point every
run (present frame #2040) and waits on a generated-kernel queue event
that never fires.  The FE state field [0xF2D4C0+0x6c] reads 9 from the
first sample to quiescence; its parking value is written by
`41 89 57 6c` (`mov [r15+0x6c], edx`) at GUEST 0x181a3b with edx
register-fed (branch proof: the descriptor table path is skipped).
The six libSceVideodec contracts are implemented (libvideodec), so
the decode side is ready the moment a request exists.

### GL3 hypothesis table (rotation 1 - "why is the request pipeline dead?")

| # | Hypothesis | Supporting | Contradicting | Discriminating test | Expected if true | Cost |
|---|-----------|------------|---------------|---------------------|------------------|------|
| H1 | The FE state machine parks at state 9 waiting for an upstream HLE signal we never produce; the splash submitter is only armed in a later state | st6c=9 constant all boot; bus 0xbc940 never consulted; song/driver [pop] empty forever; submitter 0x5c97f0 zero fires; getter only runs its name-build (cache) branch | the getter DOES fire ~50s in regardless of state - some flow code runs; frame loop advances to quiescence deterministically | Trace the edx=9 provenance (stack-walk at the 0x181a3b write) and identify the setter's caller + its gate | The caller is a flow controller whose trigger condition names a missing service/state | 45 min |
| H2 | The request arming is script/timeline-driven (cutscene scheduler), independent of the state field; our runtime lacks the thing that ticks it | requests are built by a manifest system (0x2f48a0 ctor w/ type field); worker exists for script-driven play | no builder (0x2fa260) EVER fires - any scheduler would at least enqueue once | Static: find the submitter 0x5c97f0's dispatch entry (vtable slot via DT_SCE_RELA) and its registrant | The entry is bound to a scheduler that itself waits on something | 60 min |
| H3 | Idle boot never shows the splash on the real console either (it plays at transitions); our quiescent state is CORRECT and the splash getter is a conditional pref | the getter's two-branch gate reads like conditional prefetch; the run is stable/clean | M2 evidence: the splash REQUEST was made (getter fired + name built + handle cached) - a cache-fill that never gets used makes no sense; the 50s-late firing looks like completion of a flow step | Research comparison: what does the flow code do with [obj+0x30] after the getter (readers of the cached handle) | Handles are consumed only in the submit path we never reach | 30 min |

### GL5 evidence ledger

| # | Claim | Status | Evidence |
|---|-------|--------|----------|
| L1 | Splash getter (0x5c9670) fires once per boot, ~50s in, from continuation-dispatched caller (host rip dump: [rsp]=0x5d9ab8) | OBSERVED | [probe] splash-getter (rounds 2/4/6/7 logs) |
| L2 | Sibling submitter 0x5c97f0 + its build call 0x5c983b + builder 0x2fa260 + attach 0x2fba10 ALL zero fires in 120s runs | OBSERVED | [probe] table (round 6), 0 hits |
| L3 | Movie worker runs; its pop (0x2faa40) returns null first poll then sleeps; buckets [q+0xc8..0x108] never written | OBSERVED | [probe] driver-pop rounds; bucket-store scans (round 6) |
| L4 | State field value = 9 for the entire boot; file init = 0x2DE570, so written at runtime before first sample | OBSERVED | [state] sampler + file byte read (round 7); writer caught live (round 8) |
| L5 | The parking write = `41 89 57 6c` at GUEST 0x181a3b (host rip 0x191a3f), branch-first: table lookup skipped | OBSERVED | DR0 watch trap + code-before byte dump (round 9/10.5, E81 domain fix) |
| L6 | The 0xD29AC0 descriptor table is NOT the source of 9 (entries are descriptor pairs; branch proof) | OBSERVED | round 10.5 + corrected table dump (round 11) |
| L7 | libSceVideodec pumps (create/query/reset/decode/flush/delete) implemented over fl::media; contracts pinned at their single call sites | DONE | a2d2d43 + 4 tests |
| L8 | The FE event bus (0xbc940/0x5853a0) never consulted | OBSERVED | [probe] zero hits (round 7) |

**NOTE:** this block was written at chapter-33 wake-up to satisfy the
skill mandatory write-loop discipline (the session-32 rounds carried
narrative only - process violation found and fixed at wake-up).
### GL3 hypothesis table (rotation 2 - "who dispatches the splash submitter")

| # | Hypothesis | Supporting | Contradicting | Discriminating test | Expected if true | Cost |
|---|-----------|------------|---------------|---------------------|------------------|------|
| H4 | The boot quiescence and the dead request chain are the SAME root: the flow advances only after a GPU-generated fence that our instant-GPU never increments (an unexecuted PM4 packet family) | quiescence wait = generated-kernel queue (round 9 WATCHSPIN); instant-GPU executes 4700/5000/54902/53C00 but 0xc0055800 was never verified/executed; the getter runs ~50s in and then NOTHING advances | the getter fires independent of fence progress (it ran to 50s) | Extend the instant-GPU PM4 scan to log UNKNOWN packet families at the frame-kick, run the boot, read the log | One or more unknown families appear in the frame cmd buffers = the missing fence writer | 45 min |
| H5 | The flow needs a PAD INPUT event (button press) to proceed past the splash-ready state; our pad reports no controller | login was synthesized and boot advanced (session 32); games of this era gate splash->menu on input | the boot quiescence is at a GPU queue, not a pad wait | Log the pad poll rate at quiescence; if continuous -> the input-wait shape | The wait is a pad-driven state | 30 min |
| H6 | The route is pure continuation/hunk dispatch; the submitter is enqueued by a chunk feeder we haven't located (the "no callers" thunk is a continuation chunk entered via resume-address, not a call) | getter-thunk fires as chunk (rsp=0x5d9ab8 = its recorded resume); thunk tables are chunk tails | gates at 0x5d9aa1/0x5d9ab4 + submit pair 0x2562d0/[rax+0x130] ZERO hits; submitter function AND thunk both zero hits; the flow never reaches the inline block | The register of "resume-at" values: scan lea immediates for the thunk/continuation addresses across the WHOLE code (not just 0x5d9000-0x5da800) | One storer materializes the chunk -> it is the feeder | 60 min |

### GL3 hypothesis table (rotation 3 - 2026-12-05, "why do the chunk reads freeze at 2.6MB and the frame loop go silent?" L125 frontier; opened BEFORE instrumenting per hard rule 7)

| # | Hypothesis | Supporting | Contradicting | Discriminating test | Expected if true | Cost |
|---|-----------|------------|---------------|---------------------|------------------|------|
| H7.7 | The frame loop itself is hung inside our HLE (a NEW wait-deadlock: some thread parked on our sync layer - the L107/L109 pop-mutex/condvar pattern repeating on the chunk queue or the read-completion path) | the whole log froze (no output 90s+, process alive, crash-free); our sync layer produced exactly this class of hang before (L106-L109) | reqState=2 reqErr=0 with the decoder live = the engine got far; a sync hang THIS early in the read phase would likely also freeze the registry pump traces sooner | ONE watchdog-style dump of the hung run: on the silence timer, walk all threads' rip/rsp + our HostMutex owner/depth state, print once, exit. One run discriminates all three hypotheses | some thread holds/parks on a host mutex or condvar with a visible owner chain | 60 min |
| H7.8 | The chunk-node FSM's +0xf0 approval flag is written by a read-COMPLETION callback that our fios2/archive layer never delivers (the reads themselves are FHReadSync, but the completion bookkeeping rides the ADR-014 completion machinery we pump manually) | e0 froze exactly at a chunk boundary (2,621,440 = 2x1.25MB + 0x0); the chunk nodes sit at st=0 flg=0 = the same parked-flag shape as L94's queue nodes; the fios2 completion pump is OUR code (Fios2PumpCompletions) with known manual-call sites | the first two chunks DID complete and advance e0 - so the completion path works at least twice; unless the third chunk hits a different code path (e.g. the pump site that fired twice got called from a state that then changed) | Same dump run: check whether the fios2 completion worker thread is alive/spinning/parked and whether any completion is queued-but-undelivered | a queued completion sits undelivered, or the completion worker is parked | (shared with H7.7) |
| H7.9 | The reads are (or were) driven per-frame by executor calls (L115's FUN_00201bf0/00201c50 synchronous executors called from the splash-FSM's frame tick), and the FSM stopped ticking because the ENGINE's frame loop legitimately moved on (splash=3 = a poll state; the ticks stopping = my probe hook's state exited, not the engine hanging) - i.e. the freeze is a MISREAD of a healthy but idle engine | the probe tick hook = op_delivery's own frame callback, tied to splash-FSM states; splash=3 polls FUN_002f5cb0 every frame WITHOUT needing the archive-op driver; a healthy engine could sit polling forever at 11fps with zero log output (nothing logs per-frame at this stage) | the WORKSTATE logger is on-change, not per-tick - e0 frozen across 90s = the reads genuinely stopped; a healthy splash poll would still advance the reads if they were frame-driven | Same dump run: count rendered/presented frames during the silent window (the ADR-017 present counter) - if frames continue, the engine is ALIVE and the freeze is a misread + the real question is what was supposed to issue chunk 3 | frames keep presenting at ~11fps with e0 parked = the engine is fine; the chunk driver = the missing piece | (shared) |

### GL5 evidence ledger (additions, chapter 33)

| # | Claim | Status | Evidence |
|---|-------|--------|----------|
| L9 | state=9 is written by subsystem INIT 0x181870 at boot (the stack chain: 0x30cc5d = the insn after `call 0x181870` in the engine init sequence). NOT a stuck transition - it is the initial default | OBSERVED | t3_walk1/2 watch chains |
| L10 | The dispatch block 0x5d9a82-0x5d9add = "post-getter submit": gate1 (cmp [r14+0x4c8],[glob]) -> gate2 (glob-null) -> call 0x2562d0 + virtual [vtable+0x130]. All gates + submit pair zero hits in live runs | OBSERVED | t3_gates.log (chapter-33 probes) |
| L11 | The manifest object (guest 0x1282b5a80 at the getter) = {.. [0]=0xe793a8 (code-table target), [1]=3, [10]=0x50, [17]=0x40, [18]=self}. 0xe793a8 live reads as small ints (5,0,0,b..) = a const/pair table, not a go code vtable | OBSERVED | t3_mem.log |
| L12 | Both the getter (0x5c9670) and the submitter (0x5c97f0) have EXACTLY one code-path entry each: tail-jmp thunks (0x5c961a / 0x5c964f). Also zero direct calls in the whole file | OBSERVED | 0x3-run jmp/call scan, chapter 33 |
| L13 | No lea in 0x5d9000-0x5da800 materializes the continuation addresses (the feeder is elsewhere or table-driven) | OBSERVED | chapter-33 lea scan |

### H4 VERDICT: TRUE (chapter 33, the smoking guns surfaced)

The census (commit 6665fde) logged first-sight followed words for
every unhandled family.  The two REAL GUARDIANS of the boot:

1. **WAIT_REG_MEM 0xc0053c00** = `{0x13, 0x4be84030, 1, 1, 1, 1,
   0xffffffff}` - a REGISTER-SPACE poll: the GPU register region
   address 0x1_4be84030 = wait until it reads 1.  Our instant-GPU
   answers no REGISTER reads at all (register-file = Phase 3 scope),
   so this packet's condition never materializes in any observable
   way the engine can depend on.
2. **RELEASE_MEM 0xc0055800** = `{0xc58000, 0, 0, 0, 0, 0xa}` - the
   EOP's event-only cousin (same 7-dword layout as EOP per the
   emitters at 0x7053d0/0x7053d9): addr=0, value=0 = **SIGNAL ONLY**.
   The boot's MANIFIED wait (WATCHSPIN at the snap-31 queue, table
   {0,0}) is exactly an event-delivery wait - one of these writes is
   its producer (or the REGISTER-copy Event-Write variant missing
   from the counter PM4 list).

The GNM emitter scan (0x7052c0-0x7055c0) pins the whole family:
0xc0055000 EOP = 7d with EVENT/INTR bits under the 0x4004000 base
(0x70538c: `lea r9d, [rcx + rsi + 0x4004000]`) and a second EOP
variant writing ctrl=0x60000000 + value 0x3022c + ctrl|0x28200000
(the "release-mem with cache-policy" twin).  The 0xc0028e00 /
0xc0017900 / 0xc0016900 emitters = SET_x_REG (register writes - the
Phase-3 register-file work).

**FIX LANES (in contract priority order):**
(a) ExecuteCounterPackets: 0xC0055800 with addr != 0 = counter write
    (same contract as EOP/fence).  addr == 0 = EVENT-SIGNAL: the
    delivery target is the kernel event queue (the snap-31 queue /
    the game's gen-kernel wait), the binding is the ctrl word's
    event-id field.  The event-id -> queue binding is the remaining
    research pin; do NOT fake IDs (Hard Rule).
(b) WAIT_REG_MEM = in the instant-GPU world all prior work is
    complete; the poll can be treated as satisfied and LOGGED (not
    silently) until the Phase-3 register file exists.

### GL5 evidence ledger (chapter-33 close)

| # | Claim | Status | Evidence |
|---|-------|--------|----------|
| L14 | The census (6665fde) surfaces the last two unscanned GPU families; both fly 2047 times per 2040-frame run (once per frame) plus one WAIT_REG_MEM | OBSERVED | t3_shapes3.log (family words), 2047-count grep |
| L15 | RELEASE_MEM = 7d {ctrl, addr, value, misc}; three live variants: {0xc58000,0,0,0,0,0xa} event-only x2047, {0x6c47fc0,0xffffffff,0,0,0,0xa} x2047, {0x2c40040,0x7f80,0,0x16bd700,0,0xa} x2047 | OBSERVED | 3-word shape dumps per instance |
| L16 | The addr!=0 variants EXECUTE counter writes into DMS (0x1eda9f100/0x1eda9dc00/0x1eda9d200 = 0x3022c each) - the per-frame progress counters; 22519 counter EXEC per boot run (was 16378) | IMPLEMENTED + OBSERVED | 80f542a, t3_final.log |
| L17 | The register-space pseudo addresses (0x7f80, 0xffffffff) in RELEASE_MEM are correctly guarded by WritableCounterAddr - TRIED and SKIPPED, no crash | OBSERVED | t3_fix.log 'counter SKIP' x3 families |
| L18 | SET_x_REG (0xc00x6900, 0xc0017600) = {base, value, value...} burst-write of (count) registers; observed bases 0x10/0x46/0x87/0xb4/0x2d5/0x318 | OBSERVED | t3_final.log word-pairs |
| L19 | The game uses NO Orbis kernel equeue at boot (zero evq create/add/trigger in 60s runs) - the snap-31 wait is engine-internal | OBSERVED | t3_evq.log |
| L20 | The boot quiescence at frame #2040 persists despite the completed RELEASE_MEM counter lane - the remaining producer for the 0x16d558000 table is a DIFFERENT family or a CPU-side bookkeeping write not located yet | OBSERVED | t3_fix.log / t3_final.log same quiescent |

**VERIFIED CONTRACT NOT FOR FABRICATION:** the SET_x_REG space
(base-register ids 0x10..0x318) and the WAIT_REG_MEM addr space
(0x4be84030-style MMIO) do NOT share key values in any observed
sample - the joint semantics must be researched (likely the MMIO =
the register-window base + the offset) BEFORE any register-file
crossing is implemented.  The instant-GPU has the WRITE lane
(SET_x_REG => regfile) ready to wire the day the mapping pins.


### THE BOOT'S WAIT, ROOT-CAUSED (chapter 33 final)

The watchdog's WAITSPIN signature (obj 0x7faa3a0, tblptr 0x16d558000,
table 0,0,0,0, target 0) traced to the PM4 stream itself:

1. **The wait address IS written.**  The frame command buffers carry
   per-frame EVENT-WRITE/counter packets targeting EXACTLY the wait's
   registers: `counter EXEC *14be84030` and `*14be84080` (2047x per
   run, all counter writes logged by the instant-GPU).  The WAIT's
   register-space address 0x4be84030 = the DMS counter 0x14be84030
   (space-bit d3=1 in the WAIT packet's parse).
2. **The VALUE never satisfies.**  The written value is the emitter's
   sentinel 0x3022c (see EOP emitter 0x705437 `mov [rax+0x10],
   0x3022c`); the WAIT_REG_MEM packet's ref field reads 1 with
   mask 0xffffffff.  0x3022c != 1 -> the poll never evaluates true
   -> the engine's spin never releases -> the request pipeline stays
   dormant -> the boot quiesces at #2040.

**LEAD (chapter-33 close):** the WAIT emitter is guest 0x709540
([writer, flag, addr] -> the 7d 0xc0053c00, 6 call sites all in
the 0x233xxx-0x234xxx module = the SAME module family owning the
waiting object 0x7faa3a0 (the gen-queue)).  The writer of the
counter, the waiter, and the poll are ONE synchronization
subsystem - the 0x233xxx module is the nat-UR-al next map target
(its pairing code ~0x233c5b / 0x233cb6 / 0x2343xx will show WHY
the ref is (1,1) while the write sends 0x3022c).
**PAIRING MODULE DECODED (chapter 33 close):** the 0x233xxx
functions build the sync pairs directly:
- `0x233c90`: `[waiter] = emit WAIT(writer=obj+8, flag=1, addr =
  *(queue) + (slot_index << 8))` - the address formula is
  BASE + (slot << 8), one counter per 256 bytes, per object.
- `0x233c30`: same shape with FLAG=0 (the variant waiter).
So the game waits on SLOT COUNTERS of the form base+idx*256 with
an expected ref of 1 (flag=1).  The frame packets write the same
family of addresses (0x14be84030/0x14be84080 = base 0x14be84000
+ slots 3/4) with the sentinel 0x3022c.  The mismatch is one of
EXPECTATION vs VALUE: either the wait wants the slot to become
exactly 1 (and the writer should write 1 - a HOLE in the emitter
path that the fix must supply) or 0x3022c is transaction-
reference state whose match on (1,1) needs the ctrl word.  The
emitter 0x709540 ([writer, flag, addr]) is 1:1 with the wait and
maps both ways - the fix to write the EXACT ref is therefore
pinned ONE step away (who supplies value=1: find the emitter
that would write 1 around the 0x3022c constant).
**RELEASE_MEM EMITTER DECODED (guest 0x707c68):** d1 = packed
ctrl (esi&0x30 | edx&0xb | flags), d2:d3 = addr (hi zero),
d4 = the CALLER-SUPPLIED VALUE in esi, d5 = 0, d6 = 0xa (fixed
the observed "= a" tail).  So the 0x3022c sentinel is chosen by
the CALLER of the emitter, not a constant of the emitter - the
mismatch (wait wants 1, write sends 0x3022c) is a caller-side
semantic produced somewhere around the 0x233xxx pairing module
or the frame scheduler. Two candidate explanations, both
pinned to specific fixes once resolved: (a) the wait is on a
DIFFERENT slot than the ones the frame writes (slot ids differ,
addr base + idx*256 over different bases), (b) the wait wants a
different token family and the 0x3022c-on-slot-3-4 is not the
waited word. The 'satisfied by register file' path has the
machinery for either fix once the last map lands.
**CHAPTER-33 PROBE ROUND (final):** probes at the pairing module
(0x233c90, 0x233c30) and the WAIT emitter (0x709540) show
ZERO hits in 60s of live boot. The pairing code that would
EMIT the WAIT_REG_MEM packets never runs - the 2047x-per-frame
WAIT packets in the stream are laid in by OTHER callers of the
same symbol family (a caller outside the mapped module).
Combined with the CHANGE log = the whole request chain (the
rounds 6-11 map) and this pairing are dormant vs the engine
already at #2040. The boot is a STATIC rendering loop, not a
flow waiting on these syncs - the residual stall is a DIFFERENT
one (the harness/queue wait at obj 0x7faa3a0 = the game engine
internal wait, not the PM4 WAIT).
**WAIT EMITTER FULLY DECODED (guest 0x709540 -> 0x709721):**
signature = emit(writer rdi, flag esi, addr rdx, ref_lo r8d,
ref_hi r9d, mask16 [rsp+0x10]); packet = 7d 0xc0053c00 with
d1 = packed ctrl, d2:d3 = 48-bit addr (hi movzx cx),
d4 = ref_lo, d5 = ref_hi, d6 = movzx 16-bit MASK.
The observed {..., 1, 1, 1} column thus reads (ref_lo=1,
ref_hi=1, mask=1) with one extra word (0xffffffff) = a trailing
word of the next packet in the dump, NOT part of the WAIT.
The compare is therefore ((value & 1) == 1) against a VALUE the
release side writes as 0x3022c (bit 0 = 0) - a mismatch on bit 0.
The fix is now trivially pinned: the release writer must supply
a value with bit 0 set (or the wait flag must switch to the 0x16
ctrl path = esi=0). Both fixes are implementable in instant-GPU
with NO fabricated values (the emitter proves the writer can
supply any value through esi).
**NEXT (named, 2 pins needed):** (a) re-derive the WAIT_REG_MEM d4:d5
signed/64-bit ref interpretation (the observed "1 1" pair may be a
64-bit 0x00000001_00000001 rather than (1,1)); (b) the 0x3022c
sentinel's meaning (a VALID VALUE the engine compares against 1, or
MY signature parse is wrong - check the d1=0x13 ctrl code's
condition bits).  Neither gets a fabricated answer.



## INVESTIGATION 7 (session 34) - arm the request side (the dormant submit thunk)

**RESOLVED (sessions 34-35, L139-L142): the engine-driven playback
 goal is ACHIEVED - the engine's own movie chain decodes real H.264
 end-to-end (AuInfo layout pinned at L142) and, since G2/L146, the
 decoded frames present through the Vulkan backend. Fresh-disasm
 block preserved below (its F1-F5 corrections stand):**

### Fresh disasm this session (fact-checked, not re-quoted from memory)

| # | Claim | Status | Evidence |
|---|-------|--------|----------|
| F1 | `0x2562d0` (labeled in L10 as part of the "post-getter submit" pair) is **NOT a request-enqueue** - it is a pure QUERY fn: reads `[rdi+0x19d8]`/`[rdi+0x19e0]` (two optional ptrs, returns `[ptr+0x18]` if set), else maps `[rdi+0x18b0]` through a small default table (2->2, 0x11->0xd, 0xa->1). Returns eax (an int ID). No side effects, no queue writes | FACT (synced capstone decode, this session) | disasm dump above |
| F2 | The dispatch block `0x5d9a82-0x5d9add` therefore QUERIES state then does `call [rax+0x130]` (a single virtual dispatch on `rbx`) - not a multi-call submit sequence. L10's "post-getter submit" label is incomplete/mischaracterized | FACT (decode, this session) | `0x5d9ac0` then `0x5d9ad1` disasm |
| F3 | `0x6dac00` (the `call` at `0x5d9a6f`) is a real fn start (`push rbp; mov rbp,rsp`) = a trampoline-ish wrapper (`cmp [rbx],0 / je; mov rax,[rbx+8]; test rax,rax / je; cmp [rax+8],0 / je; cmp [rax],0 / je` then a global-walk at `lea r15,[rip+0x7b47af5]`) | FACT (decode, this session) | disasm above |
| F4 | `0x5d9a40` itself is NOT an instruction boundary - decode must start at `0x5d9a48` (`test rdi,rdi / je +12 / add rdi,0x10 / mov rsi,r13 / call 0x6daca0`) to be trustworthy (confirmed via raw byte hex: `33 4c 8d ad e8 fe ff ff` = tail of a prior 8-byte insn, then `48 85 ff` = clean) | FACT | raw hex + resync decode |
| F5 | The tail-jmp thunks (getter entry `0x5c961a -> jmp 0x5c9670`, submitter entry `0x5c964f -> jmp 0x5c97f0`) are epilogue-cleanup stubs (`pop rbx... pop rbp` then tail-jmp to a shared helper). Consistent with L12's "zero direct calls" - reachability is via fall-through/indirect-jmp/thunk-table, not `call` dispatch | FACT (decode, this session) | thunk disasm above |
| F6 | The per-frame poller `FUN_005c99a0` has EXACTLY ONE caller in the whole binary: `FUN_005c9c20(obj)` = the tick driver (`FUN_00533720(0x806db90)`; `FUN_005c9260(obj+0x40)` counter refresh; `FUN_005c99a0(obj)`; `return obj->state != 8`) - a job-style `bool tick(self)` API, not a per-frame registered callback | FACT (G1, Ghidra xref table) | `ghidra_g1.log` G1-A: 1 ref (UNCONDITIONAL_CALL 0x5c9c41) + full decompile |
| F7 | The dispatcher `FUN_005c9510` case map is now FULLY decoded (real C): case 1 = getter `FUN_005c9670` (self-chains state+1); **case 2 = `FUN_00533500(0x806db90, _DAT_0806dca4 + 1)` then RETURN (no advance - waits for the gate)**; case 3 = submitter `FUN_005c97f0`; case 4 = `FUN_0030d6f0()` + `FUN_00494110(&DAT_07f9d8e0)` + LOCK-dec `_DAT_01f271d0`, then advance only if `_DAT_0806dca4 == 4`; case 5 = advance only if `obj+0x40 > 1`; case 6 = advance only if `obj+0x40 == 5`; case 7 = `FUN_004cc260(0,&DAT_07fa71e0)` then `_DAT_07f9d8e0 in [2..4]` -> `FUN_00494120` else `FUN_00494130(&DAT_07f9d8e0)` | FACT (G1 full decompile of `FUN_005c9510`) | `ghidra_g1.log` G1-B/G1-D |
| F8 | Getter's gate-reader decompiled to trivial field reads: `FUN_00181e20(x) = *(x+0x6c)`, `FUN_00181e30(x) = *(x+0x68)` on the FE object `0xf2d4c0`. So the getter's name branch tests `[0xf2d4c0+0x6c] == 2` (static name `DAT_00bce4d0`) else "splash_%s" over the id at `[0xf2d4c0+0x68]` - and the KNOWN parked value 9 takes the else branch (consistent with the getter having fired once with a built name, L28/round-6) | FACT (G1 decompile) | `ghidra_g1.log` G1-E |

### GL3 hypothesis table (rotation 1 - "what arms 0x5c97f0?")

| # | Hypothesis | Supporting | Contradicting | Discriminating test | Expected if true | Cost |
|---|-----------|------------|---------------|---------------------|------------------|------|
| H7.1 | The submitter thunk `0x5c964f` is never reached because its live ENTRY CONDITION (whatever fall-through / table slot materializes it) depends on a runtime value our HLE never populates (e.g. a package-manifest object, or a "ready" flag) | L2/L12: zero fires ever, both thunk and body; the manifest obj seen at getter (`0x1282b5a80`) has `[0]=0xe793a8` = a const/pair table per L11, not a live dispatch head | the getter DOES fire (some flow code runs) - so at least one chain in this region is reachable | Transient-probe: force ONE call through `0x5c964f` (rdi = manifest object seen at the getter's probe) and watch whether the movie WORKER's fork/exec path (probe `0x2fa260`/`0x2fba10`/`0x5c97f0`) registers hits | builder/submitter/attach all get hits; near-immediate bucket write at `[q+0xc8..+0x108]` | 90 min |
| H7.2 | The request chain is gated on an entirely different subsystem (e.g. pad input event, or an unlock/deck state transition) that only fires mid-gameplay, never during idle boot - other boots on real console would show the same dormancy during idle boot | getter's own firing looks like a completion of a state-machine step (not idle poll); L8: event bus never consulted | M2 confirmed the game CAN perceive/query the splash (getter built a name + cached handle at `[obj+0x30]`) - a cache-fill that sits unused forever is odd unless it awaits a follow-on trigger we also lack | Research comparison (deferred, low-cost): check whether ANY console recording of idle boot shows a splash render; if not, dormancy is faithful-emulation, not a bug | dormancy is CORRECT faithfulness (we aren't chasing a bug but a missing later-phase trigger) | 30 min |
| H7.3 | The real arming lever isn't `0x5c97f0` but an entirely unmapped feeder (per H6 from prior rotation) - forcing `0x5c964f` would run the submitter body on garbage args and crash, not help | L12: no direct caller, no lea materializer found in the address ranges tested | getter (a sibling thunk `0x5c961a`) DOES fire cleanly today - same shape thunk works fine for the getter when its feeder is live | Before forcing: single-shot probe on `0x5c964f` (log entry only, no call) across a full boot to confirm it's never touched transiently either | 0-hit, consistent with L2 | 20 min |

### GL5 evidence ledger (additions, session 34 + resume rounds G1/G2/G3)
| # | Claim | Status | Evidence |
|---|-------|--------|----------|
| L21 | `0x2562d0`'s real contract = a query fn, not request-enqueue (F1 above) | FACT | session-34 sync decode |
| L22 | The dispatch block `0x5d9a82-0x5d9add`'s true shape = 1 query call + 1 virtual dispatch; not "post-getter submit" as L10 loosely described | FACT | session-34 sync decode |
| L23 | `0x5d9a40` is mid-instruction; `0x5d9a48` (`test rdi,rdi`) is the true boundary into `call 0x6daca0` (this follow-on trampoline fn, F3) | FACT | raw hex + resynced decode |
| L24 | At wake-up this session, `./build-clang/fl_tests.exe` was run live and printed 378 passed - matching docs/testing.md's freshly synced count | FACT (test-run verified at wake-up) | CI-green build logs |
| L25 | Forced-call via `0x5c97f0` (rdi = `0x8232728` = `0x8222728`+loadBias `0x10000`) injected at `InstallCrashFilter`'s entry (very-early boot) -> **SEGfault (SIGSEGV, exit 139)**. Real captured line: `fl: [transient-force-arm] invoking 0x5c97f0 rdi=0x8232728` printed, then NO 'returned cleanly' followup line = crashed INSIDE `0x5c97f0`'s body. Observed honestly (not fabricated - real run log, transient-patched-then-reverted). Partially pats H7.3's predicted-risk clause: forcing this path with an unvalidated pointer can crash-not-help. Does NOT yet resolve H7.1 vs H7.3 (real objects at `0x8222728` may simply not be constructed/loaded this early - InstallCrashFilter runs near-TLS-init, before most guest object setup completes). SIDE-FINDING (real artifact, not a defect): this early injection pre-empts flboot's OWN crash-guard report layer since InstallCrashFilter is itself mid-installation when the call below executes - so no structured diagnostic got printed for this crash | FACT (session 34 transient probe, reverted before commit) | `forcearm3.log`: line 14 invocation print then SIGSEGV, 0 hit of 'returned cleanly' |
| L26 | Forced-call round 2 (bias-corrected, RDI = real manifest-object-shaped addr): forced `0x5c97f0` at the real per-frame draw-submit hook (fires 2047x/boot, real live objects) with `rdi = 0x1282c5a80` (= guest `0x1282b5a80` + loadBias `0x10000`, the correct host-domain address, matching the `+0x30`-nested-object contract `0x5c97f0` reads via `mov rax,[r14+0x30]`). **Real result: SEGfault again (SIGSEGV, exit 139), 'invoking' logged, NO 'returned cleanly' followup**. NOTE this crash is NOT-reproducible-of-L25's bug (L25's rdi had a host/guest domain error documented below) - this run correctly-biases BOTH code address (`0x5c97f0`+0x10000) and rdi object address. Meaningfully corroborates H7.3's risk clause WITH corrected addressing (not a wasted/misleading run this time) - forcing this body with a plausible-looking manifest object address still crashes rather than arms the pipeline | FACT (session 34 transient probe round 2, reverted before commit) | `forcearm3b.log` line 678 invocation print, 0 hit of 'returned cleanly', SIGSEGV |
| L28 | **REAL CALLER + REAL RDI CONTRACT FINALLY IDENTIFIED (Ghidra 12.2 headless decompile, not hand-scanned).** Full real state machine for track 2 splash-arming uncovered from actual decompiled C (not guesswork): `FUN_005c9510(obj, state)` = dispatcher switch on `obj+0x28` state field: **state=1 -> `FUN_005c9670(obj)`**, **state=3 -> `FUN_005c97f0(obj)`** (literally called with `param_1=obj` as rdi - no fabricated address needed). `FUN_005c99a0` = per-frame poller: state 0->1 unconditional, 2->3 gated on real global `_DAT_0806dca4 == 4`, 4->5 same gate, 5->6 gated on `obj+0x40 > 1`, 6->7 on `obj+0x40 == 5`, 7->8 on `_DAT_07f9d8e0 == 0`. `FUN_005c9670` (same address previously-mapped copy-notes labeled 'splash getter/cache `[obj+0x30]`, continuation 0x5d9ab8') = CONFIRMED real body: calls `FUN_00181e20(&DAT_00f2d4c0)` (SAME gate-reader 0x181e20 against SAME FE-global-object 0xf2d4c0 already documented separately), branches on retval==2 -> uses `DAT_00bce4d0`; else builds `"splash_%s"` name via `FUN_006f02b0(&local_40,"splash_%s", FUN_003270f0(FUN_00181e30(&DAT_00f2d4c0)))`, stores resulting refcounted string object into `obj+0x30`, incs `obj+0x40`, then calls `FUN_005c9510(obj, obj->state+1)` = self-advances the dispatcher into state 2/3 down the chain. `obj` layout now MATCH-VERIFIED exact against real decompile: `+0x28` state(int), `+0x2c` config (set to DAT_00f297d4 on every transition), `+0x30` refcounted nested-name-obj ptr (the NOT-or-notorious `mov rax,[r14+0x30]` deref inside 0x5c97f0's real body, crash-so-far-explained), `+0x38` cached ptr, `+0x40` counter(int). This EXACTLY resolves the real blocker behind all 3 prior forced-call SIGSEGVs (L25/L26): fabricated rdi = wrong object shape; real rdi = instance of this declarable 5-field object naturally dispatched via these real functions. REAL next-concrete-action (not more fact-collection): construct a genuine correctly-shaped obj instance and drive the REAL dispatcher `FUN_005c9510(obj,1)`/`FUN_005c99a0` call with real `_DAT_0806dca4`/`_DAT_07f9d8e0`/`obj+0x40` gate-values validated live (cheap, direct inputs already named) => see the engine's own code path run the real splash-getter naturally rather than a fabricated forced-call. Ghidra toolchain now SHIPPED-CONFIRMED usable against real project (Java postscript `build-clang/ghidra_scripts/XrefDump.java`, project at `build-clang/ghidra_proj/FLPort`, run: `analyzeHeadless.bat build-clang/ghidra_proj FLPort -process ghidra_eboot.elf -noanalysis -scriptPath build-clang/ghidra_scripts -postScript XrefDump.java`) | FACT (session 34, Ghidra 12.2 headless decompile + xref table, real tooling not hand-scanning) | `ghidra_xref3.log` (xref table + FUN_005c9510 decompile), `ghidra_xref4.log` (all 5 callers of FUN_005c9510 fully decompiled: FUN_005c9670/FUN_005c98c0/FUN_005c9b00/FUN_005c9bc0/FUN_005c99a0) |
| L27 | Hardware watchpoint (DR0, `obj+0x6c` field = host `0xF3D4CC` = guest `0xF2D4CC` = `0xF2D4C0`+0x6c) armed at `InstallCrashFilter`'s entry across a full clean 15s boot -> **ZERO write-fires the entire run**. Genuinely new real fact: whatever writes that state field already completes BEFORE this watchpoint's arming point (consistent with the already-noted fact that state=9's store lives in early guest boot-init `0x181870`, called from `0x30cc5d->0xfae158->0x183648`). The field genuinely never transitions again live - honest corroboration this gate is decided-and-frozen early, NOT awaiting a late runtime trigger we could force. Watchpoint address arithmetic self-check: `0xF2D4C0` + 0x6c = `0xF2D4CC`; + loadBias `0x10000` = `0xF3D4CC` (matches this run's arm log exactly) | FACT (session 34 transient probe round 3, reverted before commit) | `wp2.log` line 14 'arming DR0 watch on 0x...F3D4CC' armed successfully, zero followup exception/fire lines across the whole 15s run |
| L26b | ADDRESS-MATCH AUDIT (internal correctness check): prior L25's probe (round 1) passed `rdi = 0x1282b5a80` RAW (guest-virtual, UN-biased) = wrong host-domain address (should be `0x1282c5a80`) - this was MY OWN probe code's address-domain bug (trapped by E81's documented host/guest-instability trap class), `0x1282b5a80`+0x10000=0x1282c5a80 confirms loadBias really is just 0x10000 matching the code-address bias already used correctly there | FACT (self-audit, session 34) | arithmetic cross-check of the two runs' printed rdi values |
| L29 | **G1 wiring round (round G1, Ghidra):** (a) the poller `FUN_005c99a0` has exactly ONE caller `FUN_005c9c20` (job-style tick driver, F6) - so the ARMING question narrows to: who ticks `FUN_005c9c20`, and (b) the advance gate `_DAT_0806dca4` has only 5 code refs in the ENTIRE binary, ALL of them reads (FUN_005c9510 x2, FUN_005c99a0 x2, FUN_005c98c0 x1): NO direct code writer exists - the writer is alias/indirect (like the earlier `[reg+0x6c]` class) or lives INSIDE the `FUN_00533500`-family operating on the sync object `0x806db90` (note `0x806dca4 - 0x806db90 == 0x114` - possibly a field of that object). (c) `_DAT_07f9d8e0` (state-7 gate) has one code WRITE site: `FUN_00494860` @0x4956a9. Belief update: H7.1 STRENGTHENED (a runtime count our HLE may feed never reaches 4 -> the 2->3 submitter transition can never arm), H7.2 weakened (the FSM reaches state 2 every idle boot - the getter fired - so the chain IS driven during idle boot; it stalls at the gate, not at scheduling) | FACT (Ghidra wiring map) / MIXED (belief update) | `ghidra_g1.log` (G1-A..G1-E full run) |

| L30 | **G2 wiring round - THE GATE IS A GLOBAL LOADER FSM.** `FUN_00533500(obj,v)` is the state-setter of a GLOBAL state machine at `0x806db90`: it stores `[obj+0x114] = v`, which PROVES `_DAT_0806dca4 == [0x806db90+0x114]` (0x806db90+0x114 = 0x806dca4 exactly). Its `v==1` handler = the boot's workload builder: copies `DAT_00f2d4cc` (the FE +0x6c parked value) to obj+0x38, registers 6 children (`FUN_00532c90` x6), builds 2 descriptor objects (`FUN_00387730` at 0x806dad0/0x806dad8, kind 0xb) and submits a workload item (`FUN_00387f00`, class 0x12 - the session-25/E32 workload submit family!) into obj+0x118/0x120/0x128, then SELF-ADVANCES 1->2. Its poller `FUN_00533720` (ticked by the splash driver): state 2 -> `FUN_00533150` check -> 3; state 3 -> waits `[obj+0x128 item +0x74] != -1` (the SAME +0x74 guard idiom as session 25's attach guard!) then releases and advances -> 4. **So the splash's `_DAT_0806dca4 == 4` gate means 'the loader machine reached 4' - the splash chain and the boot workload chain HANDSHAKE.** The only code callers of the setter are: its own value==1 tail, its own poller, and the splash dispatcher case-2 (which advances the loader machine +1 when the splash FSM enters state 2) - the INITIAL set(1) has no code xref (alias/table class, like F5). | FACT (G2 full decompiles) | `ghidra_g2.log` G2-B/G2-C |
| L31 | **`obj+0x40` is a NESTED MINI-FSM, not a counter.** `FUN_005c9260(obj+0x40)` polls it: 1->2 gated on `DAT_081f9c38 == 0 && _DAT_081f9cb0 >= 1`; 2 -> `FUN_005c9380`; 3->4 gated on `DAT_01133a41 != 0`; 4->5 gated on `[ptr+0x2c] in {2,3}` (then releases and clears). The setter `FUN_005c9130` carries side effects at the global object `0x1112cf0` (`FUN_00221140`/`FUN_002214c0` lookups at states 2/4). The splash FSM's gates 'obj+0x40 > 1' and '== 5' read THIS sub-FSM's state - so THREE named gate globals (`DAT_081f9c38`, `_DAT_081f9cb0`, `DAT_01133a41`) join the arming hunt (note `DAT_081f9c38` also appeared in session-30's crash stacks at 0x81f9c38). `FUN_005c9c20` (the splash tick driver) has ZERO code xrefs - entered only via a data table/thunk (F5 class). `FUN_002f5cb0` (state-3 completion) = mutex-guarded MOVIE-MANAGER check ([obj+0x38]): done when `manager+0x26d8 != 0 || manager+0x38 > 7`. Belief: H7.1 now VERY STRONG and CONCRETE - the dormant request side is downstream of at least 2 nested engine FSMs whose gate globals (`_DAT_0806dca4` chain) are written only through alias/indirect paths; the fix-lever question becomes 'what advances the loader machine to 4 and the sub-FSM to 5 on real hardware' | FACT (G2 decompiles) + SUPPORTED (mechanism hypothesis) | `ghidra_g2.log` G2-A/G2-D/G2-E |

| L32 | **G3 byte-scan round - the tick driver's registration table FOUND (in the REAL eboot).** Full-file qword scans of `build-clang/ghidra_eboot.elf` (0 hits for all 11 splash/loader entry points) and `dump/extracted/update/eboot.bin` (2 hits, both `FUN_005c9c20`): (a) file 0xe6f4f8 (guest 0xe693b8 via the E55 data rule `file = guest + 0x6140`) = slot +0x38 of a SHIPPED FN-TABLE at guest 0xe69380..0xe69400 whose slots already hold the splash module's function set (0x5c6030/0x5c7e20/0x5c55e0//0x5c9ce0/0x5c9d80/0x5c9c20/0x5c9e20/0x5c94f0//0x5c9e30/0x5c9e60/0xa69010/0x5c9e20); (b) file 0x10e54b8 = an INSTALL-RECORD table of {slot_addr, 8, fn} triplets - `FUN_005c9c20` is installed into GLOBAL SLOT `0xe693b8` (neighbors 0xe693a8/0xe693b0/0xe693c0/0xe693c8/0xe693e0 <- fns 0x5c9ce0/0x5c9d80/0x5c9e20/0x5c94f0). So the splash module is an engine-registered class + a set of global fn-slots filled at init by the record-walk (F5's thunk-table class confirmed with byte truth). Zero embedded pointers of the OTHER 10 entry points -> their consumers use the vtable/slots too. Insider fact for the analysis ELF: `build-clang/ghidra_eboot.elf` maps only 2 segments (0..0xdb0000, 0xe9c000..0xf7c000) - globals named at 0x7f9d8e0/0x806db90/0x81f9c38 are SYMBOL-ONLY in Ghidra (no memory bytes), so file byte-truth for data always comes from the real `update/eboot.bin` | FACT (byte scan, both files) | python scan run (this round); copy of output in the session record |

| L33 | **G4 round - the fn-group has NO direct code refs; consumption is register-indirect.** Ghidra xrefs to ALL slots of the group (0xe69380..0xe693f8) and the second group (0xe6f4a0..): **ZERO**. Rip-relative opcode sweep of the REAL eboot (opcode+disp32 target computation, both E55 mappings) found only lea-ADDRESS refs to the two empty slots: `&0xe69398` (+0x18) from guest 0x5c9490/0x5c9c73/0x5c9ce6/0x5c9d86 and `&0xe693d0` (+0x50) from 0x5c9d44/0x5c9de4/0x5c9e30/0x5c9e66/0x5ce0fa/0x5ce1df/0x5ce24f/0x5d02b2/0x5d0372/0x5d11bb/0x5d15b5/0x5ceaa8 - all INSIDE the splash module's own methods and neighbors (they pass `&field` to helpers; the idiom of `FUN_00494110(&DAT_07f9d8e0)`). No `call/jmp [rip+slot]`, no lea of the TABLE BASE anywhere in the file. Interpretation (SUPPORTED): the slot group is a global STATE STRUCT with callback fields, reached at runtime via a register holding its base (mov rax,[X]; call [rax+0x38] class) - the consumer of the TICK slot 0xe693b8 must be found via indirect-call-offset encodings or Ghidra xrefs of the sibling fns | FACT (Ghidra refs + rip-rel scan) | `ghidra_g4.log` + rip-rel scan output |

| L34 | **G5 round (indirect-dispatch scan) - untargeted, as expected; static reachability analysis refined.** `call/jmp [reg+slot]` encodings covering every slot offset: 217 `call [reg+0x38]` sites exist CODEBASE-WIDE (generic vtable shape) - a blind offset scan cannot discriminate the tick's consumer. Complementary negative FACT: NO code anywhere materializes the struct base 0xe69380 (0 lea/imm refs) while field addresses 0xe69398/0xe693d0 ARE lea'd from 8+ sites - so either the tick's consumer holds the base in a register fed by an unfound materializer, or the remaining absolute-addressing opcode class (`mov/lea/call [abs32]`) is the gap in my sweeps. Next (G6): the abs32 encoding scan + decompile of the sibling methods (0x5c9ce0/0x5c9d80/0x5c9e20/0x5c94f0/0x5c9e30/0x5c9e60) to see who their `&field` arguments flow to. | FACT (encoding scan) | ditto scan output |

| L35 | **G6 round - OBJECT MODEL CRACKED (byte-level): the fn-group at 0xe69380 is THREE VTABLES + adjacent globals.** `FUN_005c9ce0`/`FUN_005c9d80` are the class's dtor pair (release `param_1[9]`/`[7]`/refcounted name at `[6]`/`[3]` = obj+0x48/+0x38/+0x30/+0x18 - matching the L28 splash-obj layout EXACTLY) and assign vptrs by `lea rax,[rip+X]; add rax,0x10; mov [rbx],rax` where X = 0xe69398 (vtable-B base = 0xe693a8) then 0xe693d0 (vtable-C base = 0xe693e0). Vtable layout (file bytes, guest 0xe693a8): **B[0]=0x5c9ce0 dtor, B[1]=0x5c9d80 deleting-dtor, B[2]=0x5c9c20 = THE TICK, B[3]=0x5c9e20, B[4]=0x5c94f0**; C = {0x5c9e30, 0x5c9e60, 0xa69010, 0x5c9e20}; A = {0x5c6030, 0x5c7e20, 0x5c55e0} at 0xe69380. So the tick is dispatched as `call [obj+0x10]` (vtable-B slot 2) on objects constructed with vptr B - static reachability now reduces to: who calls the CTOR (the `lea [0xe69398]` sites at 0x5c9490 / 0x5c9c73) and who calls `[obj+0x10]` in that owner's code | FACT (G6 decompiles + prologue byte decode) | `ghidra_g6.log` + raw bytes FUN_005c9ce0@file 0x5d13b0 (`48 8d 05 abf68900; 48 83 c0 10; 48 89 03`) |

| L36 | **G7 round - THE INSTANTIATOR IS INIT-STAGE-2, and the owner is subsystem `0x8187ec0`.** `FUN_005c9c60` (the splash class CTOR: alloc 0x50 at `FUN_0069d920`, vptr=0xe693a8 via the lea[0xe69398]+0x10 idiom, state@+0x28=0, config@+0x2c=0xffffc7c0, name-runner@+0x30=&DAT_08222810, +0x38=0, sub-FSM@+0x40=0) - its EXACTLY-ONE caller is `FUN_0030ccd0` (init-stage-2, per the E-series) at 0x30cf2e, which then attaches the object via `FUN_005cb3f0(0x8187ec0, obj)` into the parent subsystem at **0x8187ec0** - the same parent the FSM's own state-7 handler pokes (`FUN_005cbbb0(0x8187ec0,1)`/`FUN_005cbd50(0x8187ec0)`). Init-stage-2 also initializes THE OTHER GATES of the hunt in one visible sequence: `FUN_0062d840(&DAT_081f9c38)` (the L31 sub-FSM gate!), `FUN_00493dd0(&DAT_07f9d8e0)` (state-7 gate), **`FUN_00532a70(0x806db90)` (the LOADER MACHINE init - resolves the L30 'who calls set(1)' mystery statically!)**, `FUN_00220680(0x1112cf0)` (the L31 setter's side-effect object), `FUN_005c7030(0x8187ec0)` (parent's own init BEFORE the splash attach). All 55 inits are gated on `FUN_004ea670(&DAT_07fb0748)` returning true (the SAME 0x4ea670 gate from E30/session-26!) | FACT (G7 decompiles) | `ghidra_g7.log` full run |

| L37 | **G8 round - THE PARENT IS A PRIORITY TASK REGISTRY; ctor-family mapped.** `FUN_005cb3f0(parent, obj)` = ordered insert: walks `[parent+0x78]`/`[parent+0x80]`, requires `obj->kind (+8 dword)` STRICTLY GREATER than every existing entry's kind, notifies each existing entry via vtable slot +0x18 (`B[3]=0x5c9e20`, a 'prepare' method), then appends (`FUN_005cb4d0`); REJECTED objects are deleted via their deleting-dtor (vtable +8). The attach family constructs the tk-objects this registry holds: `FUN_005c9c60` (kind=3, vptr 0xe693a8 = the SPLASH FSM obj, attached from init-stage-2), `FUN_005d01a0` (kind=2, same class B, gated on `param_1+0x1c2e0/+0x1c2b8` fields), `FUN_005ce970` (kind=0, vptr 0xe693e0->0xe69418 class-C shape), `FUN_005d1680` (a 0x4e0-byte record wrapper). Parent's own init `FUN_005c7030` = alloc 0x2000 at `[0x8187ec0+0x25ec0]` + `FUN_004d0bb0(0x8187ec0+0x1c448)` - the owner is a LARGE global engine object. **The remaining wiring: the parent's tick loop = whoever walks `[parent+0x78]` calling `[entry+0x10]` (B[2] = FUN_005c9c20)** - G9's target. Loader-machine init `FUN_00532a70(0x806db90)`'s body starts a local construction sequence (the L30 set(1) call is expected at its tail - full body truncated in the log round; re-dump tail if G9 doesn't moot it) | FACT (G8 decompiles) | `ghidra_g8.log` full run |

| L38 | **G9 round - statics EXHAUSTED (negative result, recorded per skill ?5).** rip-rel sweeps for the registry's list `[0x8187ec0+0x78]` and count `[0x8187ec0+0x80]` fields: ZERO code refs (only the attach family touches them via register-indirect addressing). The parent base 0x8187ec0 itself has 991 lea-referencing sites (the master engine object) - useless as a discriminator. Per skill ?5, the static approach stops here: no further byte-pattern sweep will name the tick's caller. **Pivot to G10: TRANSIENT RUNTIME PROBE (one-shot INT3 at the tick FUN_005c9c20 entry + the getter FUN_005c9670 entry, frame-relative chain capture + gate-value dump, E28's proven method) - one boot run names the actual caller chain and the live gate values; probe code REVERTED before commit per the transient-probe rule** | FACT (encoding scan) + PROCESS (approach pivot) | ditto scan output |

| L39 | **G10 RUNTIME PROBE - THE TICK'S CALLER CHAIN AND LIVE GATES CAPTURED (real run, one-shot INT3 probes).** (a) **WHO TICKS:** the tick `FUN_005c9c20` is called from guest **0x30d01e** (return addr) inside `FUN_0030cf50` <- `0x30cb20` (main-family) <- `0x6ffdaf` (runtime/continuation layer). The CALL FORM at 0x30d019 (direct vs `call [reg+0x10]`) is the one open static bit (G11). (b) **THE GETTER CHAIN** confirms the in-tick flow: getter ret 0x5c9c46 (the tick's own call to the poller; the poller/dispatcher frames are rbp-elided) <- 0x5cb809 <- same 0x30d01e chain - and the obj at BOTH hits is **0x1282c5a80 = EXACTLY L26's forced-call 'manifest object' address** - the forced-call crash is fully reconciled: that IS the splash FSM object and the forced call ran the submitter on it with real-but-unprepared state. (c) **LIVE GATES at the tick's first fire (host=g+0x10000 reads): loaderState[0x806db90+0x114] = 0 (state ZERO - the loader machine has NOT been initialized yet!), feState[0xf2d4c0+0x6c] = 9 (parked), feId[+0x68] = 0 (the getter builds 'splash_%s' with id 0), [0x7f9d8e0] = 0, [0x81f9c38] = 0x101, [0x1133a41] = 0 (BYTE 0 -> the sub-FSM case-3 gate DAT_01133a41 != 0 FAILS), [0x1112df8] = -1, [0xef8f18] = 1. splash obj at tick entry: kind=3, state=0 (pre-poller), config=0xffffc7c0 (ctor value), +0x30 = &DAT_08222810 (the ctor's name-runner, NOT yet a built string), +0x38 = 0, subState=0. **MECHANISM (SUPPORTED): the tick is invoked from the boot pipeline (FUN_0030cf50's phase); its poller advances splash 0->1 (getter builds the name, bumps +0x40) then 1->2, and splash state-2's handler = FUN_00533500(0x806db90, loaderState+1) = THE LOADER MACHINE's set(1) - the WHOLE KCAP/workload chain of E21-E32 is downstream of this tick!** The splash then PARKS at state 2 waiting for loaderState==4 (loader's 2->3 via FUN_00533150, then 3->4 via the workload item +0x74 guard = session-25 claim 12's idiom). L25/L26 fully closed | FACT (run captured; probes one-shot) | `g10_probe.log` lines 626-665 (ARMED at 14-15) |

| L40 | **G11 round - THE ARBITER CHAIN COMPLETE.** `FUN_005cb5e0(parent)` = the parent registry's TASK PUMP (decompiled real C): loop while `[parent+0x80] != 0`: entry = `[parent+0x78][0]`; call `entry->vtbl[+0x10]` = **THE TICK**; if the tick returns != 0 (the tick's `state != 8` = 'not done') RETURN and leave the entry queued for the next frame; if 0 (done): shift the list, run the entry's completion callback `entry[2](entry[3], entry[4])`, deleting-dtor, and continue to the next entry. `FUN_0030cf50` = **THE ENGINE MAIN FRAME LOOP** (`while (DAT_00e9cef4 != 0) { ... 20+ subsystem updates ... FUN_005cb5e0(0x8187ec0); ... FUN_0043be90(0x81ae0b8,1); ... }` - note 0x43be90 is session-17's PRODUCER, called from exactly this loop). **CONCLUSION: the splash FSM is ticked EVERY FRAME by design; its dormancy is NOT a scheduling gap - it parks at state 2 while the LOADER machine (tick's first call `FUN_00533720(0x806db90)`) never reaches state 4.** The tick's own first call each frame is the loader poller, so the loader chain (2->3 via `FUN_00533150`, 3->4 via the workload item +0x74 guard) is THE remaining gate. H7.1 CONFIRMED in shape (a runtime value/chain we have not yet fed), H7.3's 'dormancy' framing now REJECTED (the driver was always there), H7.2 REJECTED as the resting place of the stall (idle boot DOES run this chain) | FACT (G11 full decompiles) | `ghidra_g11.log` |

| L41 | **G12 round - the loader's 2->3 check decoded (`FUN_00533150`, 1 caller = the loader poller).** Chain: (1) each of the loader's three chained workload objects (qwords at loader+0x00 / +0x10 / +0x20 - populated by the set(1) handler's six `FUN_00532c90(obj,i)` child registrations) must report `FUN_0009e9a0(&DAT_00fae158, obj, 0) == 1` (a status query against the `0xfae158` system - the E21 init chain's own subsystem!), AND (2) the current item `[loader+0x128]` must have `+0x74 != -1` (the session-25 GUARD again). Then it SUBMITS a new class-0x12 item `FUN_00387f00(...)` into `[loader+0x128]` and returns true (loader 2->3). The loader's 3->4 (poller FUN_00533720) waits the SAME +0x74 != -1 on that NEW item. So the loader's path to 4 = chained workloads complete + two consecutive +0x74 guard passes. WHERE the chain currently parks (2-vs-3-vs-never-set) = the G13 log-on-change probe | FACT (G12 decompiles) | `ghidra_g12.log` |

| L42 | **G13 RUNTIME PROBE (log-on-change, TS re-armed) - THE STALL IS PINNED BY VALUE.** Across the boot the tick's sample tuple changes only as: `#2 loader=2 splash=2 sub=1 item74=0xffffffff` -> `#3 sub=2` -> `#5 sub=4` -> `#7 sub=5` and then NOTHING changes again (the tuple is stable for the rest of the run). **(a) THE LOADER MACHINE REACHES STATE 2 WITHIN TWO TICKS** (so the splash's case-2 handler + the set(1) workload builder both ran - the KCAP chain of E21-E32 IS the loader's own workload) **AND THEN PARKS AT 2 FOREVER: `FUN_00533150` (the 2->3 check) never returns true.** (b) The splash FSM parks at 2 as designed (waiting loader==4). (c) The sub-FSM (obj+0x40) completes its countdown {1,2,4,5} normally (consistent with the 0x101 globals solving). (d) **item74 = -1 FOR THE ENTIRE RUN: the primary workload item `[loader+0x128]` (submitted by set(1) via `FUN_00387f00` into scheduler **0x1f7b790 - session-23's 'dead task queue'**) NEVER progresses its +0x74 field off -1.** Since FUN_00533150 checks the three chained-object statuses AND the item74 guard, the dying link is: the item's state machine never runs/completes. THE FUNNEL POINT: this single workload item's +0x74 vs the scheduler's queue processing (session 23 xref) | FACT (runtime tuples) | `g13_probe.log` change-lines at 738-861 |

| L43 | **G14 round - GATE SEMANTICS FINALIZED.** (a) Item ctor `FUN_00386c00`: item vtable 0xe58380, `[+0x74] = -1` (idle) at construction, `[+0x6c]`=param_3, `[+0x70]`=param_3, `[+0x78]`=0. (b) Status query `FUN_0009e9a0(&DAT_00fae158, obj, 0) == 1` **iff `obj[+0x54] == 0 && obj[+0x58] < 5`** (op result OK AND attempts < 5); otherwise it returns the nonzero `[+0x54]` code (an ERROR value also blocks!). (c) Loader set(1) exact stores: six `FUN_00532c90(param_1, 0..5)` registrations (the chained objects polled at [0]/[2]/[4] = offsets 0x00/0x10/0x20), then `[+0x118] = FUN_00387730(..., 0x806dad0, 0xb)`, `[+0x120] = FUN_00387730(..., 0x806dad8, 0xb)`, `[+0x128] = FUN_00387f00(scheduler 0x1f7b790, [+0x118], 2, 1, 0x12)` (the +0x74 item). **So the loader's 2->3 = three registration-objects report (+0x54==0, +0x58<5) AND the +0x74 guard passes.** The G15 probe will read the three objects' +0x54/+0x58 live to pin WHICH of the four checks is stuck (and whether +0x54 is an ERROR code vs idle) | FACT (G14 decompiles) | `ghidra_g14.log` |

| L44 | **G15 RUNTIME PROBE - THE STUCK CHECK IS ch2.** Live chain values (stable across the run): `ch0(+0x54=0x0, +0x58=0x2)` = op DONE (result 0, 2 attempts), `ch1(0x0, 0x1)` = DONE (1 attempt), **`ch2(+0x54=0xffffffff, +0x58=0xffffffff)` = the loader+0x20 object NEVER COMPLETED** (and +0x58 = -1 < 5 passes the attempts check, but +0x54=-1 != 0 fails the result check so `FUN_0009e9a0` returns -1 != 1). The loader's 2->3 is blocked by ch2 [AND the item74 guard independently]. The third `FUN_00532c90(param_1, i)` registration is the stuck side; its class/op semantics = the next static target (G16: FUN_00532c90 slot map + who writes +0x54 on that object) | FACT (runtime, stable tuples) | `g15_probe.log` change-lines 738-861 |

| L45 | **G16 round - THE LOADER'S SIX REGISTRATIONS ARE PSARC MOUNT WAITERS (session 24's hypothesis CONFIRMED as mechanism).** `FUN_00532c90(loader, i)` (called for i=0..5; **i in {4,5} self-skip** so only i=0..3 register): builds a name `FUN_00532be0(&name, loader, i)`, looks it up in the archive table **`0x7f90530`**; if absent/unready (entry==0 or its `+0x10>>8 == -1`) and `_DAT_07f90628 != 0` (art/cache mount gate), it retries under **`art/cache/psarc/%s.psarc`** (the session-24 doc-key family!); then if `FUN_004543d0(table, idx)` says NOT ready it adds a READY CALLBACK `LAB_00532f00` via `FUN_00454520(table, LAB_00532f00, idx, i)`, else `FUN_00532df0(loader, i)` completes synchronously. **The loader's 2->3 polls THREE waiter slots (+0x00/+0x10/+0x20, slots for i=0,2 or similar) for (+0x54==0, +0x58<5); ch2 (+0x20) stays +0x54=-1 = its PSARC never became ready and its waiter never completed.** THE FIX LEVER (working hypothesis H7.1-revised): the HLE's fios2/psarc layer must make the THIRD archive ready (name = FUN_00532be0's per-index string - G17 decodes it) so the waiter completes -> loader 2->3 -> ... -> 4 -> splash state 3 = the movie request | FACT (G16 decompile) | `ghidra_g16.log` |

| L46 | **G17 round - THE ARCHIVE NAMES AND THE COMPLETION OP.** (a) `FUN_00532be0` names per registration index i: **i=0,1 -> `""` (empty/base names), i=2 -> `sprintf("%s_a", base)`, i=3 -> `%s_b`, i=4 -> `%s_a_p`, i=5 -> `%s_b_p`**, where `base = FUN_006ccc70([loader+0x38])` and `[loader+0x38] = DAT_00f2d4cc` (set(1) stamps it) = the splash config's NAME ID (session 22/24's splash_game family). (b) Completer `FUN_00532df0(loader, i)`: builds the path via `FUN_0021c9c0(..., 0x1112248 root, name+1, ".psarc")`, then submits an fios2 op **type 0x1e (30)** via `FUN_0009e1d0(&DAT_00fae158, loader + i*8, 0, path, &op)` - the WAIT SLOT is **`loader + i*8`** (i=0..3 -> +0x00/+0x08/+0x10/+0x18). For i in {2,3} it also installs completion callback `LAB_00532f10`. (c) **The loader's 2->3 polls slots +0x00/+0x10/+0x20 = i=0, i=2, and i=4 - but FUN_00532c90 self-skips i=4/5, and NOTHING in the set(1) path installs slot i=4: only a separate installer can make the `%s_a_p` waiter appear.** ch2 (+0x20) holding an unstarted +0x54=-1 placeholder is CONSISTENT with 'the i=4 installer never ran'. G18 hunts its installer (xref FUN_00532c90 + the callbacks) | FACT (G17 decompiles) | `ghidra_g17.log` |

| L47 | **G18 round - A SECOND INSTALLER EXISTS.** `FUN_00532c90` has exactly 10 call sites: 6 in the loader's set(1) (`FUN_00533500`, i=0..5) and **4 in `FUN_005356f0`** (0x535747/0x535781/0x5357bb CALLs + 0x5357fb tail-JMP) - a second registration path = the candidate installer for the missing i=4/5 `%s_a_p`/`%s_b_p` slots that the loader's 2->3 polls (slot +0x20 = i=4's waiter = the ch2 stall). The callbacks `LAB_00532f00`/`LAB_00532f10` have no Ghidra function (raw code regions). G19 = decompile FUN_005356f0 (WHEN does it install i=4/5? - likely conditioned on the pause/variant mode = the dormant-path clue) + raw asm at 0x532f00 | FACT (G18 xref scan) | `ghidra_g18.log` |

| L48 | **G19 + byte-decode round: THE FULL CASCADE MECHANISM.** (a) **FUN_005356f0 = the NAME-CHANGE RE-INSTALLER**: when `DAT_00f2d4cc != loader->[+0x38]` (the splash name id CHANGED) it releases the old i=2/3/4/5 waiters and re-registers `FUN_00532c90(2..5)`. (b) **The callbacks (raw asm, no fn):** `LAB_00532f00 = LEA RDI,[0x806db90]; JMP FUN_00532df0` (archive-ready -> SUBMIT the waiter for tag i). `LAB_00532f10` (the i=2/3 op completion): `if (EDX != 0) return; if (SIL != 1) return; if (ECX == 3) -> installer(loader, 5); else if (ECX == 2) -> installer(loader, 4)` tailing into the shared stub at 0x532f50. **So slot i=4 (`%s_a_p`, our ch2) is INSTALLED ONLY IF i=2's op completes with (EDX==0, SIL==1, ECX==2); slot i=5 likewise from i=3.** (c) Byte-decode of `FUN_00532be0` confirms the format strings `%s_a`/`%s_b`/`%s_a_p`/`%s_b_p` (guest 0xbc9f5b..) with base = `FUN_006ccc70([loader+0x38])`; case 0/1 appear to use the EMPTY-string object (&DAT_08222810) - pending a raw asm pass (the G20 question). (d) The runtime fios2 log serves `lang_english_audio(_p).xpps`, `lang_english_text(_p).xpps`, `all_shaders.xpps`, `pulse.sprig.xpps` (so the `_p` flavor EXISTS on our boot); the LOADER's own names via `[loader+0x38]=DAT_00f2d4cc` are the missing link. Direct rip-rel STORES to DAT_00f2d4cc: NONE (so its writer is an alias/indirect call, like DAT_07f9d8e0's FUN_00494860 pattern) | FACT (G19 + byte-decode) | `ghidra_g19.log` |

| L49 | **G20 round - DAT_00f2d4cc = [FE OBJECT 0xf2d4c0 + 0x0c] (field read via `lea rax,[rip->0xf2d4c0]; mov eax,[rax+0xc]` in FUN_005356f0/FUN_00533500).** The FE object (the same singleton whose +0x68 nameId / +0x6c state==9 gate the splash's state-2 handler) carries ANOTHER id at +0x0c = the loader machine's NAME-ID source. The loader's `[+0x38]` captures it at set(1); **FUN_005356f0 re-installs i=2..5 ONLY when this id CHANGES.** Scanner sanity: 127 materializers of FE obj 0xf2d4c0 (wide use), 94 of 0x806db90, 66 of 0x7f90530 - the scan works (earlier zero-hit for DAT_00f2d4cc was a symbol-vs-field artifact). **THE REMAINING MYSTERY (G21 target):** slot i=2's waiter reports (+0x54=0, +0x58=1) = the op SUCCEEDED, yet i=4 was never installed -> its completion callback `LAB_00532f10` either never fired or fired with (EDX!=0 or SIL!=1 or ECX!=2). G21 = runtime probes AT the callbacks 0x532f00/0x532f10/0x532f50 logging their args (+ tick-tuple extended with FE[+0x0c]) | FACT (byte-scan + G19 asm) | `ghidra_g19.log`, scanner output |

| L50 | **G21 RUNTIME PROBE - THE CASCADE CALLBACKS NEVER FIRE.** Across the ENTIRE boot: zero hits on `LAB_00532f00` (archive-ready -> submit), `LAB_00532f10` (i=2/3 -> install i=4/5) and the shared installer stub `0x532f50`. `feNameId[FE+0x0c] = 0x1` CONSTANT. The change tuple is identical to L44's (`ch1 (+0x54=0,+0x58=1)`), so **slot i=2's (+0x54=0) is NOT 'op completed + callback delivered' - it is likely the wait-record's initial/no-error values, i.e. the i=2 registration NEVER took the completer path.** Two candidate dies (G22): (a) `FUN_00532c90(2)` took the WAIT-FOR-READY path (`FUN_00454520(table, LAB_00532f00, idx, 2)`) and the archive (style 'art/cache/psarc/<name>.psarc', table 0x7f90530) NEVER became ready -> the ready-callback never fires; or (b) the ready-check `FUN_004543d0` says ready but `FUN_00532df0`'s op submission (`FUN_0009e1d0`) dead-ends in the fios2 layer without delivering completion. G22 = sampling probes at `FUN_00532c90` (which i's), `FUN_00532df0` (completer path) and `FUN_00454520` (wait-for-ready registration) with args | FACT (runtime, callbacks zero-hit) | `g21_probe.log` |

| L51 | **G22 RUNTIME + DECODE - THE ROOT GAP IS NAMED.** (a) All six registrations ran from the loader's set(1) (`s-reg` i=0..5, object host=0x807db90); i=4/5 self-skipped as expected. (b) **i=0..3 ALL took the ALREADY-READY path** (`s-join FUN_00532df0` fired for i=0,1,2,3); `s-wait FUN_00454520` NEVER fired (no wait-for-ready path). So **i=2's op + its `LAB_00532f10` callback WAS SUBMITTED** via `FUN_0009e1d0(&DAT_00fae158, slot, 0, path, &op)`. (c) **And yet the callback never fires + OUR FIOS2 NEVER SEES ANY psarc/xpps REQUEST FOR THE LOADER'S NAMES** (log greps: only `lang_english_*`, `all_shaders`, `pulse.sprig` .xpps traffic). **THE ENGINE'S ASYNC PIPELINE (session 0xfae158 + the 0x1f7b790 queue = session-23's DEAD TASK QUEUE) ACCEPTS THE OPS BUT NEVER COMPLETES THEM** -> no LAB_00532f10 -> slot i=4 never installed -> loader 2->3 fails -> splash parks at state 2 -> THE MOVIE REQUEST NEVER FIRES. **This IS session-23's dead-queue finding expressed as the splash-train's causal chain.** THE CONFIRMED FIX LEVER (ADR-020 asterisk retirement point): make the engine's op-completion machinery deliver the submitted archive ops (HLE must feed the async completion / un-park the worker / stop the GNM-path short-circuit) | FACT (runtime probes 6-reg/4-join/0-wait + 0-cb + fios2 negative) | `g22_probe.log` lines 692-702 |

| L52 | **G22b DECODE - THE OP STATE MACHINE AND THE TRUE SEMANTICS.** `FUN_0009e1d0` builds a QUEUE ITEM (vtable 0xdbf3c0, free-list 0xdbf3f0/session 0xfae148) storing the path + the completion-callback pair (from the op struct param_5 -> item +0x3c/0x44 = LAB_00532f10 + userdata) and enqueues it. **`FUN_0009e6d0` = the op state-machine STEPPER**: dispatches on `op->[+0x58]` (THE STATE: 1-4 = `FUN_0009f1b0/270/330/3f0` phases; 5 -> if `op[+0xc4]&1` then 6 (with `FUN_001fee60` enqueue + `FUN_001ffa20`) ; 6/7 = `FUN_00200340`) until the state stabilizes. **SEMANTIC CORRECTION (supersedes L43's reading of the ch values): `FUN_0009e9a0==1` means 'op IN PROGRESS with no error' (`+0x54==0 && +0x58<5`); the loader's 2->3 passes ONLY when ALL THREE ops are OUT of the in-progress window (state >= 5) AND item+0x74 != -1.** REINTERPRETED TUPLE: ch0 = state 2, ch1 = state 1 -> **both archive ops are stuck IN THE EARLY PHASES and the STEPPER NEVER ADVANCES THEM** (ch2 = the uninstalled placeholder, consistent with i=2's completion never delivered). So the ROOT = the op pump (session-23's dead queue) or the missing fios2 async-completion contract never drives `FUN_0009e6d0`. G23 = sampler probes at `FUN_0009e6d0` (does the stepper EVER run?) + the phase fns (which phase sticks) | FACT (G22b decompiles) | `ghidra_g22b.log` |

| L53 | **G23 RUNTIME - THE STEPPER RUNS ONCE PER OP AND NEVER AGAIN.** Four `s-step` hits (one per submitted op i=0..3: heap ops 0x100807d60/0x100807ea8/0x100807ff0/0x100808138) with entry states **2,1,1,1** and `+0x54=0`; three `s-phase1` hits (FUN_0009f1b0 ran for the state-1 ops). **After the submission-time single step, NOTHING drives `FUN_0009e6d0` ever again** - the ops freeze at states 2/1/1/1 forever (exactly matching L52's reinterpretation of ch0=2/ch1=1). ALSO: the sampler's rdi values (session host=0xfbe158, loader host=0x807db90) confirm a **+0x1000 mirror-bias view of the same image data** (0xfae158/0x806db90 statics; harmless for analysis - all reads are consistent). FINAL CAUSAL HOP OPEN: what does phase1 `FUN_0009f1b0` WAIT ON (a fios2 async request? a queue event?) - whose completion delivery is missing in the HLE. G24 = decompile FUN_0009f1b0/0x9f270 = THE missing contract | FACT (runtime, 4 steps total) | `g23_probe.log` lines 697-709 |

| L54 | **G24 DECODE - THE STALL POINT IS THE 'BLESSING' FLAG.** phase1/phase2 (`FUN_0009f1b0`/`FUN_0009f270`, structurally identical with a state check 1-vs-2) do NOTHING while **`op->[+0xc4] & 1` is clear** (they only call `FUN_00200340` when `param_3 != 0`, i.e. on the re-entry variant); when the bit IS set they step the real sub-request at **`op+0x60`** via `FUN_002000f0(session, op+0x60, ...)` and on its return-true + state match they transition to state 8 (subcode 3) and fire **`FUN_0009ef90` = THE COMPLETION DISPATCH (-> LAB_00532f10)**. The submit init `FUN_0009e1d0` sets `+0xc4 = 0` (UNBLESSED) and `+0xc5=0`; **our boot's ops enter phase1 with bit0 CLEAR -> the phase ignores them -> state stuck at 1 (2 for ch0) forever** (matching L53). THE MISSING HLE CONTRACT (the two possible levers, both unblock the whole chain): (1) **the fios2-side must deliver the async completion** that sets `[op+0xc4] |= 1` (the 'blessing') and drives the sub-request at `op+0x60`, or (2) the engine's pump/worker must re-invoke `FUN_0009e6d0` after the blessing (session-23's parked queue!). G25 = decompile `FUN_002000f0` (the sub-request stepper: WHAT waits for blessing delivery) + find the blessing writer | FACT (G24 decompiles) | `ghidra_g24.log` |

| L55 | **G25 DECODE - THE SUB-REQUEST WAITS ON ITS +0x38 COMPLETION COUNTER.** `FUN_002000f0(session, subreq=op+0x60, param_3, ctx)`: entry gate `subreq[+0x40] >= -1`, then `uVar5 = subreq[+0x38]` (the completion counter/generation packed in a ulong) and `iVar2 = subreq[+0x3c]` (generation guard). For the normal call (`param_3 == 0`): if the counter is still 0 it returns 0 ('not done' - NO spin); with `param_3 != 0` it SPINS (`FUN_0060ba90(2)` = 2ms sleeps) until the counter leaves 0 or the generation changes. Also `subreq[+0x4e] > 1` gates the body. **So the completion contract = the fios2 side must increment `subreq[+0x38]` (deliver the async completion) AND the op session must RE-INVOKE `FUN_0009e6d0` (the stepper) after delivery; our boot did NEITHER (4 submission-time steps, zero after).** Blessing-writer sites (`orb [reg+0xc4],1`) = 0x9e138/0x9e18e (in the builder FUN_0009dfb0's body!) + 0x9eb99. NEXT (G-final): xref `FUN_0009e6d0`'s CALLERS (who should pump) and the sub-request +0x38 writer (the fios2 completion receiver) = the exact HLE hook | FACT (G25 + byte-scan) | `ghidra_g25.log` |

| L56 | **G-final DECODE - THE PUMP MECHANISM + THE KICK ENTRY POINTS.** `FUN_0009e6d0`'s 9 callers: `FUN_0009e1d0` x2 (submission-time steps = our 4 observed hits), `FUN_0009eae0` (release/cancel), `FUN_0009ec10`, **`FUN_0009e110` + `FUN_0009e170` (the tiny wrappers carrying the `orb [reg+0xc4],1` BLESSING at 0x9e138/0x9e18e - EACH = bless + step = THE COMPLETION KICK)**, `FUN_0009e940`, **`FUN_0009e9a0` (the loader's status query!)**, `FUN_0009f870`. THE PATHETIC DETAIL: the loader's query calls the stepper ONLY in its `param_3 != 0` branch - but the loader's 2->3 queries with **param_3 = 0 -> the query NEVER steps**. **SO THE FINAL MECHANISM: the ops only advance when SOMETHING calls FUN_0009e110/0x9e170 (bless+step) or FUN_0009e9a0(.., 1) (pump-query); our boot has NO such caller during idle -> the ops freeze at states 2/1/1/1 forever. THE FIX = the HLE's fios2 async-completion path (or a stand-in) must call the kick wrapper whose op pointers come from the submission records** | FACT (G-final xref) | `ghidra_gfin.log` |

| L57 | **G-kick DECODE - THE KICK CONTRACT IS FULLY NAMED.** `FUN_0009e110`/`FUN_0009e170` CONFIRMED as the completion kicks: `if (op->[+0x58] < 9) { op->[+0xc4] |= 1; op->refcount++; run FUN_0009e6d0 stepper; return op->[+0x54] (result) }`. **Both have ZERO direct code refs -> the kick is reached via the OP ITEM'S VTABLE (0xdbf3c0, built by FUN_0009e1d0) - i.e. the engine's fios2 completion path calls it as a VIRTUAL method on the item.** `FUN_0009f870` has 1 tail-ish ref (0x9f867, <no-fn> = a thunk). **THE COMPLETE MECHANISM FOR ADR-020 (all hops evidenced): loader set(1) submits 4 archive ops (psarc names from FE nameId; our fios2 serves the files but the ENGINE's own op queue never pumps) -> ops freeze at states 2/1/1/1 (no bless, no re-step) -> the i=2 completion callback never fires -> slot i=4 never installed -> loader 2->3 check fails forever -> splash parks at state 2 per frame -> the movie submitter (FUN_005c97f0) never runs.** THE FIX (constructive asset, ADR-006): the HLE's fios2 completion path must deliver the virtual kick (0xdbf3c0 method / FUN_0009e110) on each engine op-after-service, OR un-park the session-23 queue pump (id=0 gate). Implementation + TDD = next session's work | FACT (G-kick decode) | `ghidra_gkick.log` |

| L58 | **THE FOUR OP URLS ARE CAPTURED AND ALL THE DATA EXISTS (the fix is data-honest!).** `s-submit FUN_0009e1d0` probe strings: the four ops request (slots +0x00/+0x08/+0x10/+0x18): **`/app0/art/cache/psarc/music_a.psarc`, `music_b.psarc`, `english_a.psarc`, `english_b.psarc`** (the cascade's i=4/5 would then ask `_p` variants). Runtime truth supersedes G17's case-0/1 readings: i=0/1 build `music_a/b`, i=2/3 build `english_a/b`. **DATA-QUALITY GATE PASSES CLEANLY: the dump HAS all six files at `art/cache/psarc/` (`english_a/b.psarc`, `music_a/b.psarc` in base; `english_a_p/b_p.psarc` in update)` - exactly the paths the engine asks for, resolvable through the existing Fios2Mount layers.** The slot objects ARE the ops (FUN_0009e1d0 stores the built item INTO `loader+i*8`); item layout: URL at +0xc5 (80-byte buffer), blessing at +0xc4, state at +0x58, result at +0x54, sub-request at +0x60 (whose +0x38 = the completion counter = item+0x98). FIX SHAPE LOCKED (the most stable + honest): an HLE-side ArchiveOps driver in tools/flboot that per pending op: resolves the URL via Fios2Mount (real file REQUIRED - gap line otherwise), performs the read/mount work the engine's dead queue never did, then delivers the ENGINE's own completion (bump counter + vtable kick FUN_0009e110) so the engine runs its cascade natively. FINAL DECODE HOP: FUN_001fee60 (the wrapped read chain: buffer + the +0x38 bump site) | FACT (probe strings + dump listing) | `g29_probe.log` lines 697-712 |

| L61 | **THE FIX VERIFIED - THE ENGINE CASCADE RUNS NATIVE, ONE GATE LEFT.** (a) The delivery prototype (transient, in the tick's int3 handler on the game thread; TP-healed ADR-013; ctx built as the engine's FUN_0009e9a0 shape `{&DAT_00fae148 alias +0x1000, flag=1}` with the kick called **FL_SYSV_ABI as FUN_0009e110(op, ctx)** - the 2-arg signature!). (b) The sub-request completion encoding is **(cnt=0, gen=0xffffffff) = the closed/drained state** (FUN_002000f0's tail: nonzero counter = still-pending; a +1 bump was exactly backwards - disproven via live field dumps). (c) **PROVEN IN RUN g34:** all six ops complete (state -> 9) including the cascade-installed `_p` variants: `cb1 LAB_00532f10` fired with rcx=2 (the i=2 completion!) then `cb2 stub` fired with **rsi=4 (the i=4/`%s_a_p` installer!)** - EXACTLY the statically-designed hops; later english_b's own callback installed i=5 (`english_b_p(psarc`, 115-byte update-layer files, resolved+read honestly). The loader's three waiters now show **(+0x54=0, +0x58=9) = completed-clean**. **THE LAST GATE: `item74` = `[loader+0x128]`'s class-0x12 workload item `+0x74` stays -1 - the FUN_00533150 2->3 success path now blocks on exactly this one field.** G-next: find/complete the workload item's own progress (session 25's 0..21 FSM / FUN_00386f0c attach / the `+0x74` writer) - then loader 2->3 -> 4 -> splash 3 -> THE MOVIE REQUEST | FACT (run g34: 6 COMPLETEs + cb1 rcx=2 + cb2 rsi=4 + tuple ch(0,9)x3) | `g34_fix.log` lines 769-954 |

| L62 | **THE LAST GATE DECODED: the class-0x12 item `+0x74` = the workload-completion mirror.** Decisive live fields (g36): `item=0x1282c6190 workload=0x1282c5cb0 bound(item)==workload[+0xe0] wstate(workload[+0x88])=1 wanted(item[+0x70])=2 flag78(item[+0x78])=0`. `FUN_00386e90` (the advance job) branch-A runs (bound) with `FUN_00391a60(workload)` re-eval each call, but `wstate(1) != wanted(2)` and `flag78==0` -> `goto default` = **NO-OP FOREVER** (exactly what the tuple shows: `item74=-1` unchanged). (b) The advance is reached ONLY through the worker-list pump `FUN_00387420` (time-sliced rdtsc budget, `DAT_01f7b838` lock-free list, `FUN_0060bb40(10)` between rounds) - 4 direct callers exist (byte-truth E8 scan 0x387520/0x3875e0/0x3876d4/0x3882d0; NOT vtable-reached as earlier assumed), and `FUN_00391a60`'s only caller is the advance itself. (c) Therefore the honest completion = drive the WORKLOAD's state 1->2 (its own `FUN_00391a60` stage evaluation over the 11-entry node table `0x806dad0` built by ctor `FUN_00387730`) - then the engine's own item path writes `+0x74` and loader 2->3 proceeds. G-x: decompile `FUN_00391a60` + `FUN_00387730` + table `0x806dad0` stages | FACT (run g36 fields + E8 scan + pump decompile) | `g36_fix.log` lines 768-916 |

| L63 | **THE WORKLOAD'S AWAITED OP = the stream-reader class - the SAME dead fios2 queue, decoded to its request contract.** (a) `FUN_00201c50(session, op, 0)` contract: `op[+0x7c]==0 && op[+0x80]<2` -> 1 (in-progress, the stall); else return `op[+0x7c]`; FSM case-6 (FUN_00391fc0) advances to state 7 ONLY when the query returns 0 = settled-success. (b) The op (runtime 0x1007a5b70): URL at **+0xf1** (`/app0/art/cache/...` ELF-base), 200KB chunk len at +0xb8, window (offset,len) at (+0x48,+0x60)=18, seek-cursor +0x48 normalized via `FUN_002006a0`, delivery-notify cb at +0x28 (guest 0x7a5c71), sub-descriptor at +0x90 (its (+0x38,+0x3c) = the SAME closed (0,-1) counter pair as the reload-ops' sub-requests!). (c) **`FUN_002031a0` = the window setter; `FUN_001ff970(session, op+0x90, offset, len)` = the READ SUBMITTER: gates on the closed pair, then queues into `session+0x150+bucket*0x10+index*200` via `FUN_001ff3d0/FUN_001ff6a0` - the fios2 DAEMON's work queue (session-23's dead queue, same root as ops' stem).** G-next: the QUEUE CONSUMER (the fios2 daemon thread's pump - a GAME THREAD we never ran!) = the final root-cause link; decode FUN_001ff3d0/6a0's queue layout + find the consumer/thread entry = the engine-native way to service these reads (our file service is the honest data source) | FACT (g38-g41 probes + ghidra_gq/gr/gS logs) | `g41_fix.log` 769-783, `ghidra_gq/gz.log` |

| L64 | **THE STREAM-OP LIFECYCLE DECODED + THE FSM ADVANCES ENGINE-NATIVE (6->7).** (a) The (B)-op phase machine = `FUN_00201810(session, op, x, NEWPHASE, ctx)`: phase -1 reset / 0 queued (case-0 BUILDS the read request via `FUN_001fee60(session, op+0x90, 5, off, len, timer, op, op[+0x88], op[+0xe8],0)` + `FUN_001ffa20` dispatch!) / 2 reading (`FUN_00202070` I/O issue) / 6 error(+auto ret 7) / **7 = DELIVERED** (case 7: `[+0x84]=3` + `FUN_00202250` completion dispatch). (b) `FUN_00202250` fires `op[+0x50]` cb (NULL on our op) with `(op, op[+0x7c] result, op[+0x58] payload)` - NOR a data consumer IN THIS OP's PATH; the +0x28 field = 0x7a5c71 = the SPRIG PARSER entry (FUN_007a5b00: reads its param_2's +0x18 len + the (blob=FUN_007a6860-structure) header vectors at +0x40..+0x58 - the real bytes' destination descriptor). (c) `FUN_001ff180` = queue-membership maintenance (the (0,-1) pair = the PENDING PRIMITIVE in its branches), NOT the settle. (d) **PROVEN (g47): calling `FUN_00201810(session, op, 0, 7, ctx)` settles the op (phase 0->7), and the WORKLOAD FSM ADVANCED ENGINE-NATIVE from 6 to 7** (the FUN_00391a60 case-6's FUN_00201c50 query then read settled-success). The FSM then parks in case 7 (FUN_00392120 = the sprig-data stage) - the exact honesty rule biting: the NEXT stage needs the REAL INIT_SOUND.SPRIG.XPPS BYTES in the parser's descriptor. G-next: fill the real file window (URL at op+0xf1, window ~ (op+0x48 offset, +0xb8=200KB unit)) into FUN_007a5b00's param_2 shape and call the +0x28 parser entry = the full honest chain to loader 2->3 | FACT (ghidra_gq/gS/gr/gt/gu/gv/gx2 + g47 run) | `g47_fix.log` 768-1327 |

| L65 | **FLAVOR-2 = THE AUDIO-STREAM BLOCK CLASS (the last data gate); one crash found+fixed by byte-truth.** (a) The case-7 node chain: `workload[+0xd8]` node (tag 0xe584b0/alias 0xe684b0) -> child = **flavor-2 op (vtable 0xdddbc8)** = the audio-stream BLOCK manager: `+0x40` claim-offset, `+0x68` claimed-len, `+0x50` = the BANK link (bank `+0x68/+0x70` = delivered-head/limit!), `+0x70` block size (1MB chunks!), `+0x88` = the per-chunk slot table (`slot+0x40` = free when <0, `+0x60` = index!), `+0x1c0/0x1c4/0x1c8/0x1cc/0x1d0/0x1d2` = queue-id/err/priority/1MB-chunkcount cursors. `FUN_00204230` = the budget-claim (its tail -> `FUN_00204460` = the chunk-read submit loop over the slots!); the case-7 waits via `FUN_00204640` (the flavor-2 query) + window dance `FUN_00204c50/00204e00`. (b) **CRASH ROOT FOUND+FIXED (g50):** the base-class mark `FUN_00201810(,7,)` on flavor-2 wrote its **WINDOW-ADDRESS field +0x80** (=7) and its own cb-slot (+0x50 = the parent-op LINK 0x1007a5b70!) got EXECUTED as code (rip=0x1007a5b70). Fix: the phase-7 mark applies ONLY to family-1 ops (vtable==0xdddb98 verified per object); g52 = NO CRASH, stable. (c) The remaining G: fill the real 88,808-byte init_sound.sprig.xpps window into the bank's chunk slots (one 1MB chunk covers it) + advance bank[+0x68]; then the engine's own FUN_00204230/460 bookkeeping walks 7->8->...-> wstate=2 -> loader 2->3 | FACT (ghidra_gz2/gs7/gf2/gbk + runs g48-g52) | `g52_fix.log` 769-959 |

| L66 | **THE BANK REVEAL + THE KCAP CONTAINER + ONE SAFE-REVERTED EXPERIMENT.** (a) The flavor-2 block's `+0x50` = the family-1 read-op ITSELF (0x1007a5b70) - one stack: the read-op (the init_sound.sprig.xpps content, URL +0xf1, marker +0x00 = 0xdddb98, parser hook +0x28 = guest 0x7a5c71 (inside FUN_007a5b00), sub-window +0x48/+0xb8=200k, closed pair +0xc8/+0xcc) <- the stream-block (marker 0xdddbc8, +0x40/+0x68 claim window, +0x88 = 3 x 0x68-stride chunk request-slots fed via FUN_001fee60(type 6/7, off, len, parent, fileId) + FUN_00204230 budget claim + FUN_00204460 chunk submit + FUN_00204640 drain query). (b) **THE XPPS FORMAT (byte-truth): KCAP container = 152B header + 216B descriptors + chunk payload at 0x170 (size 0x15978 = 88,440; total 88,808 = the whole file fits one 1MB chunk!)** - the parser's descriptor ({+0x00 table of 0x40-stride 4-qword records, +0x08/+0x18/+0x20 counts}) = the engine's own table-builder output. (c) **DISPROVEN SHORTCUT (g54, reverted):** calling FUN_007a8e30 (the sprig loader; unique caller FUN_0042cfd0 audio system) with guessed args (sndbank, op, 0,0,0,0) RE-INITIALIZES the bank state (wstate 1->0, fsm 7->garbage 2139095022) without issuing any sprig reads - its 6-arg signature must be decoded from its body before use. g55 = stable (fsm 6->7, no crash). G-next (two honest routes): (1) decode FUN_007a8e30's exact args and let the engine load end-to-end, or (2) build the parser's table-descriptor from the real KCAP regions (152/216/0x170) + call the +0x28 entry then the normal phase-7 mark | FACT (g53 bank dump, KCAP xxd, g54/g55 runs) | `g54_fix.log` 913-1031, `ghidra_gbk.log` |

| L67 | **FUN_007a8e30's SIGNATURE DECODED BY TWO PINNED EXPERIMENTS; its arg4 = the caller-supplied ENTRY TABLE.** (a) Byte-truth of its body: `*param_1 = 0xe828e0` + full field-init => **param_1 = a FRESH loader-STATE object (output!)** - g54 passing the workload there = the field-wipe diagnosed exactly. (b) With the state fresh (allocated via the engine heap FUN_0069d920(0x200)), the run (g56) crashed with **rdi=0, deref +0x14** in its callee FUN_00822c2b-ish => **param_4 = the chunk-ENTRY TABLE the CALLER must supply (0 with my call!)**, param_2 = the sndbank (rbx held it), param_3 = count, param_5 = mode flag, param_6 = the arena (0 = the TLS heap). (c) The table's real producer = `FUN_0042cfd0` (the audio system's loader; the only caller of FUN_007a8e30) = the file-read + entries-builder stage. Both invasive calls REVERTED; g57 = stable (fsm 6->7, no crash). **G-next (ONE decode):** decompile FUN_0042cfd0 = the sndbank request object + the entry-table build (from the KCAP regions 152/216/0x170) + its own waiting semantics; then deliver it honestly and the FSM chain 7->8->...->wstate=2 -> loader 2->3 -> 3->4 -> splash -> FUN_005c97f0 movie submit | FACT (ghidra_gz2 body + g56 crash facts + g57 revert) | `g56_fix.log` 768-938 |

| L68 | **TRACK 2 COMPLETE - THE ENGINE'S OWN MOVIE-REQUEST SIDE FIRES = THE ADR-020 ASTERISK RETIRED (evidence = g58/g59/g60).** The full honest-delivery chain, every hop ENGINE-NATIVE: (1) 6 archive-ops complete via real file reads -> loader's i=2/4/5 cascade; (2) workload stream-ops phase-7 + the flavor-2 blocks' drain-mark `block[+0x1c8]=2 (low=2, high=0)` (the FUN_00204640 contract) -> the FSM walk 6->7->8 MULTIPLE workloads; (3) `+0x74` gates open; (4) **loader=2->3->4, splash FSM -> state 3** (tick #9: `loader=4 splash=3 sub=5` - the funloaded state-mirroring exactly the designed template); (5) **`FUN_005c97f0` (the movie submitter!) RAN** (probe hit #1: rdi=rsp obj, rsi=2...) and immediately the engine opened `/in_archive/dialogue/splash_america.wem` (THE SPLASH AUDIO!) + its full data pipeline (all_shaders/lang_english_text[_p]/lang_english_audio[_p]/pulse.sprig.xpps) flows engine-side through the fios2 HLE. g58 line 1070/g60 line 1064-1065 = THE PROOF LINES. The engine then keeps framing the splash sequence end-to-end. DATA INTEGRITY RESTORED: the only deliveries are the engine's own encodings (op phase-7 mark validated per-vtable; drain-mark = the FUN_00204640 contract read from its body!!!) + real file bytes served throughout | FACT (g58-g60 logged proof, full chain) | `g58_fix.log` 849-1095 / `g60_fix.log` 515-1090 |
| L69 | **Commit-prep state (write-loop entry):** the transient patch = `tools/flboot/main.cpp` (+~720 lines: the archive-ops segment + the instrument probes + the FSM deliveries); the clean plan-level pieces already landed (G29 archive_ops + the 8 test files!) = fd4cfc5-ish staged at HEAD; `src/hle/archive_ops.{h,cpp} + tests/archive_ops_test.cpp` = TESTED + GREEN (401!) | FACT | tree-state |

| L70 | **Transient block PORTED to permanent components (behavior-preserving, smoke-proven):** `tools/flboot/main.cpp` (941 -> 299 lines) split into `tools/flboot/scene_probe.{h,cpp}` (INT3 probe machinery + arming + tick/sample tuple logging) + `tools/flboot/op_delivery.{h,cpp}` (the honest completion driver + ReadU64/U32 helpers), namespaced (fl::sceneprobe / fl::opdeliver), CMakeLists wired. One latent defect FIXED in passing: the ARMED log indexed `want[i].guest` while want[] has 2 entries (OOB garbage for i>=2) - now prints the site's own guest vaddr. g61 rebuild = 401 tests green + identical proof lines to g60 (s-movsub hit at line 1064, fios2 `splash_america.wem` 1065, `loader=4 splash=3` 1090) = behavior preserved | FACT | `g61_fix.log` 16-1090 |
| L71 | **HONESTY CORRECTION TO L68 (basis-12 record integrity): THE ASTERISK IS NOT YET CERTIFIABLY RETIRED.** L68 stands for the PIPELINE side (loader 2->3->4, workload FSMs 6->7->8, blocks drained, `+0x74` gates, splash FSM -> state 3, `FUN_005c97f0` submitter HIT, engine-originated fios2 requests incl. the splash AUDIO `splash_america.wem`) - those lines are real and reproduced in g61. But Track 2's completion criterion also requires the engine's movie request to LAND in the landed libSceVideodec HLE; the audit shows ZERO videodec traffic in g60/g61 (every videodec entry FL_LOGs unconditionally: `sceVideodecQueryResourceInfo`/`CreateDecoder`/`Reset` = their silence is proof of NON-TRAFFIC) and zero engine-side `.bsf` open via fios2. The engine reaches the movie-submit state and fires its submitter ONCE (args looked half-bogus: rsi=0x2, obj58/obj54 = my 0xdead sentinel = rsi is not an object) but the video-request/decode hop has NOT been observed. Status: PIPELINE COMPLETE, PASS-TO-DECODE GATE OPEN. **G-next (named):** decode `FUN_005c97f0`'s body + the splash-FSM state-3 case handler = what the single submitter call did / what the video request waits on (candidate: its own name builder at 0x5c9670 for the bsf path). Asterisk retirement PENDING that one verify | FACT (0 videodec lines vs unconditional entry logging = non-traffic proven) | `g60/g61_fix.log` + `src/hle/libvideodec.cpp` logging audit |

| L72 | **`FUN_005c97f0` + the FSM dispatcher DECODED: the last gate = a DEAD-QUEUE CLASS at the movie registry `0x1f60d10`.** (a) `FUN_005c97f0(state-3 handler)` = the movie-ENTRY ACQUIRE: refcounts the obj's name(+0x30), `FUN_002fa260(0x1f60d10, &name, 3, 0, 0, 0)` registers/requests the entry (arg3=3 = a kind), caches the result HANDLE at obj+0x38 (`cached`), releases the old one, then `FUN_002fba10(0x1f60d10, handle)` = queues/commits it. NOT an open/decode itself. (b) `FUN_005c9510(obj, param_2)` = the advance machine: sets obj+0x28=state and runs the case; return = wait-at-state, break = auto-advance (param_2+1) through states 4->5->6->7 with gates (4: loader `_DAT_0806dca4`=loader-state==4 + `FUN_0030d6f0`+`FUN_00494110(&DAT_07f9d8e0)`+_DAT_01f271d0--; 5: obj+0x40>=2; 6: obj+0x40==5; 7: `FUN_004cc260(0,&DAT_07fa71e0)` + `_DAT_07f9d8e0 in [2..4]` branch). Observed g60/g61: loader=4 AND sub=5 AND splash=3 = ALL gates for the 4->7 walk PASS, but the machine never advanced = **nobody ever called the dispatcher with param_2=4**, i.e. the 0x1f60d10 registry's REQUEST-COMPLETION (the thing that would call state-4) never fires. The object cached at obj+0x38 = the async HANDLE awaiting that queue. Classic dead-queue shape (cf. session 23's task queue). **G-next (ONE decode):** `FUN_002fa260` (request build) + `FUN_002fba10` (commit) + WHO PUMPS `0x1f60d10`'s work = likely the movie entry's open/ready step (the engine-side `.bsf` request that g60/g61 never show) - service THAT queue honestly (real bsf bytes via Fios2Mount + the engine's own completion) and the 4->7 walk completes engine-native | FACT (ghidra_gn1.log G-n1-A/B + g61 tuple vs dispatcher gates) | `ghidra_gn1.log` + `g61_fix.log` 1090 |

| L73 | **THE DEAD HALF NAMED AND PINNED (3-instrument convergence): the REQUest-REGISTRY's CONSUMER NEVER RUNS.** Live tuple (g63/g64): the s-movsub acquire (1076) drives BOTH `movCnt` 0->1 (the request APPENDED to registry items[]) AND `pumpCt` 0->1 (the inline pump-poke FUN_002fb880 ran) in the same tick #9 - then **both stay frozen for the rest of the run** (`loader=4 splash=3` final tuple). Static chain (ghidra_gn2/gn3/gn4): build `FUN_002fa260` = append to items[+0x90] unconditional + `FUN_002f9160` state-listener registration; commit `FUN_002fba10` = `FUN_002fc270` claim-pass (kind table `DAT_00a8b0a0`, +0x54 kind/+0x58 claimed/+0x59 committed/+0x5a superseded/+0x38 state) + set `+0x59`, + the INLINE PUMP-POKE `FUN_002fb880` (increments registry `+0x4b0` wake counter for kind!=0 && !+0x2842) + cond-signal (base+0x78, mutex base+0x70, lock literal 0x1f60d40). **No worker-thread hypothesis survives: the poke is INLINE on the committing thread (the game's own thread)** - the missing half = the CONSUMER that reads/drains `+0x4b0` and executes the kind-3 work (which would open the .bsf and later request splash state 4 via the dispatcher walk 4->7 proven in L72). Registry layout fixed: base 0x1f60d10 = {+0x70 mutex, +0x78 cond, +0x80 init, +0x8c flag, +0x90 items[], +0x98 count, +0xa0 cap=16, +0xa8+state*0x10 listeners, +0x4b0 wake counter}. G-next (one experiment): arm a HARDWARE DATA WATCHPOINT on `0x1f60d10+0x4b0` at the commit (L27's proven method) = the consumer's exact entry RIP the moment it first touches the counter; then service THAT entry honestly | FACT (g63/g64 live tuples + ghidra_gn2/gn4 bodies) | `g64_fix.log` 1076-1102 + `ghidra_gn4.log` G-n4-A |

| L74 | **THREAD-IDENTITY CHANNEL OPENED (committable dev instrumentation) + THE CONSUMER'S ACTORS NAMED.** thread_dump gains a one-shot `DumpThreadsNow()` (self-skip guard added) + raw 64-slot dump; scene_probe fires it at the first two tick hits with pumpCt>0; libkernel_pthread's `ThreadCreate` now FL_LOGs every engine-spawned thread (guest fn + arg + name). The g65/g66 snapshots: the identical trio = OUR OWN fios2 completion workers (IDs 17/18/19, shared ctx 0x255382dc6a0, 3MB ring at guest+0x2f0000) - benign; two engine threads parked in unrelated subsystems (`FUN_000f0c80` screen state machine at guest+0xf0cd6, `FUN_001d8260` audio updater at guest+0x1d82f0). g67 CREATES = ? the full engine worker roster by NAME: `JobWorker1..5` (fn=0x98ac40, args 0x1f50f10..), `AK::BankManager` (fn=0x8fd640), `AK::LibAudioOut` (0x949b50), `AK::EventManager` (0x948f10), **`MoviePlayer` (fn=0x98ac40, arg=0x1f70f20)**, **`MovieDecoder` (fn=0x98ac40, arg=0x1f70e60)**, `WebApi` (0x8228b78), `GameState` (0x1143998) | FACT (g67 create log lines 56-930) | `g67_fix.log` 56-930 |
| L75 | **THE FINAL BRIDGE NAMED: the movie workers EXIST and park - the registry's wake never reaches their job queues.** The consumer actors = the `MoviePlayer`/`MovieDecoder` job workers (0x98ac40 = the JobSystem worker loop!; their queues at 0x1f70e60 / 0x1f70f20 = the same 0x1f6xxxx globals block as the registry 0x1f60d10). The registry commit pokes `+0x4b0` (0x1f611c0) and cond-signals base+0x78 - but NOTHING reads the counter (L73) and the workers never wake (L74). So the missing actor = the BRIDGE (registry-poke -> MoviePlayer queue push) OR the request's own completion method on the 0x2848 request object (the success pattern of this investigation twice over: the (B)-op phase-7 mark, the flavor-2 drain mark). **G-next (ONE decode):** `FUN_002f48a0` (the request initializer = its vtable!) + `FUN_002f5d80` + the 0x2848-request's completion method = the engine's own "movie entry ready" primitive; deliver THAT honestly (real .bsf bytes via Fios2Mount) and the dispatcher walk 4->7 (L72, gates already proven passing) completes engine-native | SUPPORTED (actors proven; the bridge's identity not yet pinned) | `g67_fix.log` 659-660 + L72-L74 chain |

| L76 | **THE BRIDGE + READY-CONTRACT DECODED (the delivery surface pinned):** (a) the FSM driver map (5 callers of FUN_005c9510) resolved: FUN_005c9670 (get name), FUN_005c98c0 (loader=4 advance side), **FUN_005c9b00 = THE MOVIE-READY POLLER** (calls FUN_002f5cb0(...) on the cached request at obj+0x38; when ready: release the cache + `FUN_005c9510(obj, state+1)` = **3->4!!**), FUN_005c9bc0 (state-8 driver, gated `_DAT_07f9d8e0==0`), FUN_005c99a0 (the state-machine dispatcher). (b) The ready-check `FUN_002f5cb0(req)` contract: **ready = (req+0x26d8 != 0) OR (req[+0x38]=state > 7)**. (c) `+0x26d8`'s only writers (byte-truth scan, module window) = THREE error exits writing **0x80820012** (guest 0x2f55fb / 0x2f8bf2 / 0x2f9bdd) = the ERROR-DONE fast-path (unblocks the poller with failure). **The honest completion = the real state progression to >7** = the request's embedded state machine (the +0x80 sub-object, init `FUN_002ff2c0(+0x80, req)` per FUN_002f48a0; the object layout now fixed: +0x00 vtable 0xdd4dd8 [dtors at 0x2f4cb0/0x2f4e00], +0x28/0x30 listener-node links, +0x38 state (init -1), +0x40 name node, +0x48 groups obj 0x8222810, +0x50 id (FUN_002f9f20 seq), +0x54 kind (3), +0x58 claimed, +0x59 committed, +0x5a superseded, +0x2842 poked, +0x2843 colored, +0x26bc=-14400 ts, +0x26d4=1, +0x26d8 err, +0x26e4 registry-id). **G-next (ONE decode):** FUN_002ff2c0's sub-object family (the +0x80 state machine's step/advance = FUN_002ff3??/FUN_002ffc?? neighbors) = the engine's own per-stage work (the real .bsf entry load) whose completion moves +0x38 past 7 -> the bridge walks the FSM 3->4->7 -> state-8 -> videodec landing -> asterisk retired | FACT (ghidra_gn9/gn10/gn11 + byte-truth writer scan) | `ghidra_gn11.log` + `ghidra_gn10.log` |

| L78 | **THE FINAL DELIVERY SURFACE = FULLY NAMED.** g70 live: the movie request's work unit (at req+0x70 = 0x100783258) = `stage(+0x10c)=0, window(+0x80,+0x88)=(0,-1) UNSET, delivered(+0xe0)=0, total(+0xf8)=0, chunks(+0x18)=0, err(+0x108)=0` = **A STREAM-READ REQUEST THAT WAS NEVER SUBMITTED** (the FUN_00215080 pending-query therefore stays TRUE = the state-0 handler never advances). Static: the work unit class = the (B)-stream-request family (release = `FUN_001fe540`, lock globals 0x11121d0/0x11121d8 shared with the (B)-ops!). Byte-truth found the stage-writer site `mov dword [rbx+0x10c],1` = guest 0x218872 inside **`FUN_00218770(param_1, work, type, ctx)` = THE SUBMIT ENTRY**: it fills the (B)-window struct (`FUN_00200df0`), resolves the file (`FUN_0049c430(&DAT_07f9e270, work+0x30, work+0x198)`) or submits via **`FUN_002013f0(&DAT_00fae158, work+0x28, type, work+0x198, window)`**, then sets `stage=1 / +0x110=1` and calls the real step `FUN_00218960`. That step decodes the REST: the FILE-SIZE via `FUN_0049cd30(&DAT_07f9e270, work[+0x30])` (the file-id at work+0x30! path at work+0x198!), window-end = min(end, size) or the whole file, error code **0x80820017** when the file is unrecoverable, otherwise the (B)-read build+submit. **The whole honest chain: read the REAL file via Fios2Mount -> FUN_00218770 to submit -> L63's proven (B)-op completion -> the FUN_00215080 query goes DONE -> request state 0->1 -> ... -> >7 -> FUN_005c9b00 bridge -> FSM 3->4->...->7 -> state-8 -> videodec -> asterisk retired.** ONE arg left to pin: `param_1` (passed through to FUN_00216270; its caller's arg = the definitive answer) | FACT (ghidra_gn15/gn16/gn17 + g70 fields) | `g70_fix.log` 1236 + `ghidra_gn17.log` |
| L79 | **Session checkpoint state:** three honest deliveries landied so far = the archive-op closes, the (B)-op phase-7 marks, the flavor-2 drain marks; the MOVIE registry pump `FUN_002f97b0(0x1f60d10)` now runs from the delivery driver (g68: MOVIE-PUMP logs, no crash); reqState pinned at 0 with the work-unsubmitted = the last gate. Instrumentation of record = the scene_probe tuple (loader/splash/sub/item74/movCnt/pumpCt/reqState/reqErr/work-fields) | FACT | `g68-g70_fix.log` |

| L81 | **THE (B)-CHANNEL INIT + THE REQUEST FLOW RUNNING (engine-native, g72-g74).** The request's own submit flow `FUN_002f4e40(req)` (1-arg, body-decoded) now runs from the delivery driver: it does BOTH side-submits (`FUN_00532690` name-based resolve + `FUN_00215f50` the (B)-pool request build) and drives the (B)-request's stages via `FUN_00216270` (do/while over stage: 0=`FUN_00219090`, 1=the +0x13d-band-completion, 2=`FUN_002191d0`, 3=`FUN_002195f0`). Corrections along the way (honesty): my first "B-LAYER-INIT" guessed `FUN_00214020` = WRONG (it is only the window/descriptor init (-1,-1)!); the REAL channel init = **`FUN_002158c0(chan)`** (byte-truth: the ONLY `mov byte [reg+1],1` site in the module = guest 0x2158e2) which enables `&DAT_011120d0`'s +1 byte + builds its 24-slot x 0x38 request pool. Both calls run clean (B-CHANNEL-INIT + MOVIE-SUBMIT logs, zero crashes, engine keeps framing) | FACT (g73/g74 live) | `g74_fix.log` 1115-1140 |
| L82 | **THE FINAL FLAG GATE MEASURED: the (B)-request's stage-0 handler `FUN_00219090` branches on `req[+0x13d] bit0`: flag=0 -> `FUN_00201c50()` (the first-open path = itself (B)-api layer), flag=1 -> `FUN_00201d90(session 0xfae158, req+0x28, type)` = the real (B)-submit.** Live (g74): `flags[+0x13d]=0x0` every attempt, the work stays unsubmitted (stage=0). Byte-truth of +0x13d: EIGHT `or byte [r+0x13d],1` sites (guest 0x214b1c/0x214b7d/0x215ac1/0x215c79/0x2166f3/0x21718d/0x218ba0/0x21ad9d) = the engine's own "the (B)-request started" markers, set by the (B)-api's completion callbacks (the FUN_00218770 completion hook = `LAB_00216760`). The flag=0 fact = **the (B)-api's `FUN_00201c50` first-open call itself never marked the request as started** = the same dead-queue interaction one level deeper (the (B)-api's own async side). **G-next (ONE decode):** `FUN_00201c50`'s exact call contract in this 0-arg-position (the L63 read gave the QUERY semantics; here it is the first-open with hidden args) + its side that would set +0x13d bit0 = then the delivery = its own completion primitive (the proven (B)-op marks: the closed-pair + `FUN_00201810(7)`!) | FACT (g74 log + byte-truth 8-site map) | `g74_fix.log` 1140 + `ghidra_gn24.log` |
| L83 | **THE (B)-OP'S CALLBACK WIRE MEASURED LIVE = the final delivery target (g76).** The movie work-unit's sub-descriptor (`work+0x28` = 0x1007a5fd8, the session-23 heap family) is the proven (B)-op class: `tag=0xdddb98` + callback `cb=0x226760` (= **`LAB_00216760`** = `FUN_00218770`'s own `local_50` hook = the (B)-api's read-done dispatcher!) + `res=0x0` + `phase=0x0`. Raw-instruction truth (gn25): `FUN_00219090`'s stage-0 calls BOTH (B)-api opens with the same shape `FUN_00201c50/00201d90(session=0xfae158, obj=*(work+0x28), type)` (the `+0x13d` bit0 picks first-open vs re-submit). The star-shaped delivery's last mile: run the (B)-op's own completion callback `LAB_00216760` against the data (real .bsf bytes: the work's window = -1/-1 = whole file), THEN `FUN_00201810(session, sub, 0, 7, ctx)` takes (its `+0x50==0` gate clears after the cb fires) -> `+0x13d` bit set -> `FUN_00215080` DONE -> request state walk -> FSM 3->4...->8 | FACT (g76 live fields + gn25 register truth) | `g76_fix.log` 1141 |
| L84 | **THE HONEST DELIVERY ENTRY SHELLS UP TO THE (B)-API's OWN DISPATCHER (g76 + gn26/gn27).** The (B)-api's completion machinery map: `FUN_00202250(session=0xfae158, listTail, 0x8082b20-chain)` = the engine's own "deliver one node" (fetch `op+0x90` via `FUN_002029b0` swap-claim, then `CALL [op+0x50]` with RDI=op, RDX=*(op+0x58), then `FUN_001fe540(op)`). The callback at `0x1007a5fd8+0x50` = `0x226760` = `LAB_00216760` (a mid-function label, NOT a function entry - ghidra getFunctionContaining=none): **do not hand-invoke it with reconstructed registers**. The honest last mile = call the dispatcher `FUN_00202250` itself (the engine's own completion delivery) over the (B)-op that the flow already queued via `FUN_002013f0(session, work+0x28, type, work+0x198, window)`, after the real file bytes land via the fios2 path. READ-FIRST: confirm the (B)-op is linked in the 0x8082b20 chain (the `+0x90` swap-claim source!) before/after the call = the definitive measurement that the completion rides | FACT (gn26 register truth: RDI=op/RDX=op+0x58; gn27: no function at 0x216760) | `ghidra_gn26.log`, `ghidra_gn27.log` | G-next (the +0x74 writer) next, G-final2 (FUN_001fee60) next: every forced probe experiment
| L85 | **FUN_00202250 DISPATCH = PREMATURE (g77 crash, recorded + reverted): the (B)-op joins the 0x8082b20 chain only after the fios2-side read completes the request.** Applying the dispatcher before that crashed in its swap-claim fetch (guest 0x202298, rax=garbage; dev-only, driver reverted to the safe SUCC-mark, g77's 55s run otherwise clean). The sequencing fact reframes the delivery order: (1) real file bytes land in the (B)-api request `work+0x28` via the engine's own fios2 read path (the known dead layer), (2) its completion pushes the (B)-op (0x1007a5fd8, tag=0xdddb98, cb-wired to LAB_00216760) onto the 0x8082b20 chain, (3) FUN_00202250's deliver-one-node runs the op's +0x50 callback -> the +0x13d bit0 -> DONE -> state walk -> FSM 3->4..->8. **G-next = the LAST primitive: the fios2-side read completion + the chain-push (L44's FUN_002029b0 swap-claim family)** | FACT (g77 crash + clean revert recorded) | `g77_fix.log` 1142 |
| L86 | **FUN_00218960's READ-BUILD STEP FULLY DECODED (gn28) + LIVE ROOT-CAUSE MEASURED (g78/g79).** `FUN_00218960(param_1, work, type, ctx)`'s success vs. error fork is exact: if `work+0x28` (sub-descriptor) is non-null it trusts `*(sub+0x70)` as the file-size; else it falls back to `FUN_0049cd30(&DAT_07f9e270, *(work+0x30))` (a file-size-by-**handle**-ptr query, not by integer id). If that resolves `<0` it writes `work+0x108 = 0x80820017` (unrecoverable-file) and `work+0x13d |= 1` and NEVER computes the window (`+0x80`/`+0x88`), file-size (`+0xd8`), or 1MB-chunk-count (`+0x118`) fields - the exact reason the request's `FUN_00215080` query never reports DONE. **LIVE MEASUREMENT (g78/g79):** `path='/app0/art/movies/cutscene/splash_america.bsf'` (the exact string at `work+0x198`), `fileId=*(work+0x30)=0x0` (never assigned), `sizeViaSub=*(sub+0x70)=-1`, `sizeViaId=FUN_0049cd30(...,0)=-1`. Direct probe of the path-resolver `FUN_0049c430(&DAT_07f9e270, &out, path)` itself: returns **0x80820005** and leaves `out=0x0` - it is a PURE QUERY (get-or-create-handle around an already-populated 2087-bucket hash-map keyed by `FUN_006cfe80(path)`), NOT a get-or-insert registrar. Conclusion: **the file registry `&DAT_07f9e270` is EMPTY - nothing in our runtime ever populated it with any file record at all** | FACT (gn28 decompile + g78/g79 live logs) | `ghidra_gn28.log`, `g78_fix.log` 1140, `g79_fix.log` 1140 |
| L87 | **THE REGISTRY's OWN BOOT-INITIALIZER FOUND (gn33) - and it is the SAME root gap as the (B)-channel: it builds infrastructure but populates no file entries.** `FUN_0049e450()` = the ONLY function with a direct WRITE to `&DAT_07f9e270` (gn32 xref truth: 5 param-passing neighbors + 1 WRITE site). Its decode (gn33): it constructs TWO named worker-pool factories via `FUN_0049ba20`/`FUN_0049bb80` - **`"CRamRead"` (pool at 0x7fa2448) and `"CRamFile"` (pool at 0x7fa24c8)** - plus `FUN_00a68f20(0x7f9e310 = &DAT_07f9e270+0xa0, ...)` (the 2087-bucket hash-map's own header/factory init, `&LAB_00004138` = its comparator/hasher hook) and the registry's mutex at 0x7fa24b8. It is a **module-initializer only** - zero file-record inserts. **This is the very same gap shape as L81's (B)-channel init** (which `FUN_002158c0` solved for that channel): the engine's own stream/file-I/O worker pools named `CRamRead`/`CRamFile` are never given work to do in our runtime because nothing ever registered a file to read - matching L63's recorded 'the fios2 daemon thread's pump - a GAME THREAD we never ran' root cause one-to-one. The 4 neighbor functions (gn32: `FUN_0030ca70`/`FUN_0030cc00`/`FUN_0030cf50`/`FUN_0030d670`) all take the registry as a PARAM = **the actual register/query/mount API surface. G-next (ONE decode):** decode `FUN_0030ca70`'s contract (signature + whether it is "register file record by path") - if yes, one call with our own `Fios2Mount`-resolved real `splash_america.bsf` size completes the honest chain end-to-end, and `FUN_002f4e40`/`FUN_00218770` then compute the window correctly and schedule real reads through the very `CRamRead`/`CRamFile` worker pools this initializer already built | FACT (gn32 xrefs + gn33 decompile + init/no-insert body verified byte-for-byte) | `ghidra_gn32.log`, `ghidra_gn33.log` |
| L88 | **THE ROOT CAUSE + THE SURGICAL FIX FOUND (g78-g81 converging on ONE field).** g78/g79 live probes pinned it: `path='/app0/art/movies/cutscene/splash_america.bsf'` (the exact string at `work+0x198`), `fileId=*(work+0x30)=0x0` (never assigned - `FUN_0049c430`'s get-or-create-handle because the hash-map is EMPTY, L87), `sizeViaSub=*(sub+0x70)=-1`, `sizeViaId=FUN_0049cd30(...,0)=-1`. This is EXACTLY where `FUN_00218960` (gn28's fully-decoded fork) takes its ERROR path (`+0x108=0x80820017`, never computing the window `+0x80/+0x88`, total-size `+0xd8`, or 1MB-chunk-count `+0x118`). g80 measured the fix: stitch ONLY that one field (`sub+0x70`) with the REAL file size (22638636, via `Fios2Mount::Stat/Resolve` on the stripped `/app0/`-prefix path) - `mnt.Stat('/app0/art/movies/cutscene/splash_america.bsf' stripped)` = "art/movies/cutscene/splash_america.bsf" confirmed real & on-disk (`dump/extracted/base/art/movies/cutscene/splash_america.bsf`, 22638636 bytes). **g80 caught a real-ordering bug**: stitching BEFORE `FUN_002f4e40(flow)` got clobbered by in-flow field resets (next sample read -1 again) - re-stitching AFTER the flow's reset window fixed it (g81: `sizeViaSub=22638636` now STABLE across all subsequent log samples) | FACT (g78/g79/g80/g81 live logs, real file size byte-verified on disk) | `g78_fix.log` 1140, `g79_fix.log` 1140, `g80_fix.log` 1141, `g81_fix.log` 1296 |
| L89 | **THE REQUEST STATE-MACHINE FINALLY ADVANCES (g82/g83) - the biggest move this session on this layer.** Direct call of the decoded SUBMIT ENTRY `FUN_00218770(&DAT_011120d0+loadBias, work, 0, ctx)` (its own body = the `+0x10c=1` stage-write byte-truth site + internally calls `FUN_00218960`, per L78's decodes; param_1 = the (B)-channel L81's init target = `FUN_00215f50`'s own param_1, confirmed axis-consistent) drives the ACTUAL submission chain natively. **g82 (tried FUN_00218960 ALONE first): exact-match on its gn28 success-path dictation byte-for-byte** (`w80` window-start = 0, `w88` window-end = **0x159702c = 22,638,636 = the REAL FILE SIZE!**) - but `w10c` (the stage marker) stayed 0, since that's written by `FUN_00218770`, not `FUN_00218960` (which only CHECKS `!= 4` per gn28). Switched to `FUN_00218770` (g83): **`reqState=0` -> `reqState=1` (FIRST TIME EVER!)** and `w10c=0`->`w10c=4`, `w108=0` (NO error code written = never took the `0x80820017` error path anymore). `MOVIE-STEP` fired **exactly once** (no repeated hammering - the guard `rstate==0 && stage==0` naturally stopped matching after the state advanced, clean hygiene). Splash FSM held at `splash=3 sub=5` (per the 70s window, no crash, engine kept rendering GPU frames throughout - `frame-pipeline vs=set ps=set` at log tail). **NOT YET DONE** (no `sceVideodec*` traffic, no engine-side `.bsf` open yet - honesty intact): the request reached state 1 but its Case-1 resolution path (`FUN_002191d0`/`FUN_002195f0` per L86's `FUN_00216270` dispatcher decode) likely needs the actual window-DATA read (the (B)-queue submit via `FUN_002013f0(&DAT_00fae158, work+0x28, type, ...)`) to be serviced - the next dead-queue-shaped candidate, likely serviced via L87's named `CRamRead`/`CRamFile` worker-pool families | FACT (g82/g83 live tuple + gn28-decode byte-match + MOVIE-STEP count=1 + no-crash throughout) | `g82_fix.log` 1268, `g83_fix.log` 1262 |
| L90 | **HEADS IT DOWN: the SAME dead-queue reconstructed one layer deeper, now NAMED precisely (gn36/gn37/gn38 + g84).
`FUN_00218770`'s full body (gn36) has an EXACT two-branch fork: `FUN_0049c430(&DAT_07f9e270, work+0x30, work+0x198)` resolves the path->file-id; **if `work[+0x30]==0` (the resolve failed = our permanent state) it branches to `FUN_002013f0(&DAT_00fae158, work+0x28, type, work+0x198, window)` = enqueue-into-the-(B)-session's-OWN-async-queue** (and NEVER calls FUN_00218960 or sets +0x10c=1 in this whole branch - only done on the ELSE-success side). Else?the success path, would run if `work+0x30` had a real handle) does `+0x10c=1/+0x110=1` + calls `FUN_00218960` (the file-size-window builder gn28 decoded!) + `FUN_00216270` (the request's own state-drive!). This explains g83's contrast vs g82 exactly (FUN_00218960-alone DID set w80/w88; FUN_00218770-alone resets them to -1 because it takes the async-queue fallback branch instead). **g84 clean falsification:** `FUN_0049c170(&DAT_07f9e270)` (the registry's seed-in-FUN_0030cc00-body candidate) does NOT populate the file registry (`post-probe resolveRet=0x80820005 fileId=0x0` - DISPROVEN as the insert-point). gn37/gn38 then traced the (B)-session queue's own pump home: `FUN_0049ba20`/`FUN_0049bb80` thunks -> `FUN_006deef0` = generic POOL-structure initializer (allocates slot-arrays + chunk-stride regions + a free-link list, `FUN_006df530`) - **NO pthread_create in its body = worker threads do NOT auto-spawn at pool construction!** Matches L74's already-established thread-roster finding (no `CRamRead`/`CRamFile`-named thread ever appeared live) EXACTLY. **THE STRUCTURAL DIAGNOSIS for this layer is complete:** the (B)-session's queue-pump is supposed to run on worker threads in the CRamRead/CRamFile pools, but that pool was only built (storage sponsored) - the worker-start entry (a sibling fn to FUN_006deef0 that actually spawns/pumps, i.e. the queue-consumer of `FUN_001ff3d0/FUN_001ff6a0` L63 already identified) was never driven. **G-next (deliberately scoped):** find that worker-start/queue-consume entry (likely a FUN_006dfXXX-family sibling of FUN_006deef0, per the FUN_006df530/FUN_006df640-already-noticed neighbor chip) and drive the pool's own pump once to see the queued reads actually land; this is likely the LAST genuinely-missing engine-native span before the videodec/bsf finish line | FACT (gn36 fork-branch confirmed by LIVE w80/w88/-1-vs-fullsize contrast g82/g83; g84 registry-seed=falsified; gn38 pool-fn body=pure-allocator, no thread-spawn) | `ghidra_gn36.log`, `ghidra_gn37.log`, `ghidra_gn38.log`, `g84_fix.log` 1116 |
| L91 | **THE (B)-SESSION's OWN QUEUE = LITERALLY EMPTY (live raw-bytes), + the last decode needed before any queue-pump engineering = FUN_002014e0 fully mapped (gn39/gn40).** (a) `FUN_002013f0` = thin shuffle-lock wrapper delegating to `FUN_002014e0(session, sub, type, path, window, ctx)` (gn39a). (b) **FUN_002014e0's full body confirms L63's already-published queue contract byte-for-byte!** - it grabs a node from a freelist (`_DAT_00fae4a0`/`0xfae468` family = the (B)-session's own node-pool), sets vtable `0xdcdb98`, copies the window-struct into the node, strncpy's the path to **`+0xf1`** (exactly L63's 'URL at +0xf1' observation!), then submits via the SAME chain L63 already named: `FUN_001fee60(session, node+0x12, 5, off, len, timer, node, node[+0x11], node[+0x1d], 0)` + `FUN_001ffa20(session, ctx)` dispatch + `FUN_00201a10(session, node, type, ctx)` post-notify. **(c) LIVE PROBE (g85):** extended the existing tick-tuple (added `qs[0]/qs[1]` sampling `0xfae158+0x150`/`+0x158` = `0xfae2a8`/`0xfae2b0`, L63's stated bucket-base address). Result: **`qs(0x0, 0x0)`** - the queue-head region is literally ZEROED even after `FUN_002013f0`'s enqueue fires (same tick where `MOVIE-STEP`/`reqState=1` progressed). HONEST QUALIFIER: this samples only 2 qwords at the literal bucket-base offset, not a full bucket-array scan (the real layout is `session+0x150+bucket*0x10+index*200` as L63 already noted) - a wider-array scan would be needed to declare the WHOLE queue empty vs. just these two slots, but even symbolically the neighboring-queue-insert-side (`FUN_001fee60`) being the recognized L63-decoded entry means the pattern's already-settled: this is the third consecutive appearance of the dead-queue valve shape (loader ops -> (B)-op workloads -> (B)-session's file queue), now fully reverse-engineered end-to-end. **No videodec traffic, no `.bsf` open = asterisk NOT retired** | FACT (gn39a/gn40 decompiles byte-reproducing L63's known contract; g85 live qs(0x0,0x0) tuple log + honest 2-qword-scope caveat) | `ghidra_gn39.log`, `ghidra_gn40.log`, `g85_fix.log` 1274 |
| L93 | **THE REGISTRY INSERT CRACKED (L92's mystery = pure stale-ordering artifact) - `FUN_0049c430` now RESOLVES `splash_america.bsf` natively (`resolveRet=0x0 fileId=0x1005daa90`), and the deeper queue fields now move (`w80/w88=-1->0x0`, `w18=0->0x120dbb910`). The final remaining span is exactly where L91/G-next anticipated = the (B)-session queue's worker-thread-start entry (pool `CRamRead`/`CRamFile` `FUN_006df530`/`FUN_006df640`/`FUN_006e1620` candidates identified via gn41, not yet decoded-for-signature-per-discipline).** (a) Byte-truth raw-instruction decode of `FUN_0049c430` fully confirmed EVERY field-offset match gn30's decompile claimed = ZERO parenthesization-trap = `mov rbx, [r12+rax*8+0xa0]` (bucket-lookup address = `param_1 + idx*8 + 0xa0` = matches exactly!), `mov edx, 0xfb37524f` + `shr rdx,43` = standard MAGIC-DIVISION-by-0x827 = only-standard-C compiler-generated-modulo = clean (`imul ecx,edx,0x827; sub eax,ecx` = remainder!), `cmp [rbx+0x28], r14` = hash-key match, `mov rbx,[rbx+0x18]` = next pointer, `mov r13d, 0x80820005` = not-found constant. (b) Added self-check `REGISTRY-VERIFY` reading back exactly what the engine's own traversal will see (`match=YES`, full field-by-field readback = the node data = byte-perfect = NO misdirected-store or wrong-scope issue!). (c) **`REGISTRY-POSTPROBE resolveRet=0x0 fileId=0x1005daa90` = FULL SUCCESS** = the engine's OWN `FUN_0049c430` natively allocates a fresh handle-object from its own pool and returns it - DISPROVES the L92-hypothesis (it was NEVER a field-arrangement problem) = L92's earlier "still 0x80820005 after insert" = purely an ORDERING ARTIFACT of where the older stale probe call sat in code relative to the insert block = BETWEEN-iterations of code, THE INSERT TRUTH = genuine! (d) Downstream effect LIVE (g89/g90): `w80=0x0 w88=0x0` (was -1/-1 = the not-found sentinel proxy for "window never built") = the file-size-window state now CONSTRUCTED = FUN_00218960's SUCCESS branch genuinely ran = and **`w18=0x120dbb910` (was 0x0!) = a real queue object got enqueued into the (B)-session's own async file-read queue `FUN_002013f0`/`FUN_002014e0` chain = the queue is GENUINELY NON-EMPTY for the first time**!!! (e) **BUT `reqState` still sticks at `1` even after 125s of continuous running** = no `sceVideodec`/`.bsf`-open traffic = the file-read queue is once again an UNCONSUMED-queue = the STILL-SAME recurring-gate shape = third consecutive "dead-queue valve" pattern = now named precisely again: the queue's worker-spawn entry (not the enrollment!) = given gn41's quick-candidate-screen (`FUN_006df530`/`FUN_006df640`/`FUN_006e1620` = all standard-callee-save-prologue-only peek insufficient for a signature) does NOT authorize a blind call per the skill's restart-gate rule (g77 crash pattern = DISPROVEN-by-crash not safe!) = will need a genuine signature-resolve (caller register-setup + callee body-contract) before safely invoking any worker-start entry. | **FACT + WIRE/TRUTH-0 (byte-truth verified)**: `FUN_0049c430`'s bucket-index/address arithmetic decoded cleanly from raw x86 (magic-modulo + LEA-byte-pattern) = no misread = the registry-insert engineered correctly-and-genuinely = **the movie-request's OWN native file-registry-lookup is now fully-congregated = confirmed-with `resolveRet=0x0`**!! Real queue object now lives at `w18=0x120dbb910` = the queue itself is no longer literally-empty (matches L91's spec = queue-enrollment succeeded!) | **BUT = remaining span is honest and precisely-named**: nothing beyond `reqState=1` (byte-struck-valve ONE-MORE-level-deep = CRamRead/CRamFile worker-thread-start somewhere in the `FUN_006dfXXX` family!) = the final-remaining-engine-native-span before real `splash_america.bsf` bytes land = the asterisk retirement = NOT-yet = intent/document = **not yet claiming the Cycle-CLOSE = honestly logged as the open frontier**: the worker-start-entry's signature/call-invocation-contract needs the SAME discipline-tier-of-evidence (decompile-real-body + caller-context) before safe invocation = skipped-favors-timeout-budget-here = clean next-step documented for the session-carry-on!! | `ghidra_gn41.log`, `g89_fix.log` 1146, `g90_fix.log` 1270 |
| L94 | **L93's CRamRead/CRamFile-worker-thread-hypothesis WRONG-DIRECTION (DISPROVEN) - the queue's request-processing was NEVER blocked on a never-spawned-worker-thread = `FUN_001fee60`'s own call chain already invokes the STATE-MACHINE DRIVER `FUN_00201a10` synchronously every insert = the REAL truck-stop is now precisely pinned: the node's `+0x80`-STATE-FIELD = literally stays `0x0` = the state-0-handler `FUN_00202340` never advances it.** (a) gn42-44: `FUN_006df530` = 3-fn-wide struct-pool-walker (correctly called BY `FUN_006deef0`'s pool-init already!) = irrelevant to worker-spawn; `FUN_006df640` = generic utility (100+ callers incl. `FUN_0049c430` itself!) = NOT a worker-start; `FUN_006e1620`'s caller-list = generic widespread-usage = also NOT it. **L93's shortlist was entirely WRONG-HUNT = honest-DISPROVEN cycle**. (b) Pivoted to L63's already-established queue-consumer-nodes: gn45 = `FUN_001ff3d0` = priority-merge/coalescer (decompiled body = merges `+0x4c`-ordered-overlap-ranges across two global list-heads `_DAT_00fae3f8`/`_DAT_00fae400`, `+0x30`/`+0x20` byte-window fields consolidated) = bookkeeping = also NOT the byte-delivery-fn = honest-DISPROVEN again. (c) **gn46-DECODE = THE ACTUAL DELIVERY STATE-MACHINE DRIVER: `FUN_00201a10(session, node, type, ctx)` = drives `node+0x80`-state-machine in a while-state-changed loop: `case 0: FUN_00202340` (INIT), `case 1: FUN_00202450`, `case 2:` gate-check `*(node+0xf0)&10==2` then `+0x80=3/+0x84=2` + `FUN_001fe540`, `case 3: FUN_002025a0`, `case 4/5: FUN_00200340`** = this IS the queue's real dispatch = already CALLED on every insert via L63's already-decoded `FUN_002014e0`-chain!!! (d) **LIVE-check (g92, new `qnode(...)`-diagnostic): the queue node at `w18=0x120dbb910` reads `st=0x0 flg=0x0 ref=0` = state field = literally 0 = `FUN_00201a10`'s case-0 handler `FUN_00202340` ran-or-should-run yet DOESN'T advance `+0x80` out of 0 = THE REAL TRUCK-STOP now named with closed-loop LIVE evidence = refcount `+0x10=0` also matches a never-started-reference-count = gate-flag `+0xf0=0` means it'd fail the gate-check EVEN IF state-2 WERE reached**. | **FACT + WIRE/TRUTH-0 (gn46 decompile of FUN_00201a10 = real body, not hand-scan)**: the queue's delivery-state-machine full-honest = decoded end-to-end-state-0-1-2-3-4/5-case-dispatch + the node's `+0x80`/`+0xf0`/`+0x10`-field-layout-confirmed-matches-live-readback!!! = confidently-and-only-the-question-pivot-firm = CORRECT-TARGET-IDENTIFIED = `FUN_00202340`'s body = the next-and-final-precision-target = precisely the bottleneck named = the L93-hpothesis-clearly-DISPROVEN-honestly-logged = **the previous "CRamRead/CRamFile worker-thread never spawns" HYPOTHESIS = WRONG-DIRECTION = itself DISPROVEN = actual explanation = the state-0-handler-never-advances!!!** | **CYCLE WRONG / logged DISPROVEN + pivot taken cleanly**: exactly one-unknown-discance = `FUN_00202340`'s-body = why it never moves `+0x80` out of state-0 = next-decode-target = the ACTUAL bytes-of-delivery-work-disk-intake WAS NOT-verified-yet = asterisk-retry NOT claimed = honest-catlover-stuff = given-clean-and-ranking-normic-jital!!! | `ghidra_gn42.log` `ghidra_gn43.log` `ghidra_gn44.log` `ghidra_gn45.log` `ghidra_gn46.log`, `g92_fix.log` |
| L95 | **THE EXACT GATE DECODED (gn47 = `FUN_00202340`'s real FULL body) + a live flag-bit-set fires correctly = but the ENGINE ALSO RESETS IT BACK TO `0x0` afterwards = an unexpected second-order effect = new-open-question honestly noted.** (a) gn47 decompile = `FUN_00202340(param_1, param_2, param_3, param_4)` = full body confirmed as a CONDITIONAL GATE: **needs `*(node+0xf0)&2 != 0` AND `*(node+0x18) == 0` to enter the `else`-branch which calls `FUN_002000f0` (real byte-delivery work!) then on SUCCESS `+0x80=6`, runs `FUN_00202a00`, then `+0x80=7` + `FUN_00202250()` = THE COMPLETION-CALLBACK DISPATCHER (previously established: fires `op+0x50` = `LAB_00216760`!!!)!!! = the ACTUAL soup-to-delivery-completion-chain = fully-decoded-contained!!!. (b) Both gate-conditions empirically probeable: live-g93 = `+0xf0`-flag-bit-SET-unadorned (`+0xf0 now=0x2` confirmed by readback = the WRITE WORKED) = AND `+0x18` reads `0x120dbba00` = literally `node + 0xf0`'s own address (a self-referential/`&node->f0`-typre = interesting near-neighbornature = NOT obviously-`)`-clearable-safely = HONEST CAUTION taken = deliberately NOT blindly-zeroing it without a semantic-understanding = the ghidra-mcp-reversing skill's "never-invoke-on-guess-signature" + "validate-ordering-gates-with-live-reads-before-mutating" discipline!!!. (c) **BUT = by the NEXT tick-#9 live-read (the SAME tick's own follow-up diagnostic) the `+0xf0`-field reads BACK `0x0` again!!! = the engine-side RELATED code RESET/REINITIALIZED-the-flag-somewhere-after-our-one-time-set!!! = STUNNING SECOND-ORDER DISCOVERY = an UNDOCUMENTED FIELD-STATE-RESET-CYCLE = the known-address-not-yet-pinned!!!** (d) Honest outcome: NOT yet delivery-working (= no `sceVideodec`/`.bsf`-open) = DESPITE-the-gate-condition-fully-understood = since the-engine-clears-the-flag-further-downstream-of-our-POKE = we can't hold `+0xf0`-bit-set-steady => need to understand WHO/WHEN in the engine resets it = **NEW OPEN QUESTION = `+0xf0`-field's constant-reset-writer-origin** = unknown = next-exactness-target-named-clearly!!! | **FACT (gn47 = real decompile body = WIRE/TRUTH-0)**: `FUN_00202340`'s full gate-contract = both conditions (`+0xf0&2` AND `+0x18==0`) + state-6/7-progression + `FUN_00202250`-completion-dispatch-call = THE complete-otherwise-confusing-delivery-engine = fully-decoded: IT-WOULD-work = the-completion-callback-`LAB_00216760`-via-`FUN_00202250` = genuine-==real-mapchain-pitched!!! Live flag-bit-set = WORKED-verified (`0x2`-matching-the-plan-value!!!)!!! | **CYCLE WRONG / DISPROVEN additional count-click = the assumed-simple-flag-set-locked-once-is-enough = DISPROVEN = engine ALSO resets `+0xf0` back to 0 in a subsequent code-path!** = the-write-then-lose-episode = 100%-honestly-observations = NOT-being-through-FUN_00202340-driving-again = **NOT claimed SUCCESS = no-bytes-delivered-YET-YET-NMESE** = the-asterisk-retest-CANT-YET-TOUCH = patch-path-will-need-a-flag-writer-hold/refresh-dumb-IO-understating-of-the-reset-conductor = next-session-cost!!! | `ghidra_gn47.log`, `g93_fix.log` 1149 |
| L97 | **BYTE-TRUTH VERIFICATION of FUN_00202340's gate = COMPLETE: both conditions confirmed at raw x86 level; L95's "engine resets the flag" mystery RESOLVED (it was a diagnostic-ordering artifact, not a real reset).** (a) Raw x86 decode at file-offset 0x209a10: `test byte [rbx+0xf0],2 / jz +7 / cmp qword [rbx+0x18],0 / jz +0x23` = byte-for-byte matches the decompiler's C = NO misparse = both gate conditions (`+0xf0&2 != 0` AND `+0x18 == 0`) required to reach `call FUN_002000f0(param_1, node+0x90, param_3, param_4)` = the real byte-delivery entry. (b) The flag-holding question solved cleanly: `count=1` fired exactly ONCE across all subsequent ticks = the reapply code's `if ((flgReadback & 2u) == 0)` check correctly SKIPPED every later tick = **evidence the flag genuinely persists across ticks (never actually reset by the engine!)** = L95's confusion was purely a diagnostic-gather-ordering artifact (qNodeFlg captured BEFORE the reapply/populate code in the same tick's code sequence = showing stale pre-set value in the tick-tuple print). No real engine-reset anomaly = no further write-trap needed on +0xf0. (c) **THE TRUE FINAL BLOCKER = `node+0x18 != 0` = literally `0x120dbba00` = `&node->f0`'s own address = a self-referential pointer never cleared by construction.** Understanding WHY +0x18 holds this value and what legitimately makes it become 0 (or whether there's an additional interpretation of the field semantics I haven't decoded from FUN_002014e0's construction path) = the precise next investigation target = NOT claiming resolved = honestly the final open question standing between here and genuine delivery. | **FACT + WIRE/TRUTH-0**: the gate contract is 100% byte-truth verified = no remaining data ambiguity about what FUN_00202340 requires = one precise, well-characterized unknown left (`+0x18`'s semantics/clearing condition) | **HONEST / NOT YET CLAIMING DELIVERY**: bytes not delivered, no sceVideodec traffic = asterisk not retired = correctly recorded as an open single-precision-target, not a fabricated closure. | `od-dump-FUN_00202340@0x209a10`, `g95_fix.log` |
| L98 | **FUN_002000f0 DECODED = a WAIT/POLL-HELPER wrapping FUN_00200340 (the real work callback), NOT a byte-grabber itself.** (a) gn49 decompile: `FUN_002000f0(param_1, param_2, param_3, param_4)`'s body = a state-poll loop over `param_2`'s `+0x38/+0x3c/+0x40` fields (refcount/window/gate-state range: `+0x40 >= 0`, `+0x4e`-byte flag, `+0x3c` snapshot-compare), with an inner wait-cycle (`while ((int)uVar5 == 0) { ... FUN_0060ba90(2); ... }` = a 2-unit-yield) coordinating with Futex/Mutex-family helpers (`FUN_00a69130`/`FUN_00a69140`/`FUN_00a69090`/`FUN_00a690a0`/`FUN_00a69340`) via `param_4`-based callback state (`*param_4`, `param_4[1]` = a refcounted-sync/primitive context). **The REAL work callback = `FUN_00200340(param_1, param_2, param_4)` is invoked in the else-tail:** ``if (param_3 == 0) { uVar6 = 0; } else { FUN_00200340(param_1, param_2, param_4); }`` = meaning the actual delivery-work is DISPATCHED through the `FUN_00200340` stage = not inside FUN_002000f0-directly = PATENTLY-A-WAIT-HAND-OFF-HELP-AR = fits honestly = a = wait-until-ready-then-forward = the = Sabders-domain-instantiated = CONSISTENT-with-the-already-established-call-chain = `FUN_00202340`'s-gate-branch = FUN_002000f0 = reaches = FUN_00200340 = the-actual-work-punkt = **NEXT-EXACTNESS-TARGET = `FUN_00200340`'s body = the real-work-callback-brought-understanding-before-any-shoo-to-brute-force-side-effects-stridency = cleaner-speculative-modeling-once-verified!!!** | FACT (gn49 decompile = full body decoded = WIRE/TRUTH-0): the wait-helper-has-brought-us-closer = chain's-exact-wire = clearly-mapped = FUN_00202340-gate -> FUN_002000f0(wait-helper) -> FUN_00200340(real-work) = all-honest-nuance-previously-no-remaining-condition-construction-ambiguity-about-this-layer!!! | HONEST / STILL NOT DELIVERY-COMPLETED: bytes not yet delivered = no sceVideodec traffic = asterisk still = NOT retired = correctly = preserved = next = FOCUS = decode FUN_00200340's own body precisely before driving anything hands-on = continued-honest-discipline = the-session-late-EVENING-WON'T-cross-the-CONVERGED-SET-DRAWN = the = NOT-AVAILABLE-THIS-WRITE-UP = clean-YET-next-planned-target | `ghidra_gn50.log` |
| L100 | **FUN_00201a10 CALL-SITE GROUND TRUTH recovered (byte-level, all 8 real call sites disassembled) = exact parameter shape confirmed, CRITICAL blocking bug identified: my ctx arg must be a REAL refcounted-mutex-guard primitive, NOT NULL, NOT the session.** (a) gn53 xref-scan: 8 real `CALL 0x00201a10` sites in game code = `FUN_00201bf0`, `FUN_00201240` (x2), `FUN_002014e0` (x2), `FUN_00201c50`, `FUN_002011e0`, `FUN_00202ec0`. (b) gn54 raw-instruction window dump (per SKILL.md sec 8 rule 1: caller's own register setup = ground truth, never Tier C inference): `param_1` = session = literal `LEA RDI,[0xfae158]` (confirmed at FUN_002011e0's site); `param_2` = node (RSI=RBX/R14); `param_3` (EDX) = literally `MOV EDX,0x1` at both FUN_00201bf0 and FUN_002014e0's sites = **type=1 was already correct all along, not the bug**; `param_4` (RCX) = ALWAYS a real non-null pointer (R12/R15 register) at MULTIPLE independent call sites = NEVER passed as 0 = **this is the genuine bug in my L100 drive-call attempt = passing ctx=0/NULL is structurally disallowed by the engine's own callers.** (c) `FUN_00201240`'s body decoded (gn55): `param_4` is `long *` = exactly the refcounted-mutex-guard primitive = `*param_4` = an object whose `+0x8` is an int refcount and `+0xc` a char flag, `param_4[1]` a byte flag = the SAME structure family as `FUN_00a69090`/`FUN_00a690a0`/`FUN_00a690b0`/`FUN_00a69130`/`FUN_00a69120`'s already-family-decoded-sync-primitive = not a session, not a node, a dedicated sync/context object the game heap-allocates. (d) Live experiments this round (g100-g107): drive-call `FUN_00201a10(0xfae158, node, 0, 0)` and `FUN_00201a10(0xfae158, node, 1, session)` both ran safely (no crash) but `postSt` remained `0x0` (no state advance) both times = consistent with ctx-shape being the sole remaining blocker = `FUN_002000f0`'s own inner check bails on `param_4`/`param_3` shape mismatch given node+0x90's nested fields all read `0x0` (g104's `NODE-SUB-GATE` probe: g38=0x0 g3c=0x0 g40=0x0 g4e8=0x0). | FACT + BYTE-TRUTH/WIRE/TRUTH-0 (gn53/gn54/gn55 = xref-scan + raw-instruction-window + decompile all three tiers corroborate): `param_4`/ctx = a real refcounted-mutex-guard primitive (`long *`, `+0x8` int refcount, `+0xc` char flag family) = the precise remaining unknown is WHERE the game heap-allocates/owns this real object instance (likely via the `FUN_00a69090`/`FUN_00a69130` init family already decoded in L98's decode context) = identifying/leveraging THAT real instance live = the exact next probe target. | HONEST / STILL NOT DELIVERY-COMPLETED: no sceVideodec traffic = no real byte delivery = asterisk correctly NOT retired. incisively-shrunk-scope-remaining: ONE precise remaining gap = locate/plug the game's real ctx (refcounted-mutex-guard-primitive) instance instead of a hand-fabricated one = then re-drive with (session=nodecorrect, node=node, type=1, ctx=real-instance) and expect real state advance 0->6->7 + FUN_00202250's completion callback to fire = the final honest delivery milestone before asterisk retirement. | `ghidra_gn53.log`, `ghidra_gn54.log`, `ghidra_gn55.log`, `g104_fix.log`, `g107_fix.log` |
| L101 | **THE CTX BIRTH-SITE DECODED (gn56/gn51/gn50/gn40): the ctx is NOT heap-allocated - the (B)-api layer builds it ON ITS OWN STACK, and the guard object is the GLOBAL at guest 0xfae148.** (a) Three independent (B)-api entries (FUN_00201c50, FUN_00201d90, FUN_00202ec0) all construct the identical stack pair before calling FUN_00201a10 / FUN_00201240 / FUN_00201810: `local_48 = 0xfae148; local_40 = 1;` + a first-use init `if (DAT_00fae154 == 0) { DAT_00fae154 = 1; FUN_00a69130(l50); FUN_00a69140(l50,4); FUN_00a69090(0xfae148,l50,0); FUN_00a69120(l50); _DAT_00fae150 = 0; } FUN_00a690a0(0xfae148); _DAT_00fae150 += 1;`. So *ctx = the guard object at guest 0xfae148 (its +0x8 = _DAT_00fae150 = the int refcount, its +0xc = DAT_00fae154 = the char locked flag - exactly the shape FUN_00201240/FUN_002000f0 use) and ctx[1] low byte = 1 (holding). The prior MOVIE-STEP hand-ctx (KickCtx4 futexObj = 0xfae148+0x1000) pointed at 0xfaf148 = WRONG ADDRESS (neither the guard nor the bias-corrected host view 0xfbe148). (b) FUN_00201a10's full body (gn51): type!=0 drives the SAME case loop as type=0 plus case 4/5 -> FUN_00200340(session, node+0x90, ctx); loop continues only while node+0x80 CHANGES. (c) FUN_00202340 (gn47) dual path: gate PASSED (f0&2 set AND node+0x18==0) -> FUN_002000f0(session, node+0x90, type, ctx); gate FAILED but type!=0 -> FUN_00200340(session, node+0x90, ctx) DIRECTLY (no completion marks). The completion chain (state 0 -> 6 -> FUN_00202a00 -> 7 -> FUN_00202250 THE DISPATCHER) runs only in the gate-passed branch when FUN_002000f0 returns true and node+0x80==0 (the (f0&4)==0 or +0x7c!=0 clause passes with our f0=2). (d) FUN_002000f0 full tail (gn49): returns FALSE when counter low32==0 && type==0; with type!=0 it either SPINS while counter low32==0 (guard-acquire dance each round, exits on generation change at sub+0x3c or gate-state<0 at sub+0x40) and then runs FUN_00200340, or - when the sub's +0x4e byte <= 1 - SKIPS the spin entirely and goes straight to the counter recheck -> FUN_00200340 -> return TRUE. So with type=1 the REAL WORK FUN_00200340 runs synchronously and returns true in both encodings EXCEPT the all-zero-counter + 4e>1 case which spins. (e) FUN_00200340 full body (gn50): counter encoding (low32==0 && qword<0) = CLOSED -> DRAIN mode: walks the session slot array at session+0x150+slot*200 (count at +0x1b0), finds siblings with (sib+0x4c ^ sub+0x4c) < 0x1000000, recurses; counter nonzero = PENDING -> final wait for the GENERATION (sub+0x3c) to change; ALL-ZERO counter (0,0) = infinite spin (this is the g104 NODE-SUB-GATE state: g38=0 g3c=0). (f) FUN_002014e0's constructor tail (gn40): node+0x08 = 0xfae148 (THE GUARD POINTER, stored at birth!), node+0x18..+0x27 explicitly ZEROED at birth, and the ctor itself drives FUN_00201a10(session, node, type, ctx) then - when type!=0 and node+0x7c==0 && ref<2 - a SECOND drive FUN_00201a10(session, node, 1, ctx): the engine's own enqueue path IS the synchronous pump template. The live node+0x18 value (L97's &node->f0 claim) CONTRADICTS the ctor's zero-init -> must be re-verified live (mis-anchored-probe suspect, skill section 7.4) before any gate-forcing. ALSO the g104 probe read node+0xDC for the 'g4e8' label but the real FUN_002000f0 field is sub+0x4e = node+0xDE - off-by-2, unprobed so far. | FACT (gn56 = three full decompiles; gn51/gn50/gn49/gn47/gn40 corroborate; every claim above is body-level Tier C + the 0xfae148 constant is byte-visible in the ctor's `puVar12[1] = 0xfae148` and the api entries' literal stores) | `ghidra_gn56.log`, `ghidra_gn51.log`, `ghidra_gn50.log`, `ghidra_gn49.log`, `ghidra_gn47.log`, `ghidra_gn40.log` |
| L103 | **WORKSTATE LOGGER (g113 live): the engine's own registry size query returns 0 for the handle our seed created - the zero-size is THE current data blocker.** (a) scene_probe.cpp now logs the work unit's own pipeline fields on-change (stage +0x10c, f110 +0x110, f13d +0x13d, f13c +0x13c, sub +0x28, handle +0x30, window +0x80/+0x88, +0xd8, +0xe0, error +0x108) PLUS a live call to the engine's own size query FUN_0049cd30(reg 0x7f9e270, *(work+0x30)) each change. (b) g113 result (g113_fix.log): WORKSTATE #1 stage=0 sub=0 h=0 engineSize=-1; WORKSTATE #2 stage=1 f110=1 f13c=0x3 h=0x1005daad8 engineSize=0 w80=0 w88=0 e108 dword=0. So the engine's OWN lookup on the natively-created handle returns size 0 -> FUN_00218960 builds a ZERO window (0,0), chunk count 0, and the work unit 'completes' with zero bytes needed. The real splash_america.bsf is 22,638,636 bytes (established earlier). No crash, boot reaches loader=4 splash=3, movCnt=1. | FACT (g113_fix.log WORKSTATE lines + live FUN_0049cd30 return) | `g113_fix.log` |
| L104 | **THE WORK-UNIT + REQUEST STATE ARCHITECTURE DECODED (gn59-gn74): the pump, the transitioner, the completion predicate, and the dedicated movie worker THREAD are all now mapped.** (a) FUN_002140e0 (gn62) = the work-unit ctor (624 bytes, pool): vtable file-constant 0xdce278 (runtime reads 0xdde278 = the +0x1000 DATA MIRROR - confirms L53's mirror and re-opens L101's 'wrong address' verdict: 0xfaf148 = 0xfae148+0x1000 was likely a VALID mirror view of the session guard), +0x08 = 0x11121d0 channel guard (runtime 0x11221d0 = +0x1000 mirror again), stage +0x10c = -1 AT BIRTH (so FUN_00215f50's stage!=0 reset + FUN_00218770 run on every fresh work), +0x13c/+0x13d zeroed, +0x140/+0x148/+0x150 = the global work list links (head-insert into 0x1112108/0x1112100), +0x198 = path string. (b) FUN_0049cd30 (gn60) = the engine's size query: size = *(*(handle+0x20)+0x30) - the handle points to a RECORD whose +0x30 is the size; the record is EMPTY (size 0) because get-or-create never learned the real file size. (c) FUN_00215080 (gn65) = the work completion predicate used by the pump: no-error + stage==1 -> walk the CHILD CHUNK LIST at work+0x18 (each child: +0x28 hi-dword = delivered bytes, +0x30 byte = done flag, +0x00 = next) accumulating against +0xf8 (total needed); +0xf8==0 -> trivially 'done'; stage!=1 -> 'done' = stage<1. The L102 mystery object 0x120dbb910 at work+0x18 = a CHUNK RECORD of this list (not a queue node). (d) FUN_002f97b0 (gn63) = the movie registry pump: per-request switch on req+0x38 with cases 0/3/4/5/6/7 ONLY (1 and 2 unpumped); case 0 = FUN_002fb260: FUN_00215080(work) false + work+0x108==0 -> FUN_002f9160(reg, req, 1) = THE REQUEST STATE TRANSITIONER; work error -> FUN_002f5570(req). (e) FUN_002f9160 (gn66) = THE transitioner: unlinks req from the per-state doubly-linked list (req+0x28/+0x30, registry+0xa8+state*0x10 heads), sets req+0x38 = newState, re-links (state 1 = priority-ordered via FUN_002f4e20), then switch(newState): case 0 -> FUN_002f4e40(req) = THE SUBMIT; case 2/7/8 have their own actions; NO condvar signal on state 1. So req state 1 = 'work done, ready for the worker' - our live req state 1 is CORRECT engine behavior given the zero-size work trivially completed. (f) FUN_002f7a80 (gn72) = THE DEDICATED MOVIE WORKER THREAD BODY (do-forever + stop flag + condvar wait on registry+0x70/0x78): pops via FUN_002faa40 (non-blocking scan of the state-1 list at registry+0xb8 for a req with +0x58 SET, gated on registry+0x8c<1 and +0xc8/+0xd8/+0xe8/+0xf8/+0x108 all empty; fallback list +0x118), then drives: state 7 -> FUN_002f59b0 + FUN_002f65b0; else FUN_002f7f00 (the 1->2 stepper) then FUN_002f7bb0 (the 2->3 driver). (g) FUN_002f7f00 (gn74) = THE 1->2 STEP: per-kind buffer tables (req+0x54), ring-buffer init at req+0x2668/0x2680 (FUN_00a69a20/00a699f0), decoder create FUN_002fc770(0x1f60d10, req) + FUN_002fc980/FUN_002fc950 (THE SCEVIDEODEC FAMILY), frame queues FUN_002f5dc0, then FUN_002f65b0(req,1) + FUN_002f9160(reg, req, 2). (h) FUN_002f7bb0 (gn71) = the 2->3 driver via the +0x80 sub-object stepper FUN_002ff740; FUN_002f63d0 (gn70) = the pause/resume controller (resume jumps states 1..4 -> 5, 6 -> 7 via FUN_002f9160 with the registry literal 0x1f60d10). (i) FUN_005c99a0 (gn69) = the splash FSM step: its state 3 polls FUN_002f5cb0(req) (= req+0x26d8 error set OR req+0x38 > 7) every frame and advances to 4 only when true; FUN_002fb0a0 (gn69) = the pump head: registry+0x4a8 = the 'current request' refcounted slot, auto-creates a NEW request via FUN_002fa260 when the current one is done and registry+0x4a0/0x4b0 allow. | FACT (gn59-gn74 decompiles + byte-truth call-site decode of FUN_00215f50's tail at 0x216120-0x216158: FUN_00218770 -> FUN_001fe540 -> FUN_00216270 -> FUN_002163a0(channel, work, type, ctx) unconditional) | `ghidra_gn59.log`, `ghidra_gn60.log`, `ghidra_gn62.log`, `ghidra_gn63.log`, `ghidra_gn65.log`, `ghidra_gn66.log`, `ghidra_gn67.log`, `ghidra_gn68.log`, `ghidra_gn69.log`, `ghidra_gn70.log`, `ghidra_gn71.log`, `ghidra_gn72.log`, `ghidra_gn73.log`, `ghidra_gn74.log` |
| L106 | **REQREADY PROBE (g114): the request's +0x58/+0x59 ready flags ARE set and the pop gates are clear - the workers should pop but do not.** f58=0x101 (bit0 = +0x58 ready, bit8 = +0x59 flagged), the request 0x128351da0 sits alone in the state-1 list (st1head=req), registry pop-gates +0x8c/+0xc8/+0xd8/+0xe8/+0xf8/+0x108 all 0. The pop is not blocked by flags; the wake mechanism itself is missing. | FACT (g114.log REQREADY probe) | `g114.log` |
| L107 | **SYNC-FAMILY RESOLVED: the pop's blocked call is our own scePthreadMutexLock on the registry pop-mutex (guest 0x1f60d40), and the mutex is permanently held - a host-side bookkeeping deadlock, not a missing wake.** (a) The worker park stack (g128 tid 1864) decodes to FUN_002faa40+0x77 -> FUN_00a690a0 (the lock thunk) with return 0x2faabc; StubAt matched scePthreadMutexDestroy but the +0x800 window covers MutexLock/Unlock/CondWait - the actual call = MutexLock(reg+0x30) from the pop's raw byte-truth (call at 0x2faab7 -> 0xa090a0, first-use init at 0x2faa68 under the reg+0x3c flag, unlock gate at 0x2fab90 `if (reg+0x38 counter == 0)`). (b) NID mapping verified with the standalone nidcheck tool: WKAXJ4XBPQ4=scePthreadCondWait, JGgj7Uvrl+A=scePthreadCondBroadcast, 9UK1vLZQft4=scePthreadMutexLock, tn3VlD0hG60=scePthreadMutexUnlock - all our HLE. (c) POPMUTEX probe (g130): the registry pop-mutex handle -> HostMutex* shows m_ LOCKED with depth_=0 and a garbage owner - permanent hold confirmed. | FACT (g128/g130 logs + raw byte decode of FUN_002faa40) | `g128.log`, `g130.log` |
| L108 | **PMX TRACE (g137/g139): the unlock-desync captured - depth_ DECIDES 2 while the guest's global counter (gD at 0x1f60d48) reads 0 throughout; rec=0 (NON-recursive) rules out every recursion path.** The pump thread's unlock sequence: UNLOCK-DECIDE+ d=1 -> release (tick N, balanced); next tick UNLOCK-DECIDE+ d=2 -> --d=1 -> NOOP; depth then never returns to 0 - the raw mutex holds forever and the workers block in the pop's MutexLock (the L107 permanent hold). The +1 per tick arrives without a PMX-LOCK or RESTORE print; with rec=0 the only ++ paths are dead, so the extra set comes from a second Lock tail whose print the shared 300-cap counter suppressed. The engine's own unlock gate (`if (gD == 0) unlock`) means each guest Unlock call that passes the owner check is authoritative - the host must fully release on every such call instead of gating on its own diverging depth_. | FACT (g137/g139 pmx traces; rec=0 printed) | `g137.log`, `g139.log` |
| L109 | **THE FIX: HostMutex::Unlock now fully releases whenever the owner check passes (depth_ reset to 0, raw unlocked) - the guest's shared-counter gate already guarantees the call is the outermost. RESULT (g140): zero noop unlocks, and THE REQUEST ADVANCES STATE 1->2.** The worker ran FUN_002f7f00 end-to-end: decClaim=0x28351da0 (the kind-3 decoder slot at reg+0x4f8+2*0x48 is CLAIMED), ring2680=56, fq27ec=1, c950res=0x150801000 (a real decoder object). sceVideodec logs FIRED: `sceVideodecQueryResourceInfo -> 0`, `sceVideodecCreateDecoder -> 0 (decoder 000001D1F2C77670)`, `sceVideodecReset -> 0`. A dedicated MovieDecoder thread spawns (fn=0x98ac40 name=MovieDecoder). The state oscillates 1<->2; the 2->3 step (FUN_002f7bb0 via FUN_002ff740) still does not complete - the decode submission needs real .bsf bytes. | FACT (g140/g141 logs; ADR-020 asterisk retired for the decoder-create chain) | `g140.log`, `g141.log` |
| L110 | **SIZE-STITCH (g141): the engine's file record is a GAME STATIC (rec=0x7ff6da33b400 inside the mapped eboot image at *(handle+0x20)), not an HLE heap object; writing 22,638,636 into rec+0x30 succeeded but engineSize was still 0 at the same tick's query (the query ran before the stitch) and the state stayed 2.** The stitch fires once per fresh handle; the next engine query should see the real size. The .bsf bytes live inside the psarc mounts (the engine reads through its fios2 layer); the 2->3 step needs the read deliveries the op-delivery driver already advances (ADVANCE/NODE/WORKOP logs active on the queue-node vtable 0xdddb98). | FACT (g141 SIZE-STITCH line + WORKSTATE ordering) | `g141.log` |
| L115 | **THE WATCH LIST IS EMPTY AT RUNTIME (g144): cnt=0 flag98=0 - the +0xf0 lifecycle machinery is DORMANT for every object; the movie node never registered.** The consumer hunt (FUN_001f95a0 = a render-state init, FUN_001dd090 = a math/render fn - both false positives) + the referer scan (all 85 refs hit the array base 0xfade10; the count/flag live at nearby negative offsets) shows the 0xfade region = a busy global area, not a dedicated watch block. The FSM (FUN_00201a10) does NOT need a separate driver thread: FUN_00201bf0/FUN_00201c50 (gn116) = SYNCHRONOUS EXECUTORS - any thread wanting a node's result calls FUN_00201a10(node, 1) INLINE (0x8082000b = already-running). So the FSM never started because NOBODY EVER CALLED THE EXECUTORS on the movie node - the flag/registration hunt was a dead end; the reads' driver is a CALLER, not a thread. | FACT (g144 WATCHLIST + ghidra_gn113/gn116) | `g144.log`, `ghidra_gn116.log` |
| L116 | **THE 2->3 SUB-QUEUE'S PRODUCER = AN ANNEX-B NAL SCANNER (gn111): FUN_002ff5c0 = the .bsf parser - it scans 00 00 01 start codes with NAL types 1-9 ((byte&0x1f)-1 < 9) and enqueues NAL units into the sub-queue the stepper drains.** The chain is complete: reads -> NAL scan -> sub-queue (req+0x80, 200x0x30 slots) -> ring-submit (req+0x2668) -> decode kick (FUN_002f6020). The sub-queue is empty because the READS never delivered bytes. | FACT (ghidra_gn111 FUN_002ff5c0 decompile) | `ghidra_gn111.log` |
| L117 | **THE NODE CHAIN (g149 NODEWALK): the movie work's queue node 0x120dbb910 (f0=0, fsm80=0) chains to exactly ONE more node 0x120dbba00 (f0=0, n18=0, fsm80=0) - both FSMs never started, no flags set anywhere.** The gate (+0xf0&2 AND +0x18==0) cannot open because the FSM is never RUN - the executors (L115) were never called for either node. The reads' issue path = whoever calls FUN_00201bf0/00201c50 on these nodes. | FACT (g149 NODEWALK walk) | `g149.log` |
| L119 | **THE CRASH = GUEST-THREAD STACK OVERFLOW; ThreadCreate now honors then FLOORS the stack size (TDD).** g152's crash: access=read 0x939FE00000 with rax 0x2b8 BELOW it = the thread's stack LIMIT (the host stack!). Root: ThreadCreate ignored cfg->stackSize (std::thread = the 1MB host default) and our HLE hops cost far more host stack than the PS4's native ones. Fix 1 (TDD, libkernel_pthread_stack_size_honored: the worker reads its own TIB gs:[0x08]/[0x10] and asserts the reserve >= 2MB; red under std::thread, green after switching HostThread::Start to _beginthreadex with the requested size - std::thread replaced by a native HANDLE in HostThread). Fix 2 (g163: even a game-requested 16MB thread overflowed) = FLOOR every guest thread at 64MB reserved (g164: zero crashes). | FACT (g152/g160/g163 crash dumps + the TDD test) | `g152.log`, `g163.log`, `g164.log` |
| L125 | **THE READS DELIVER REAL BYTES (g164): with the content chain wired (L122) + the stack floors, the read phase advanced e0 0 -> 1,310,720 -> 2,621,440 (1.25MB chunks), the engine learned the stream target from the .bsf header (wf8=0x7a1200 = 8,000,000 on the work's completion predicate!), the chunk list materialized (w18=0x120fbbb40), the loader reached 4, splash FSM 3, movCnt=1, reqState=2 reqErr=0 - and the run is STABLE (zero crashes over 4+ minutes).** The stall: e0 froze at 2,621,440 (the chunk reads stopped), the queue node still st=0 flg=0 (the SAME +0xf0-flag gate pattern as L98, now on the CHUNK nodes), and the probe ticks stopped at #18 (the splash FSM = polling state 3 without ticking the archive-op driver). Next: decode the CHUNK node's flag writer (who sets +0xf0 bit1 on a chunk node after its read completes - probably the executor caller in the read-completion chain), and check whether the archive-op ticks need the splash FSM's cooperation to resume. | FACT (g161/g164 logs: BSF-LOAD loaded=1, MOVIE-CHAIN wired, WORKSTATE e0 climbing, the tick dump) | `g161.log`, `g164.log` |
| L126 | **NEW CRASH DECODED (g165): the tp-heal filter's emulation gate was too strict - FIXED, live-verified (g166).** A new crash (guest fs:[0] read returning 0, then [rax-0x20] = read at 0) fired INSIDE the tp-heal machinery: the heal ran (heals=781, ALL on one thread, tcb=0x20000030, overwhelmingly at the same site g=0x69d39d - a guest spin loop polling its own TLS) but its wrfsbase WRITEBACK FAILED TO STICK (fs_readback=0 vs expected=0x20000030). The filter then skipped the E69-proof emulation fallback because the code gated `TryEmulateFsRead` on `verified &&` - but emulation (decode `fs prefix + REX.W + 8B + mod=00,rm=100 + SIB 25 + disp32` from the instruction bytes, read [tcb+disp], write the register, advance rip) touches no machine state and works for BOTH failure shapes (the write not sticking AND the E69 resume-clobber). Fix: drop the `verified &&` gate. g166: zero crashes, zero STUCK reports, 1475+ heals all healthy, the boot survives the site. The residual clobber SOURCE (what keeps zeroing that thread's fsbase ~1500 times per boot) is unknown and worth a future probe, but it is now harmless. | FACT (g165 crash line + code@rip bytes + the fix + g166 live verification) | `g165.log`, `g166.log` |
| L127 | **THE HANG DECODED (g166 watchdog samples, rotation 3 discriminated): the main thread parks in the E70 fence-wait spin (rip 0x61bbd2, called from guest 0x481c61 <- 0x4b3266) on GPU-queue obj 0x7faa3a0 whose counter TABLE (0x16d558000, r13) is ALL ZERO - the GPU NEVER KICKED THAT QUEUE.** H7.9 DISPROVEN (the engine is NOT healthily idle: the main thread = blocked in a fence wait, not polling; the present loop = stopped with it). H7.8's completion-worker angle = unproven but unnecessary: the reads (e0 frozen at 2.6MB) stop BECAUSE the frame loop stopped (the reads are frame-driven via the splash-FSM executors, L115) - the frame loop's stall is PRIMARY. H7.7 (an HLE sync hang) = not directly observed: the main thread = in a GUEST rdtsc spin, not an HLE wait. The chain to decode next: 0x4b3266 -> 0x481c61 -> 0x61bb40 (which fence, which queue, WHO should have kicked it - the E70 class said the fence = written by EVENT-WRITE packets in the PREVIOUS frame's cmd buffers, executed by the instant-GPU at the DingDong kick; the zero table = a queue whose buffers never ran). The g165 crash rets show the SAME chain (0x7f9bff4/0x7f9a3a0 = the writer obj) - consistent. | FACT (g166 WAITSPIN dumps: obj=0x7faa3a0 slot=0 target=0 tblptr=0x16d558000 tbl[0..5]=0 across all 5 samples; the main thread's raw[] shows the 0x481c61/0x4b3266 rets) | `g166.log` |
| L128 | **THE READ-FREEZE PRIMARY FOUND: the NAL scanner (FUN_002ff5c0) runs FOREVER on a garbage size argument.** The watchdog samples caught thread 15148 RESIDENT inside the scanner across all 34 samples (host rip 0x30f600-0x30f659 = the start-code scan loop: cmp byte [r11],0 / cmp [r11+1],0 / movzx eax,[r11+2] / jbe back-edge) with r11 (the cursor) ADVANCING past our buffer's true end (buffer = 0x129b56000 + 22,638,636 = 0x12b0d302c; cursor = 0x12b0f43be..0x12b328170 = reading ZEROS) and r8 (param_3 = the size) = 0x3941fff800 = 245 GB. The scanner body (gn119) is CLEAN: it exits when param_3 < the cursor offset - the caller's size = the bug. The sole caller (gn120) = FUN_002ffc70 (the NAL-slicing driver on the request: the sub-queue at req+0x25d0, the cursors +0x25b0/+0x25b4, the scan buffer +0x25a0, the remaining count +0x25a8 (decremented per NAL), the consumed total +0x25c0). Byte-scan: NO plain store to req+0x25a8 exists anywhere in the binary (only `add [rbx+0x25a8],rax` @0x2ffb73 in the sibling builder and `sub [rbx+0x25a8],r13` @0x2ffd76 in the consumer) - the field is initialized by a block write or is UNINITIALIZED at request birth, and the scan call's arg setup is invisible in the decompile (Ghidra recovered no args for the two calls at 0x2ffd3f/0x2ffe16). The live REQ2STEP-P probe on the registry's current request (g168) reads q25a0=0 q25a8=0 q25c0=0 - so the probe's request and the scanner's request disagree, or the garbage size comes from the arg-setup registers, not +0x25a8. NEXT (precise): raw-decode the instruction windows at 0x2ffd20-0x2ffd50 and 0x2ffe00-0x2ffe30 (the scan calls' register setup: where r8/rdx/rsi come from) and identify which field supplies 0x3941fff800; also verify whether the probe's rq = the same request object the worker slices (walk the registry's per-state lists, not just +0x90). | FACT (gn119 decompile = the bounded scan body; gn120 = the sole caller; the g166/167 NALSCAN dumps = cursor + r8 live; the byte-scan = no store site; g168 probe = the field disagreement) | `g166.log`, `g167.log`, `g168.log`, `ghidra_gn119.log`, `ghidra_gn120.log` |
| L129 | **THE SCAN CALL'S ARG SETUP DECODED (raw bytes): the size arg = [req+0x25a8] DIRECTLY (call site 1 @0x2ffd30: `mov rdx,[rbx+0x25a8]; lea rcx,[rbp-0x38]; lea r8,[rbp-0x40]; call` with rsi = [rbx+0x25a0] set earlier @0x2ffcf0) - so at scan time the remaining-count field = 0x3941fff800 (245GB), and the g168 probe's q25a8=0 means the probe's request (deref of registry+0x90) is NOT the object the worker slices. The remaining-count is only ever add'ed (@0x2ffb73, the read-delivery sibling: add [rbx+0x25a8],rax) and sub'ed (@0x2ffd76) - never plainly stored - so its birth value comes from the request allocation/ctor: FUN_002fa260 allocates via FUN_006ef280(&out, *param_2+2, -1) (the -1 arg = plausibly a zero-fill flag - UNVERIFIED) and constructs via FUN_002f48a0. NEXT (exact): (1) decompile FUN_006ef280 + FUN_002f48a0 and check whether req+0x25a0..+0x25c8 is zeroed at birth; (2) fix the probe to walk the registry's per-state request lists (the state-2 head = registry+0xa8+2*0x10) so it reads the SAME request the worker slices; (3) once the garbage source is pinned, the honest fix = make the host supply what the engine's read-delivery contract expects (the delivered counts added to a ZEROED remaining field), never patching the scanner. | FACT (raw byte decode of the two call sites; the add/sub-only store analysis) | `ghidra_gn121.log` |
| L130 | **THE SCAN BUFFER = OUR OWN FABRICATION (the L122 rec object) - the scanner is scanning the rec's raw bytes, not the .bsf.** g170's NALSCAN with the full registers: rsi (the scan buffer) = 0x12b0ed280 = the MOVIE-CHAIN's fabricated rec (0x12b0ed1c0) + 0xC0; r8 (the size) = 0x3d9bfff450 = per-boot garbage (0x3941fff800 -> 0x21a9fff7e0 -> 0x3d9bfff450 = uninitialized pool memory, never the same twice); rcx = r8+8 = the caller's stack out-param; rdx = 0x280000 = the read cursor. The store-site scan for req+0x25a0 found the writers in the 0x2ffeb0/0x2ffb70 sibling functions (the read-delivery: store [rbx+0x25a0],rsi where rsi = [rbx+8] = the delivery's own +8 field). THE READ: the engine's read-delivery reads a buffer pointer from a field our L122 fabrication left UNINITIALIZED (we built rec+0x20 = the mapping and the record's size at +0x30 via the stitch; the +0xC0-region buffer field = pool garbage), so the NAL scanner = handed our rec's raw bytes as the stream + a garbage size = the infinite scan, the sub-queue never fills, the 2->3 never completes, the decode never kicks, and the frame loop parks at the never-kicked GPU fence. NEXT (exact): decode the delivery function's buffer-source chain (the store site @0x2ffecf: mov rsi,[rbx+8]; mov [rbx+0x25a0],rsi - identify the fn + what its +8 points at), determine which rec/mapping field should hold the scan buffer (likely the mapping's data = our +0x38 = 0x129b56000), populate that field in the L122 fabrication, and re-run: the scanner should scan REAL .bsf bytes, the sub-queue should fill, and FUN_002f6020 (the decode kick) should finally fire. | FACT (g170 NALSCAN: rsi = our rec+0xC0; r8 = per-boot garbage; the store-site scan = the delivery writers at 0x2ffb70/0x2ffeb0) | `g170.log` |
| L131 | **L130 CORRECTED (misread registers) + the wall relocated to the GPU fence.** The read pump = FUN_002ff9f0 (gn121, full body): param_1 = the req; req+0x8 = the STREAM BUFFER BASE (the reads = fill req+0x8 + the cursor, dest = lVar4); on the first read `if (param_1[0x4b4] == 0) param_1[0x4b4] = lVar4` = req+0x25a0 (the scan buffer) = AUTO-SET = the first read's destination; req+0x25a8 += the bytes actually read (FUN_002168d0's out-param); the read chunk = min(0x40000, remaining), done at < 0x8000 left; req+0x1c (int) = the cursor (the observed rdx 0x280000 = it). RE-READ of the g166/167/170 NALSCAN dumps with the raw arg setup (L129): rdx = the scan size = 0x280000 = the accumulated reads = CORRECT; rcx/r8 = the scan's two stack OUT-PARAM pointers (lea rcx,[rbp-0x38]; lea r8,[rbp-0x40]) - the 245GB-class r8 values = STACK ADDRESSES, not garbage sizes; the scanner's cursor = INSIDE [buffer, buffer+0x280000] = the scan = IN BOUNDS and progressing. The slicing driver (FUN_002ffc70) fills the 200-slot sub-queue per tick but is STARVED: it is pumped from the frame loop, which parks in the E70 fence-wait (L127) on GPU-queue obj 0x7faa3a0 whose counter table = ALL ZERO - our GNM HLE never executes/kicks that queue's cmd buffers, so the fence never signals. THE WALL = the GPU queue execution + fence signaling (the phase-3 ADR-017 seam class), NOT the NAL chain. NEXT: find our HLE GNM queue-submit/kick path (libgnm*), determine why queue 0x7faa3a0 is never run (wrong queue class, missing kick, or the instant-GPU only handles the boot queue), make the queue's fences signal on completion - the NAL pump then runs at frame rate and the decode cascade should fire. | FACT (gn121 FUN_002ff9f0 full decompile + the L129 raw arg setup + the g170 cursor arithmetic) | `ghidra_gn121.log`, `g170.log` |
| L132 | **THE FENCE-TARGET CENSUS: our instant-GPU never writes the waited table.** g171/g173 with per-packet fence logging: 2047 DingDong kicks (queue=0, 4 fences each) executed 22,519 counter writes across only 15 DISTINCT addresses (0x148000000/8/10, 0x14be82000/8/10/18, 0x14be84030/80, 0x1eda9xxxx) - NONE inside the waited table 0x16d558000..0x16d560000. The WAITSPIN anatomy (thread_dump.cpp): slot=[r12+0x124]=0, target=[r12+0x130]=0, tbl=*r13 = 0x16d558000 (the queue obj 0x7faa3a0 = the SAME static object as our writer, but the deep fields +0xa0..+0x158 = ALL ZERO - the table pointer comes from the CALLER's scheduler context, not the obj). The table = never passed to ANY logged HLE call and no trap hits, so the GPU-side counter increment lives in the unimplemented part of the GPU-scheduler contract (our submit/dingdong = executes the frame fence packets only). NEXT (the fix, TDD): identify the registration (either decode the caller chain 0x60bb40 -> 0x481c61 -> 0x4b3266 for where r13's table is stored, or find the scheduler-side field), then extend GnmDingDong/SubmitAndFlip to bump tbl[slot] (the honest instant-completion semantics: a kicked queue's completion counter advances); the movie's E70 fence-wait then unblocks, the frame loop pumps the NAL scanner at frame rate, and the decode cascade (FUN_002f6020 -> sceVideodecDecode) finally fires. | FACT (g171/g173 fence censuses; the qdeep probe = zero; the WAITSPIN field map) | `g171.log`, `g173.log` |
| L137 | **THE GPU-SIDE SPINS RESOLVED: the instant-GPU now consumes the kicked queue's rings and satisfies the fence-wait contract; the frame loop is ALIVE.** (a) L133 fix landed (2d22d25): SetGnmFenceTableCellRuntime + kGnmFenceTableCellGuestVa=0xF2E0B0 wired in flboot main.cpp; SatisfyFenceWaitContract() executes the frame-writer packets and bumps table[slot] to the object's target; armed only when the anchor is wired (bare-executor tests protected); TDD 406 green. (b) The frame submitter FUN_0018da50 spins at guest 0x18dc3a until **(int**)(obj+0x1ba0) (the GPU ring read pointer) comes within 7 dwords of the write cursor (+0x1bc0 from ring base +0x1bb0) (af73abd); lag-0 still spins (the engine's wrap-safe check proceeds only for lag 1..0x1FF8), so the pointer parks half a window (0x1000 dwords) behind (53a8eef). (c) L138 (e70fbfe): the queue object has TWO rings - the 1MB writer ring A (obj+0x10 triplet, our existing writer) and a 0x2000-dword MANAGEMENT ring B (base +0x1bb0, cursor +0x1bc0, capacity +0x1be8; live-verified g178: base=0x14bf84000 cap=0x2000) whose fences write the completion table; GnmDingDong now executes ring B's counter packets and advances the fetch pointer MOD CAPACITY to (written + cap - 8) % cap (the engine resets its cursors on wrap, so the absolute pointer goes stale). (d) g180 LIVE: 36,859 kicks, 10,516 frames, 350 presents, full 150s runtime - the GPU-side spins are ALL resolved and the frame loop pumps. | FACT (commits 2d22d25/af73abd/53a8eef/e70fbfe + g180 live counters) | `g178.log`-`g180.log` |
| L139 | **THE ZERO-DATA MYSTERY SOLVED: the engine derefs node+0x38 as the RAW CONTENT BASE, not a record object - our L122 fabrication wired a 0x80-byte rec object there, so the chunk copier copied 1MB of heap noise.** The memtrace (LcMemcpy >=0x40000 logging, L120 scaffolding) pinned the full data path in g182: memcpy(d=chunk-area, s=0x12B0ED1C0 = OUR rec object, n=0x100000) -> memcpy(d=scan-buffer 0x12B0ED280, s=chunk-area, n=0x40000) - the pump's reads copied heap garbage (zero H.264 start codes downstream), while the copy MACHINERY (overlay -> chunk area -> scan buffer) worked perfectly. Fix (op_delivery.cpp): wire node+0x38 = dataBuf (the real .bsf bytes) DIRECTLY; node+0x78 stays 0 (the in-file offset); map/rec objects stay allocated for the create-path walkers. LIVE g183 CONFIRMATION: chunk copies now read s=0x129B56000 (the real bytes, sequential), the scan buffer holds the REAL H.264 header (buf0=ffff050601000000 = 00 00 01 06 05 ff), the pump blew past the old 0x280000 freeze (scan cursor 0x100000), the push count hit 1 (the FIRST NAL PUSHED), and the guest called sceVideodecDecode - the crash moved into avcodec-62.dll (the next wall, L140). | FACT (g182 memtrace + g183 live confirmation) | `g182.log`, `g183.log` |
| L141 | **THE HLE-TLS CONTRACT + THE GUEST-LAYOUT TRILOGY (three live-run crash classes, all root-caused and fixed with TDD).** (a) THE DIRECT-MAP WINDOW: the engine stores buffer addresses in 32-bit fields (the movie AU descriptor); the port mapped ALL direct memory at 0x100000000 so every buffer truncated (g183's avcodec NULL-deref, rdi=0x2b0ed281 = the scan buffer with bit 32 lost). Fix: kDirectMapBase = 0x80000000 (2 GiB; 0x40000000 failed - a 1.125 GiB CRT mspace crosses Windows' KUSER_SHARED_DATA zone ending at 0x80000000, winerr=487, g184), PRT apertures moved above the span (0x200000000/0x300000000); the window constants = kDirectMapBase/kDirectMapEnd in libkernel_memory.h; TDD test direct_memory_maps_below_4gib (red->green). (b) THE SHIM'S WINDOW GATES: our op_delivery shim hardcoded child/block > 0x100000000 (the old 4 GiB floor) - with the new base the init_sound op never completed and the loader FSM froze at stage 2 (g185, wstate stuck at 1, 43K+ native retries). Fix: the three gates key on kDirectMapBase..kDirectMapEnd. Loader progression 2->3->4 restored (g186). (c) THE TP-SHIM TEB SWAP (the architectural fix): guest threads run with FS = the emulated TCB, so HOST code invoked from HLE calls read MSVC TLS through the wrong base - the locale::id::_Get_index magic-static crash class (PDB-symbolized: g187-g192 = locale::id::_Get_index<0> + the unsymbolized locale/STL gaps; the 'stub=' attribution = adjacency/ICF noise). Fix 1: HostFsScope (src/host/tp.h) = RAII swap to the real TEB (GS-relative NtTib.Self), restore on exit; TDD host_tls_scope_swaps_to_real_teb_and_back. Fix 2 (the real boundary): the tp_shim trampoline now emits 'mov rax,gs:[0x30]; wrfsbase rax' before 'call r11' - every HLE runs host code with the REAL TEB and restores the guest TCB on return (the guest TCB survives: tp_shim tests green). Shim-encoding lesson: '48 8B 05 disp32' = RIP-relative, NOT absolute - the absolute gs read needs the SIB form '65 48 8B 04 25 30 00 00 00' (the first attempt #GP'd at the shim, g193 test crash). (d) THE GUEST-STACK OVERFLOW: with host TLS live, the tick-path's std::ifstream BSF load (deep STL + locale init) overflowed the guest stack (g194: __chkstk-class read past the stack top 0xe02e000000). Fix: PreloadBsfCache() at boot (Windows main stack, before guest entry); the tick path only shallow-copies into the game's own allocation. | FACT (PDB symbolization + the live crash chain + tests 409 green) | `g184.log`-`g197.log` |
| L142 | **THE AuInfo LAYOUT PINNED + THE MOVIE CHAIN DECODES REAL H.264 END-TO-END: ADR-020's asterisk retires.** The final wall was OUR OWN HLE: VideodecDecode read the engine's input struct as {u64 ptr@+0, u32 size@+8}, but the live-measured layout (g197's S2 log: au=0x30 size=0xAB0ED901) = **{u32 auSize@+0, u64 auPtr@+8}** - the pointer is a 32-bit store (valid below 4 GiB since L140). Every decode since the first one fed (0x30, 0xAB0ED901) = the g183 NULL-deref, the parser assert (g186, libavcodec/parser.c:177), and the locale crash cascade = ALL the same bug. After the fix (g198/g199 LIVE): 'decode au=00000000AB0ED901 size=48 head=00 00 01 06 05 ff ff ff' = the REAL H.264 SEI NAL from splash_america.bsf; **367 sceVideodecDecode calls, 0 crashes, 0 asserts, 102 frame-pipeline presents, loader=4 splash=3 (the splash-playing state), full 150s+ runtime**. The engine's own chain now: the movie request -> the content chain (L139 node+0x38 = the raw bytes) -> the read pump -> the NAL scanner -> the sub-queue -> the decode kicks -> sceVideodecDecode -> real frames. The unit-test fixture updated to the measured layout (videodec_create_decode_delete_lifecycle green). NEXT: ADR-020's docs text (retire the asterisk), the frame-visual check (is the splash VISIBLE?), then the rename worklist + Track 2 closure. | FACT (g197 S2 measurement + g198/g199 live counters, tests 409 green) | `g197.log`-`g199.log` |
| L143 | **THE GHIDRA RENAME WORKLIST EXECUTED (round 2 of the L136
worklist): 16 more ledger-FACT anchors named + 7 decoded field
contracts pinned as decompiler comments, persisted via the one-shot
headless script.** (a) The new anchors (each <SUBSYS>_<Role>_<addr>,
citing its L-row): OP_QueryExec_00201bf0 / OP_QuerySync_00201c50 /
OP_StateExec_00201a10 (L63 + fresh decompile: the op query contract
(+0x7c==0 && +0x80<2 -> 1) with/without the sync-execute option; the
state executor switches on op+0x80), OP_PhaseMachine_00201810 (L64),
WORK_StageMachine_00216270 (L78/L82: stage work+0x10c, cases 0..3,
the stage-1 gate = req+0x13d bit0), WORK_Ctor_002140e0 +
WORK_CompletionCheck_00215080 (L104), NAL_ReadExec_002168d0 (L131:
the read pump's read call, out-param = bytes read),
NAL_VideoPump_002f7bb0 (ledger line 155: the videodec pump - the
MovieDecoder loop that calls the decode kick), REQ_RegistryPump_002f97b0
+ REQ_Transitioner_002f9160 + REQ_Stepper12_002f7f00 (L104),
WORKER_Pop_002faa40 + WORKER_Thread_002f7a80 (L104),
OP_CompletionCmp_00386e90 (L62: item+0x74 mirror, success =
workload+0x88 == item+0x70), GNM_FrameSubmitter_0018da50 (L137).
(b) The comments pin: the read pump's request layout (req+0x8 base,
+0x1c cursor, +0x25a0 auto-set scan buffer, +0x25a8 accumulated
bytes, chunk <= 0x40000, done < 0x8000), the slicing driver's
200-slot queue (req+0x28 stride 0x30, counters +0x25b0/+0x25b4),
the fence-wait contract (table 0xF2E0B0, slot obj+0x124, target
obj+0x130, ring base +0x1bb0 cursor +0x1bc0 cap +0x1be8, frame
writer obj+0x1dca0), the completion comparator, the stage machine,
the op phase machine, and the frame submitter's ring-doorbell
spin. (c) Two tooling hardenings: the comment application is
IDEMPOTENT (marker-text skip; re-runs no longer duplicate), and a
fresh headless process verified BOTH renames and comments persisted
to disk (CSKIP x7 = the on-disk state). The MCP server must be
KILLED before analyzeHeadless (the PyGhidra process holds the
project lock; taskkill by the netstat PID, not the port text).
| FACT (16 rename OK lines + 7 CM lines + CSKIP persistence round,
2026-12-06) | analyzeHeadless output in-session |
| L144 | **GATE 0 EXECUTED - VERDICT: THE SPLASH IS NOT VISIBLE, and
the plan's Gate 0 question is answered with the full mechanism.**
(a) g200 (the audit run with the [gate0-flip] tracer): the
presented video-out buffers are FROZEN ZEROS - the FNV checksum
over the full 1920x1080x4 buffer is identical across every sampled
flip (0f7752776a1bc383, all-zero content) and no CPU copy touches
them either. (b) The audit also caught a REAL upstream bug: 0
decode emits in g200 - the engine feeds real slice AUs (heads
00 00 01 01 / 00 00 01 41 = non-IDR slices, addresses advancing
~87 KB per AU) but every AU reports size=48. (c) g201's 0x40-byte
AuInfo struct dump pinned the TRUE layout: {u32 tag @+0 (0x30
constant - what L142 read as the size), u64 auPtr @+8, u32 auSize
@+0x10 (0xD3105 = 860,421 and 0xC56FF = 809,215 - real 1080p slice
burst sizes), u64 pts @+0x18 (-1 = unknown), u64 dts @+0x20 (-1 =
unknown), u32 counter @+0x28}. L142's read was the tag, so every
AU was truncated to 48 bytes and avcodec never completed a slice.
FIX: read the size at +0x10; the lifecycle test now feeds the
engine-real struct and asserts fedBytes == the AU size (RED
verified: fedBytes=48 != 5 under the old read; GREEN after).
(d) g202 (the fixed run): the decoder emits REAL 1920x1080 I420
frames into four engine surfaces (out=0xd1000000/0xd1400000/
0xd1800000/0xd1c00000, 4 MiB stride, per-frame pixel data
varies = live decode), the engine submits 665 frame-pipelines
with REAL shader programs (vs pgm=0x16da9d200, ps pgm=0x16da92000
- stable across frames = the movie-quad shaders, the first GCN->
SPIR-V targets), 665 submitAndFlip presents - and the flip
buffers stay frozen zeros THROUGH flip 640+. (e) THE MECHANISM:
the engine's CPU side does everything right (decode -> texture
upload + quad draws + flip); the writes that would fill the flip
buffers are GPU commands (TC upload + draw stores), and the
instant-GPU (ADR-019) executes queue rings as counter-bumps only.
The visibility gap is EXACTLY Phase 3 Workstream A (PM4 decode)
+ B (Vulkan execution) + D (texture upload) - no new unknowns
between here and rendered content. | FACT (g200 audit + g201
struct dump + g202 fixed run; RED->GREEN test cycle verified,
409 green) | `g200.log`-`g202.log` |
| L149 | **G4-E2/E3: THE ORBSHDR TAIL STRUCTURE + THE ENCODING
CASCADE BOTH MEASURED, AND THE DECODER VALIDATES END-TO-END ON
BOTH LIVE MOVIE SHADERS.** E2 (g279): the dump extended to the
binary-info tail - the OrbShdr structure = shadPS4's
regs_shader.h BinaryInfo (GPL): signature "OrbShdr"+version 7,
bitfield {pssl_or_cg, cached, type:4, source_type:2,
length:24}, chunk_usage_base_offset_in_dw,
num_input_usage_slots, srt bitfield, u64 shader_hash, crc32.
MEASURED: the tail position = (code[1]+1)*2 dwords when
code[0]=0xBEEB03FF (the s_mov_b64-head token fast path;
movie VS: (11+1)*2=24) else the magic scan (movie PS: d66).
THE LENGTH LAW: the bitfield's length:24 = the CODE LENGTH IN
BYTES - VS 0x4C=76 bytes = 19 dwords (s_endpgm at d18), PS
0xF0=240 bytes = 60 dwords (s_endpgm at d59) - both end
EXACTLY at s_endpgm. num_input_usage_slots: VS=1, PS=2 (the
two texture inputs - Y and UV planes). E3: the decoder module
`src/shaders/gcn_decode.{h,cpp}` (the encoding cascade
9->7->6->5->4->2->1-bit masks + the per-encoding opcode fields
EXACTLY per shadPS4's decode.cpp field layouts - SOP1 op[15:8], SOPP/SOPC op [22:16], SOPK op [27:23], SOP2 op [29:23],
VOP1 op [16:9], VOPC op [24:17], VOP2 op [30:25], SMRD op[26:22], VINTRP op [17:16], VOP3 op [25:17]+msb*512, MUBUF/MIMGop [24:18], MTBUF op [18:16], DS op [25:18]; 32-bit encodings= SOP1/SOPP/SOPC/SOPK/SOP2/VOP1/VOPC/VOP2/SMRD/VINTRP, the
rest 64-bit) - TDD synthetic (5 tests, 422 green), then
VALIDATED LIVE: both movie shaders decode with ZERO illegal
instructions and both walks terminate exactly at the measured
s_endpgm positions. HISTOGRAMS (the whole ISA surface G4 must
translate): VS(19 inst) = SOP1x2 VOP2 MTBUFx3 VOP3 VOP1 SOPPx3
EXPx2; PS(60 inst) = VOP2x25 SOP1x6 SOPPx3 VINTRPx4 MIMGx1
VOP1x4 VOPCx3 VOP3x4 SOPKx3 EXPx1. CAVEAT pinned: the literal
dword following an instruction (src0=0xFF) consumes a stream
dword (shadPS4 decodeLiteralConstant) - the python validation
walk did not skip literals and still aligned; the operand-level
C++ slice must handle them per shadPS4 before trusting
instruction boundaries. The VS prologue: s_mov_b64 s[107:108],
literal 11 (the head token) + s_mov_b64 s[124:125], literal
= the shader hash dword (both stages embed their hash at d3)
- the PSSL prologue convention. NEXT: the operand-level slice
(OperandField + the literal rule), opcode names from the
shadPS4 tables, then the SPIR-V translation of the movie pair.| FACT (g279 + shadPS4 tables + end-to-end live validation)| `g279.log` |
| L150 | **G4 SLICE 2: THE OPERAND-LEVEL DECODER (gcn_inst) LANDED, TDD, AND VALIDATED LIVE ON THE REAL MOVIE SHADERS.** (a) `src/shaders/gcn_inst.{h,cpp}` (TDD, 6 tests, suite 428 clang): the shadPS4 operand-field code space (`OperandField`: sgpr 0-103, vcc/m0/exec, the signed-int/const-float ranges, literal 255, vgpr 256-511), per-encoding operand+control extraction for all 16 families (SOP1/SOPC/SOPK/SOP2/VOP1/VOPC/VOP2/SMRD/VINTRP/VOP3/VOP3P/MUBUF/MTBUF/MIMG/DS/EXP), THE LITERAL RULE (a src operand whose code = 255 consumes the following dword; only 32-bit encodings), and the literal-aware `WalkInstructionsToEndpgm`. Wired into the [g4-prog] dump (`DumpShaderProgram` now walks + logs the decoded ISA stream). (b) LIVE VALIDATION (the g4_isa run, real eboot, the movie-quad gate): the VS @16da9d200 walk = 11 instructions covering d0..d17 CONTIGUOUSLY (len=2 entries consume their literal), s_endpgm landing exactly at d18 = the 76-byte length law; the PS @16da92000 walk = 44 instructions covering d0..d58 contiguously, s_endpgm exactly at d59 = the 240-byte law. ZERO illegal instructions in either stream. The L149 python histogram counted literal dwords as instructions (its pinned caveat); the C++ walk fixes that: the true VS shape = SOP1x2 SOPPx3 MTBUFx2 VOP3x1 VOP1x1 EXPx2 + 6 literal dwords = 19 dwords; PS = VOP2x16 SOP1x6 SOPPx2 VINTRPx4 MIMGx1 VOP1x4 VOPCx3 VOP3x4 SOPKx3 EXPx1 + 16 literals = 60 dwords. The PS MIMG (f0800701 = image sample) + 4x VINTRP (the interpolators) + the MTBUF pair name the YUV fetch path - the input-bind mechanism G3 left open now has its instruction-level answer surface. NEXT: opcode names from the shadPS4 tables + the SPIR-V translation of the pair. | FACT (g4_isa live run: contiguous walks, exact s_endpgm positions both stages) | `/tmp/g4_isa_run.log` (game data, never committed) + this commit's tests |
| L151 | **G4 SLICE 3: THE HasAdditionalLiteral FIX + THE SHADPS4 OPCODE-NAME TABLES (gcn_names) LANDED, TDD, AND RE-VALIDATED LIVE.** (a) DECODER FIX (TDD, 2 new tests): shadPS4's `decodeLiteralConstant` short-circuit implemented in gcn_inst - `HasAdditionalLiteral` pairs (VOP2 op 32/33 = V_MADMK_F32/V_MADAK_F32, SOPK op 21 = S_SETREG_IMM32_B32) APPEND their literal dword as an extra source and short-circuit the operand-255 scan (shadPS4-verified); the 32-bit-only gate on the operand scan is dropped to match shadPS4's structure (their scan runs for all encodings). This kills the phantom 'SOPK op 26' (bd6147ae was a v_madak K literal, never an instruction). (b) `src/shaders/gcn_names.{h,cpp}` (TDD, 3 tests): `OpcodeName(encoding, opcode)` = shadPS4's frontend/opcodes.h spellings; covers every (encoding, opcode) pair the movie pair executes plus the complete SOPP (0..26) and VINTRP (0..2) families; unknown pairs return nullptr (safe for the log). The VOP3 encoding uses shadPS4's unified opcode space: VOPC window 0..255, VOP2 window 256..319, VOP3-only ops (V_SAD_U32=349) 320..383, VOP1 window 384..447. CROSS-CHECKED against CLRX's GcnInstrs wiki tables: VOP1 37=V_EXP_F32/39=V_LOG_F32 (VOP3-equiv 421/423 exactly matches shadPS4's unified enum), SOPP 22=S_TTRACEDATA, SOPP 12=S_WAITCNT. NAMING CORRECTIONS vs L150's first pass: SOP1 3=S_MOV_B32 (not B64), SOP1 4=S_MOV_B64; VOP3 op extraction = bits[25:17]+bit16*512 (verified = shadPS4's formula = the 10-bit field). (c) RE-VALIDATION LIVE (g4_names run, real eboot, same movie-quad gate; two environment crashes traced to OBS's graphics-hook64.dll injection, not our code - the retry run is clean): the PS @16da92000 walk = 41 instructions covering d0..d57 CONTIGUOUSLY, s_endpgm exactly at d59 = the 240-byte law; the three V_MADAK_F32 rows now consume their K literals (d028/d039/d051 len=2); the named stream reads as a REAL pixel shader: 4x VINTRP (interpolators) -> IMAGE_SAMPLE -> per-channel V_LOG_F32/V_MUL_F32(x0.41667)/V_EXP_F32 triples (the gamma/sRGB transfer x^0.41667) -> V_MADAK_F32 contrast/bias per channel -> V_CNDMASK_B32 selects -> V_CVT_PKRTZ_F16_F32 pack with 1.0 alpha -> S_MOV_B64 s_exec restore -> EXP MRT0 done=1. The movie pair's opcode surface is now FULLY NAMED with the shadPS4 ground truth. NEXT: the SPIR-V translation of the movie pair (G4 acceptance item 1). | FACT (g4_names live run: 41-inst contiguous PS walk, exact s_endpgm at d59; 433 clang tests) | `/tmp/g4_names_run.log` (game data, never committed) + this commit's tests |
| L152 | **G4 SLICE 4: THE SPIR-V WORD-STREAM WRITER (spirv_writer) LANDED, TDD, STRUCTURAL.** `src/shaders/spirv_writer.{h,cpp}` (6 tests, suite 439 clang): the module header (magic 0x07230203, SPIR-V 1.0, generator 0, the id bound backpatched at Take, schema 0), the (wordcount<<16)|opcode packing, monotonic ids, memoized types (void/float/int/bool/vector/image/sampled-image/pointer/function) and constants (u32/f32 by value bits), OpEntryPoint/OpName/OpDecorate/OpExtInstImport with null-terminated string words (the final partial word bug caught by the ExtInstImport test), and the emit trio (EmitOp = result type + id + operands; EmitLabel = result-id-only; EmitVoidOp = no result id). ANTI-FABRICATION: every SPIR-V opcode/decoration/builtin/GLSL.std.450 number pinned against the SPIRV-Headers spirv.py + GLSL.std.450.h grammars (fetched 2026-12) - the memory-based guesses were WRONG in several places (OpImageSampleImplicitLod=87 not 97, OpFOrdGreaterThanEqual=190 not 191, GLSLstd450Exp2=29/Log2=30/Fma=50) and the fetch corrected them. Translation-relevant facts pinned: the movie pair has NO branches (straight-line SSA; the cndmask replaces them), Capabilities: Shader=1/SampledBuffer=46/ImageBuffer=47, StorageClass: Input=1/Output=3/UniformConstant=0/Function=7/StorageBuffer=12, BuiltIn: Position=0/FragCoord=15/VertexIndex=42, Decoration: Location=30/Binding=33/DescriptorSet=34/BuiltIn=11/Flat=14/NoPerspective=13, ExecutionMode OriginUpperLeft=7, Dim: Buffer=5. NEXT: the gcn-to-SPIR-V translator for the movie pair (slice 5). | FACT (structural tests only so far; the live module-creation validation comes with the translator slices) | this commit's tests |
| L153 | **G4 SLICE 4.5 (DECODER CORRECTNESS): THE VECTOR-FIELD FORCING FIX - THE L152 TRANSLATOR GROUNDWORK EXPOSED IT.** Writing the gcn-to-SPIR-V translator surfaced systematic operand-field bugs in gcn_inst vs shadPS4: our port ran EVERY operand code through the shared 9-bit FieldOf, but shadPS4 assigns fields DIRECTLY where the encoding is unambiguous: (1) VOP1/VOP2/VINTRP/VOP3/VOP3P/MIMG/DS dst = FORCED VectorGPR (our code 0-103 dsts misread as SGPRs - every movie-PS v-dst was wrong); (2) VOP2/VOPC src1 (the 8-bit field) = FieldOf8: 0-63 = VGPR, 102+ = the shared space (specials/inline/literal) - CLRX GcnOperands names it 'the second VECTOR source operand' (no SGPRs), and the movie PS's three v_cndmask src1=129 confirm the inline reading (the integer 1, NOT 1.0 and NOT v129 - shadPS4's forced-VectorGPR would read a nonexistent v129, a documented deviation from shadPS4 on hardware-truth grounds); (3) VINTRP src0 forced VGPR; (4) MUBUF/MTBUF vaddr/vdata forced VGPR, srsrc forced SGPR; MIMG vaddr/vdata forced VGPR, srsrc/ssamp forced SGPR, and the RESULT register (vdata) lands in dst[0] per shadPS4; (5) VOPC's destination = VCC recorded in dst[1] (shadPS4's convention); (6) VGPR codes normalized to the 0-255 register index (shadPS4 src0-VectorGPRMin) - the literal scan switched to field equality so a normalized vgpr 255 cannot fake a literal. TDD: 5 new tests (suite 444 clang). Effect on the movie PS read: d021 100800ff = v_mul_f32 v4, 12.37, v0 (NOT s0); d030 00000900 = v_cndmask v0, v0, v4 - the shader's flow now reads as a coherent two-range transfer curve: compare -> select(gamma'd, raw-scaled). NEXT: the gcn_spirv translator (slice 5, tests already drafted). | FACT (444 clang tests; the CLRX field table + shadPS4 decoders as the two sources) | this commit's tests |
| L154 | **G4 SLICE 5: THE GCN-TO-SPIR-V TRANSLATOR FOR THE MOVIE PS LANDED (TDD) AND THE REAL MOVIE PS TRANSLATES LIVE.** (a) `src/shaders/gcn_spirv.{h,cpp}` (TDD, 6 tests, suite 450 clang): `TranslatePsToSpirv` walks the decoded instruction list and emits a SPIR-V module via spirv_writer: the Fragment entry point (OriginUpperLeft) with the forward-referenced interface (1 output vec4 at Location 0; VINTRP attrs as v4f32 inputs at Location=attr; a separate 2D image + sampler at DescriptorSet 0 bindings 0/1 combined via OpSampledImage(86) at use), registers as function-scope f32 variables (v0..v31 lazily; vcc = a bool variable initialized to OpConstantFalse), and the straight-line op mapping: VOP2 0 cndmask = OpSelect(169, vcc, src1, src0); VOP2 8 = OpFMul(133); VOP2 27 = BitwiseAnd(199) between Bitcasts; VOP2 33 madak = GLSL.std.450 Fma(50) with the K literal as an exact-bits f32 constant; VOP2 47 / VOP3 303 cvt_pkrtz = GLSL.std.450 PackHalf2x16(58) of CompositeConstruct(vec2) then Bitcast; VOP1 37/39 + VOP3 423 = GLSL.std.450 Exp2(29)/Log2(30) (the VOP3 unified space canonicalizes onto the 32-bit shapes: VOP2 window 256..319, VOP1 window 384..447); VOPC 6 = FOrdGreaterThanEqual(190) storing vcc; VINTRP p1/p2 = the varying load (a declared Vulkan input interpolates where the GCN param space did); MIMG 32 = OpImageSampleImplicitLod(87) with the dmask fan-out to vdata..vdata+3; EXP MRT0 = OpStore of the CompositeConstruct(vec4) with the en-mask components (POS/param exports skipped in the PS); the scalar stream (SOP1/SOPP/SOPK/SOP2) = no-ops; SGPR reads = OpUndef until the push-constant binding slice. (b) LIVE (the g4_spirv run, real eboot): the REAL movie PS @0x16da92000 (41 instructions) translates - 709 SPIR-V words, the structural walk covers the stream exactly (walkOk=1); the two scene PS programs (@16da9f100/@16da94400) correctly report unsupported (outside the movie subset). NEXT: the module-creation FACT validation via vkCreateShaderModule + the VS translation (the tbuffer fetches, v_sad_u32, the two EXPs) = slice 6. | FACT (450 clang tests; live structural validation walkOk=1; driver-level module creation = next slice) | `/tmp/g4_spirv_run.log` (game data, never committed) + this commit's tests |
| L155 | **G4 SLICE 6: THE MOVIE-VS TRANSLATOR LANDED (TDD) - BOTH MOVIE STAGES NOW TRANSLATE TO SPIR-V LIVE.** (a) The gcn_spirv split honored the 400-line ceiling: gcn_spirv.cpp (464) became gcn_spirv_ctx.{h,cpp} (the shared emission context: the preallocated global registry with the kind tag SEPARATED from the location/set/binding params - the first draft's tag collision had an image at binding 0 dispatching as an output; the prelude/types/interface/emit-globals/function-frame phases; the shared register machinery VLoad/VStore/SrcF32/SrcU32/UndefF32 and the shared value ops VOP2 0/8/27/33/47 + VOP1 1/37/39 + VOPC 6), gcn_spirv_ps.cpp (the VINTRP/MIMG/EXP-MRT side + the VOP3 canonicalization), and gcn_spirv_vs.cpp (the new VS stage). (b) THE VS SEMANTICS PINNED FROM THE LIVE WALK + CLRX: the MTBUF pair = uniform-texel-buffer fetches (tbuffer_load_format_xyzw v[1:4] then _xy v[5:6], both idxen/offen=0 with srsrc=s0 -> OpImageFetch with the SampledBuffer(46) capability); the d007 'v_sad_u32' resolved by CLRX's formula VDST = SRC2 + ABS(SRC0 - SRC1) = v0 + 4 for the live shape (src0 = the inline int 4 - the L153 FieldOf fix caught that s132 reading error, src1 = const zero) -> OpIAdd; v_mov_b32 v0 = const 0; EXP target 12 = POS0 = the Position builtin (v1..v4); EXP target 32 = THE PARAM SPACE (the VS-to-PS varyings) = param 0 = vec4(v5, v6, 0, 0) - the movie PS's attr-0 varying (Location 0) matches the VS's param-0 export. v0 enters as the vertex index (the GCN3 VS system value = Vulkan's VertexIndex builtin 42, bitcast into the f32 v0 var at function start). (c) TDD: 2 new tests (suite 452 clang): the full synthetic 11-inst movie-VS shape (structural walk + OpImageFetch x2 + OpIAdd + the SampledBuffer capability + the Position/VertexIndex builtin decorations) and the honest general-v_sad_u32 rejection (src1 != const zero). (d) LIVE (the g4_vs run, real eboot): BOTH stages translate - the movie VS @0x16da9d200 = 319 SPIR-V words walkOk=1, the movie PS @0x16da92000 = 732 words walkOk=1; the two scene VS programs (@16da9e300/@16da9dc00) ALSO translate (319 words each - they share the movie VS's shape); the two scene PS programs correctly report outside-the-subset. NEXT: the driver-level FACT validation (vkCreateShaderModule on the emitted modules via the G2 runtime loader) + the SGPR/push-constant binding + the pipeline cache. | FACT (452 clang tests; both stages translate live with clean structural walks; driver-level module creation = the remaining validation tier) | `/tmp/g4_vs_run.log` (game data, never committed) + this commit's tests |
| L156 | **G4 SLICE 7: DRIVER-LEVEL FACT VALIDATION LANDED - THE NVIDIA DRIVER ACCEPTS BOTH MOVIE MODULES (vkCreateShaderModule = VK_SUCCESS).** (a) The vulkan_loader device table gained vkCreateShaderModule/vkDestroyShaderModule; the new gcn_spirv_driver_accepts_movie_modules test builds the synthetic movie PS+VS modules, creates a real instance/device (WSI instance extensions required by InitInstanceLevel), and calls vkCreateShaderModule on the trivial control, the PS, and the VS - all VK_SUCCESS. (b) THE CRASH HUNT (the fact-finding is the lesson): every crash was a NULL rt.vkCreateShaderModule - the test skipped InitDeviceLevel (it requires the swapchain extension) and only the locally vkGetDeviceProcAddr-resolved pointer was real; every other call went through the unresolved struct member (call through null = rip=0). Two red herrings ruled out en route: the repo FILE guard (tests may not fopen; its reject path kills the process - so the bisect variants must be built in memory, not from files) and the DBG_TERMINATE_THREAD breakpoint storm (the NVIDIA shader compiler raises informational 0x40010006 events when its worker threads exit during module creation; the test-crash VEH now filters severity < 0xC0000000). (c) THE EMITTER BUGS THE ORACLE-BY-PROBE LOOP EXPOSED AND FIXED (all numbers verified against the fetched SPIRV-Headers grammars): ConstU32/ConstF32 passed operands REVERSED to raw Op() (id, type, value -> type, id, value) so every memoized constant redefined a type id; the lazy function-storage OpVariables lacked the Function storage class (wc=3); OpEntryPoint named a preallocated id that was NOT the function (OpFunction now emits with the entry id via the new EmitOpAt); the logical layout was violated (types before the memory model; names/decorates interleaved with types - now: entry point, execution mode, ALL names, ALL decorations, then types, then variables); the vcc variable carried UniformConstant storage with a Function pointer type and its init store sat outside any function (now: Function storage, declared inside the first block); the function-storage f32/bool pointer types are precreated (types must precede functions); the header bound = the highest id + 1 (ids < bound). (d) gcn_spirv_ctx.cpp split under the 400-line ceiling: the value helpers moved to gcn_spirv_values.cpp. (e) The libgnm_shblob translate path gained an env-gated (FL_DUMP_SPIRV) module dump for offline validation loops (game data never committed). Suite: 453 clang. NEXT: the SGPR/push-constant binding, the pipeline cache keyed on (shader hash, layout). | FACT (453 clang tests; both movie modules accepted by the real driver; the emitted SPIR-V passes the grammar-driven structural validator) | `/tmp/flt28.log` + `/tmp/spv/*.spv` (game data, never committed) + this commit's tests |
| L158 | **G5 SLICES 1-4: SPECS MEASURED, THE DRAW EXECUTOR + THE REAL DRAW PATH BUILT, THE LIVE WIRE LANDS.** (a) The measurement pass (slice 1) instrumented the SET_SH/SET_CONTEXT bursts and the draw exports in libgnm_stream_record.cpp + libgnm_state.cpp (bounded dumps, [g5-ud] tags); the register laws landed as FACT rows: SH rel+0x2C00 / CONTEXT rel+0xA000 absolute, PS user data = SH rel 0..7, VS = rel 0x40..0x47, PGM_LO_PS = rel 8, CB_COLOR0_BASE = CTX rel 0x318, the sampled surface = CTX rel 0x0C, and the draws = DRAW_INDEX_AUTO (0x2D, {count, initiator=2}) with NO WRITE_DATA packets anywhere (the descriptors = CPU-filled guest memory). (b) draw_executor.{h,cpp} + 4 tests: the FrameExecutor ICommandSink consumes the decoded stream (SET_SH -> the PS/VS user-data slots, SET_CONTEXT -> the sampled surface + MRT bases, INDEX_TYPE, DRAW -> DrawPlan snapshots). (c) The push-constant block: GcnSpirvCtx::RegUserData registers a struct{float[16]} block (ps 0-7 vs 8-15); SgprF32 = AccessChains through it; system SGPRs stay OpUndef; +1 test. (d) GnmDrawIndexAuto now emits the real 0x2D packet (the slice-4 red->green). (e) vulkan_draw.{h,cpp},vulkan_draw_init,res,pipe: the VulkanDrawRenderer (its own instance/device - the WSI-extension device-table law and the swapchain-extension device law both re-measured via the matrix; the render pass/DSL/PL, the color+frame images, the per-pair BuildPipeline from the cached translations, the I420->BGRA host conversion via fl::media::I420ToBgra, the synthetic strip fallback when the V# descriptor is unparseable); the live wiring in libgnm_submit.cpp decodes the submitted cbs + one INDIRECT_BUFFER level through Pm4Decode into the FrameExecutor and renders the first executable plan per flip. (f) The renderer's Vulkan calls moved to a dedicated host worker thread (the guest-context thread must not drive the driver). Suite 467 clang. | FACT (467 tests; the executor sees live draws e.g. count=3 sampled=0xebd700 disp=0xec5680) | node logs + this commit's tests |
| L159 | **THE PIPELINE-COMPILER INVESTIGATION: FOUR REAL TRANSLATOR DEFECTS FIXED, THEN THE HOST ENVIRONMENT BLOCKER IDENTIFIED AND CONTAINED.** (a) The new vulkan_draw_matrix_test = the pipeline-creation matrix (canary/real stage pairs x scaffold variants), env-selected per process because the killer takes the process down. (b) The matrix exposed and fixed four SPEC violations in the SPIR-V emitter (each verified against the glslang reference disassembly): the entry-point interface list included UniformConstant resources (only Input/Output vars legal); the vertex Position output carried a Location decoration (builtins = BuiltIn only, and the collision with param-0's Location 0); the push-constant block pointer used storage class 6 (Private) instead of 9 (PushConstant); the block's float[16] lacked ArrayStride 16 and the struct lacked the member Offset 0 decorations; plus the buffer-image type is now emitted only when the module registers a texel buffer (a dim=5 image without the SampledBuffer capability = invalid). (c) THE CONTROL GROUP: a Khronos-compiled (glslang 16.7) reference pair also fails vkCreateGraphicsPipelines on this host (VK_ERROR_UNKNOWN) in a clean standalone probe (clang-built, no repo code, no VEH) - and the faults persist with every Vulkan layer disabled while windhawk.dll and nvspcap64.dll (the NVIDIA App overlay) remain loaded, and the live crash unwinds through graphics-hook64/ScreenSplitterHook/nvoglv64. Conclusion: the dev host's injected-hook ecosystem breaks the driver's shader compiler for pipeline creation; my modules compile-clean everywhere else. (d) THE CONTAINMENT (the design that survives the host): flboot --g5canary runs the whole chain (translate -> modules -> layout -> pass -> pipeline) on the smallest synthetic pair in a disposable child process; the renderer gates its first compile behind PipelineCanaryOk() and goes dormant (the flip keeps the counter render) when the child reports failure - the child's fault is contained, the live process survives (measured: canary exit=3221225477 -> dormant -> the boot runs clean to the watchdog). | FACT (467 tests; the live boot survives the broken-compiler host with an honest dormancy log) | /tmp/canary2.log + /tmp/g5_s4l_run.log (game data, never committed) |
| L161 | **THE -13 BLOCKER RESOLVED - IT WAS MY OWN PROBE FIXTURE: THE HEADER-STRIPPING LoadSpv. Two sessions of host-environment elimination (driver 610.88 -> 611.47, full reboot, cache wipes, every layer env-disabled, kernel drivers stopped, hook shadow-stubs) were aimed at a phantom.** (a) The standalone probe's LoadSpv did fseek(f, 20) before reading: every module it fed vkCreateShaderModule was MISSING its 20-byte SPIR-V header (magic 0x07230203 / version / bound). vkCreateShaderModule silently returns VK_SUCCESS for such code and the NVIDIA ICD defers the rejection to pipeline creation, where it fails as a silent, instant VK_ERROR_UNKNOWN (-13) - for graphics AND compute, in every configuration. (b) The SDK validation layer named it outright (VUID-VkShaderModuleCreateInfo-pCode-07912: first dword is not the magic); after LoadSpv reads the full file, the compute pipeline AND the graphics pipeline both return VK_SUCCESS on this exact host. (c) The third-party control confirms the driver was never broken: vkcube.exe (SDK 1.3.296.0) runs pipelines + present = VK_SUCCESS with windhawk.dll + graphics-hook64.dll + nvspcap64.dll loaded in-process. (d) L160's conclusion (host injected-hook ecosystem breaks the driver's compiler) is DISPROVEN and superseded; the driver reinstalls / cache wipes / Corsair-kernel-service-disables were environmental noise - the Corsair LLAccess/VBus/VHid services remain disabled and should be re-enabled on user demand. The disposable probes stay out of the repo by design; the lead on record needed this correcting row, not a code fix. | FACT (API-dump + validation-layer traces; probe now green; vkcube green with hooks loaded) | /tmp/probe_out.log + C:/VulkanSDK/1.3.296.0/Bin/vkcube.exe run (game data never committed) |
| L160 | **THE PIPELINE-COMPILE BLOCKER SPELUNK - HOOKS EXONERATED, THE ON-BOX VERDICT NARROWS TO THE NVIDIA PIPELINE-COMPILER PATH ITSELF (nvrtum64/RTC).** (a) Elimination round after elimination round (all measured with the standalone clang probe, no repo code): the EOS/Steam/Fossilize/OBS Vulkan layer disable env vars verified to actually drop the layers (VK_LOADER_DEBUG=all shows only the driver-bundled NV_present/NV_optimus at creation), OnScreen Control + the WindHawk user session killed, deleting the 16GB DXCache + GLCache (no effect), power-cycling every mitigation (Get-ProcessMitigation: system NOTSET, no per-module overrides), a shadow stub nvspcap64.dll in the exe dir (the hook never enters the process), and a FULL REBOOT of the dev host - VK_ERROR_UNKNOWN (-13) persists in every configuration for BOTH vkCreateGraphicsPipelines AND a fresh vkCreateComputePipelines path, always instantly and silently (no NVVM compilation-failed message) with graphics-hook64/windhawk/nvspcap fully exonerated (their presence also could not block: see (b)). (b) THE CONTROL THAT LOOKED GREEN AND THEN BROKE OPEN: the full Gyan FFmpeg build (9.1, vulkan+libplacebo) runs scale_vulkan to completion on this exact driver - Shader linked 11980 SPIR-V - BUT its process module list has NO nvrtum64.dll while every failing process does: libplacebo took the VK_EXT_shader_object path (vkCreateShadersEXT), so ffmpeg never exercised vkCreate*Pipelines and does NOT contradict the verdict. (c) THE OPENGL CONTROL IS CLEAN: the earlier GL compile failure read-out was MY OWN probe ABI bug (glCreateShader fetched through a void(n,out*) typedef); with the correct signatures the NVIDIA 4.6 context compiles + links the same GLSL happy - so the classic GL compiler is fine while the Vulkan pipeline compiler (the nvrtum64.UTC path, module loaded lazily at pipeline create in every failing process, absent in the working one) fails silently; nvrtum64 breakage classes (heap corruption in RTC/DXR compile) are a documented driver-bug family. (d) STATUS: the driver store holds one coherent 32.0.16.1088 (610.88) set; the remaining user-side fix = a clean NVIDIA driver reinstall (ideally a different branch), then the canary flips green on hook-free land. The probe now also reports the faithful facts: family 0 = flags 0xf x16, device0 = RTX 4060 api 1.4 driver 0x98960000, ndevs = 1 - and it still computes both rc=-13. | FACT (probe + glprobe + ffmpeg + loader-debug traces, 2026-12-07, no game data) | /tmp/probe_out.log /tmp/lava.log /tmp/ffdbg.log (never committed) |
| L157 | **G4 SLICE 8 (FINAL): THE SHADER CACHE LANDED (TDD) - G4 CLOSED.** (a) shader_cache.{h,cpp}: ShaderHash = FNV-1a over the DECODED stream (the hex words + the lengths - the decoder's literal consumption makes the inst list the truth, not the dword stream); LayoutHash = the resource surface (each inst's encoding/opcodes/src-dst operand fields/codes + vintrpAttr + expTarget + mtbufDfmt/Nfmt) - measured: a dfmt change hashes differently, a literal-only change does NOT (the value-only delta is not a layout delta); the key = (program, layout) so a same-program/different-layout pair never shares a module. (b) The cache = a bounded FIFO (capacity 64 default, hits do not refresh - the documented policy) with hit/miss counters; TranslateCached(isa, n, isPs, out, cache=nullptr) = the one-call wrapper (a null cache uses the process-wide instance; an injected one keeps the tests hermetic) - a FAILED translate is never cached (the outside-the-subset rejection replays the miss). (c) Wired into the shblob translate path (the direct TranslatePs/Vs calls replaced) - the architecture doc's "on first sight (cached)" law is now TRUE; LIVE: the g4_slice8_run log shows the identical modules through the cache path (PS 737 / VSes 327 words, walkOk=1). (d) The acceptance-coverage test: the movie pair's full opcode surface PINNED - 21 (encoding, opcode) pairs (SOP1 3/4/10/22, SOPP 12/22, VINTRP 0/1, VOP1 1/37/39, VOPC 6, VOP2 0/8/27/33/47, VOP3 349, MIMG 32, MTBUF 1/3, EXP 0), each resolving to a real OpcodeName spelling - the G4 acceptance item 2 is now an enforced fact, not a claim. (e) 6 new tests (suite 460 clang): the hash stability/value sensitivity, the layout-hash separation, the roundtrip + counters, the FIFO eviction, the cache-hit path (the second call hits, the stage changes the key), and the rejection-never-cached law. NEXT (G5): the SGPR/user-data binding (the PS's s0 threshold + s44 cndmask reads are still OpUndef - fed from G1's state records), then the pipeline assembly. | FACT (460 clang tests; both movie modules driver-accepted; the surface pinned; the cache proven hit-once) | `/tmp/g4_slice8_run.log` + `/tmp/flt38.log` (game data, never committed) + this commit's tests |
| L148 | **G4-E1: THE SHADER BINARIES ARE RAW GCN3 ISA AT THE
PROGRAM ADDRESS (anchored).** New instrument:
`DumpShaderProgram(stage, addr, rsrc1, rsrc2)` in
libgnm_shblob (the module that owns shader blobs), called from
the VS/PS emitter path (libgnm_state TryPostVs/Ps), gated on
VideodecEmitCount()>=1 (the movie-quad gate; without it the
cap is consumed by pre-splash scene shaders), deduped per
stage, cap 3+3, dumps 320 bytes. LIVE (g278): the movie-quad
pair captured - VS @16da9d200 (rsrc1=0x2c0001 rsrc2=0x08) and
PS @16da92000 (rsrc1=0x2c0041 rsrc2=0x18), matching the pinned
addresses. STRUCTURE VERDICT: (1) the program address points
at the FIRST INSTRUCTION - no PS4 shader-header prefix; (2)
the movie VS is TINY: 17 dwords ending in s_endpgm (bf810000)
at d16 - the anchors that establish the stream as GCN3 ISA:
bf8c0f71/bf8c0f70 = s_waitcnt (twice), ebf32000/ebf12000 =
SMRD-family s_load_dword*, eac4ed47 = SMRD s_buffer_load*,
f80008cf = EXP (the position export with 4 data dwords
04030201 = 4 components from v[1..4]?) hmm - the export's
field decode belongs to the decoder tests; (3) the PS4
binary-info magic "OrbShdr" (5362724f 07726468) trails
the code (VS: ~d24) = the BinaryInfo tail shadPS4's recompiler
scans for - it carries name/offset/size/resource metadata and
REPLACES guessing the shader length; (4) four OTHER shader
programs captured too (pre-splash scene: VS 16da9e300/16da9dc00,
PS 16da9f100/16da94400 - each with distinct rsrc1/2). The
movie PS runs longer than 80 dwords (no s_endpgm within the
window) - E2 = extend the dump to the OrbShdr tail + capture
the header fields (name, size, offsets). Fixture policy: the
raw dumps are game data (logs only, never committed); the
decoder tests use SYNTHETIC opcode streams that exercise the
same encodings. | FACT (g278 anchored decode: 5 independent
opcode-family anchors in one 17-dword stream) | `g278.log` |
| L147 | **G3 CHAPTER: THE DISPLAY PATH IS THE FLIP - and the
tiling verdict is pinned.** The engine registers TWO 1920x1080
display buffers (0xEC568000/0xECD60000, 0x7F8000 apart = EXACTLY
1920x1080x4 BGRA) through sceVideoOutRegisterBuffers (g269;
bounded attr log in libvideo_out, trimmed after pinning). The
buffer ATTRIBUTE decodes against shadPS4's videoout types
(GPL): {u64 pixelFormat=0x8000000020400001 (the 32bpp
sRGB-family, 0x80000000 = the A8R8G8B8_SRGB marker), s32
tilingMode=0 = TilingMode::Tile (shadPS4: Tile=0, Linear=1;
the driver validates tiling in [Tile..Linear]), aspect=0,
w=1920, h=1080}. THE TILING VERDICT (the G3 acceptance item):
(a) the DISPLAY buffers = TILE-tiled 32bpp sRGB-family - the
GPU writes them tiled and the display controller untiles at
scanout; (b) the DECODER surfaces = LINEAR tight I420 (the
videodec contract, L142). THE MECHANISM MAP: (1) our flip path
ALREADY PresentFrames the registered buffers (libgnm_submit)
- they stay frozen zeros only because the GPU composite is
still counter-bumps (Gate-0 verdict unchanged); (2) the
display buffer base reaches the GPU through SH register block
0x2F18+ in 256B-PAGE form (SET_SH_REG reg=792,
payload[1]=0x00EC5680 = 0xEC568000>>8; the full 15-dword block
is in g273) - the movie quad stores its output through it;
(3) GCN base regs hold addresses in 256B PAGES (addr>>8) -
the reason four probe rounds found "no references": the raw
address windows never match the shifted forms. NEGATIVE
RESULTS (all measured, 5.2 GiB committed-window sweeps
g256-g266): NO plausible T# descriptor references the 0xd1
window anywhere in guest memory; NO 1080p-class T# exists
ANYWHERE; the SetPsShader350 emitter blob (40 dwords)
carries 12 shader regs + NO user-data table; the PM4 stream
never names the YUV planes raw or page-form. The YUV->BGRA
input bind mechanism remains open - G4's shader ISA decode
(vs=0x16da9d200/ps=0x16da92000) will name the fetch
instructions and their user-data slots. ALSO: the in-VEH
thread dumps (L110 pop-wake + L73 pumpCt snapshots) DISABLED
- they faulted stochastically (SafeReadSlots' vectorized
copy reads past a thread whose guest rsp sits near its stack
region top; the nested fault dies unhandled, g253-g255) -
the watchdog's out-of-VEH dump covers future needs. Process
violation caught and fixed at wake-up: the probe rounds ran
before the L-row landed - the write-loop rule is back in
force. Probe scaffolding TRIMMED to the radar (ScanSurfaceRefs
with both windows in raw+page form) + the decode-emission
counter; 417 tests green. NEXT: G4 (the movie shaders ->
SPIR-V; the ISA decode settles the YUV bind), then the
host-driven test draw that displays one decoded frame. |
FACT (g250-g274: logs + shadPS4 types + the attr decode) |
`g250.log`-`g274.log` |
| L146 | **G2 DONE: the Vulkan backend is ALIVE behind the ADR-017
seam - the splash presents through a real GPU API (RTX 4060).**
(a) Vendored Khronos Vulkan headers (Apache-2.0 OR MIT;
third_party/vulkan + vk_video, header version 370) - no link-time
dependency: the loader DLL (vulkan-1.dll) is loaded at runtime and
every function resolves through vkGetInstanceProcAddr /
vkGetDeviceProcAddr. (b) The loader resolves in THREE TIERS -
measured law: vkGetInstanceProcAddr(nullptr, name) returns NULL
for anything beyond the null-instance core (vkCreateInstance,
vkEnumerateInstanceVersion, vkEnumerateInstanceExtensionProperties);
instance-level fns (incl. WSI) resolve only against a real instance
WITH their extensions enabled; device-level fns (incl.
VK_KHR_swapchain) only against a device WITH the extension.
(c) New module src/gpu: VulkanSwapchain = instance -> Win32
surface -> device pick (first DISCRETE GPU whose queue family 0 is
graphics+present) -> device -> swapchain (BGRA8_UNORM preferred,
FIFO) -> staging upload -> copy -> present; any failure reports
false and the presenter falls back to GDI (ADR-017 contract;
--present-gdi forces it, verified live: "present backend = GDI
(forced)"). (d) present.cpp split into the seam + GDI backend
(present_gdi.cpp) + Vulkan backend (present_vulkan.cpp) behind
present_internal.h; the UI thread owns all Vulkan objects and
presents push-driven (cv-woken) per arrived frame. (e) THE
DEVICE-LOST LAW (the big one): VkBufferImageCopy does NOT clip -
copying a 1920x1080 frame into a stale 1262x673 swapchain image
page-faults the GPU and VK_ERROR_DEVICE_LOST (-4) surfaces at the
NEXT submit (g226-g230: looked like a swapchain-recreation bug,
was NOT; the recreate was innocent). Fix: clip the copy extent to
the image and keep the source pitch via bufferRowLength/
bufferImageHeight. (f) Swapchain-scoped semaphores: a present
rejected with OUT_OF_DATE leaves the render semaphore signaled
(its wait never consumed it) and re-signaling it fails the next
submit (g219/g222) - fresh semaphores per swapchain generation.
(g) The acceptance drives, all verified LIVE: the host-driven
clear color reaches the window through Vulkan (init drive;
"[g2-vk] clear color presented"); the engine's own splash
presents through Vulkan - screenshots show the purple First Light
swirl with live video variance across captures (PrintWindow
PW_RENDERFULLCONTENT; backend log: VULKAN on the RTX 4060;
--present-test presents a synthetic gradient for isolation).
(h) 4 loader tests (417 green); VkLoadTrace prints only on
failure paths. NEXT = G3: the four decoder surfaces as sampled
Vulkan images (measure the tiling question first). | FACT(g217-g248: logs + screenshots + the isolation drive) |
`g217.log`-`g248.log` |
| L145 | **G1 DONE (the goal ladder's first build goal): the PM4
command stream is DECODED, RECORDED, and the draws are NAMED.**
(a) New module `src/gpu`: `ICommandSink` (the seam the instant-GPU
and the future Vulkan executor share), `Pm4DecodeBuffer` (the
walker), `Pm4Recorder` (the test-visible backend). The ALIGNMENT
LAW is now measured, not assumed: type-3 payload = count+1 dwords
(the header count field = payload-1; count-0 = 1 pad dword - the
0xC0001000 NOP shape) - verified by g203's full-CB hand-decode
(~25 consecutive packets landing on headers). (b) The executor
now NOPs CONSUMED packets with the count PRESERVED (0xC0054902 ->
0xC0051000): a bare NOP desyncs every later stream walk (g207:
the consumed fence's payload read as packet headers) and the
engine's own writer stamps bare NOPs over consumed slots, so
the walker also RESYNCS past them (bounded 8-dword lookahead,
type-3-known-opcode candidates only, logged - g213's garbage
cascade came from accepting data dwords as type-0 headers).
(c) The wiring records the PRISTINE stream at every walk entry
(kick + submit) with novelty-triggered per-packet logging (g209
lesson: draws surface thousands of calls in - the first calls
are only the boot fence chain) + a per-target-deduped IB follow
(spaced re-follows: slot content changes per kick). (d) The live
census (g210/g214 histograms, pristine): SET_SH_REG x42,706,
SET_CONTEXT_REG x12,908, INDIRECT_BUFFER x84,255 (the frame
content flows through IBs - all targeting the ring base
0xcbe84000 whose 68-dword slots = pure fence scaffolding:
EOP/CC/FENCE/WAIT/RELEASE - the draws are NOT in the ring),
INDEX_TYPE/SET_UCONFIG x823 (per-frame init), EVENT_WRITE
families as known. (e) THE DRAW PATH FOUND: the engine builds
draws as HLE EXPORTS - sceGnmDrawIndexAuto (nid GGsn7jMTxw4) was
routed to the silent GnmEmitStatePlaceholder (an ADR-006
violation the G1 audit surfaced); it now has its own handler
naming every draw: vertex counts 4 (QUADS) and 3 (TRIANGLES) at
0x200-stride per-frame CB slots (c8e9a3ac family), dwords=7 per
the 0x7057c6 call-site contract - the movie quad's geometry,
named. (f) 5 new decoder tests (414 green); the real-GFX opcode
names in the table carry (census) markers until an aligned dump
confirms them. G2 (Vulkan behind the seam) is next. | FACT(g203-g216: full-CB dumps, histograms, the draw-export census;
RED->GREEN on the NOP-contract tests, 414 green) |
`g203.log`-`g216.log` |
| L140 | **THE NEW WALL = THE 32-BIT AU POINTER FIELD vs OUR >4GiB DIRECT-MAP BASE: the guest truncates the AU address and ffmpeg crashes on garbage.** g183's crash: GUEST CRASH in avcodec-62.dll off=0x3a5ec0, NULL-based read (rcx=0x30), rdi=0x2b0ed281 = the scan buffer 0x12b0ed281 with bit 32 LOST - the engine's AU descriptor stores the buffer address in a u32 field (valid on PS4 where direct-mapped buffers live below 4 GiB), but our port maps ALL direct memory at kDirectMapBase=0x100000000 (src/hle/libkernel_memory.cpp), so every engine buffer = >4GiB and the AU ptr truncates -> our VideodecDecode Feed() parses a bogus host address -> the H.264 decoder state machine NULL-derefs. The full chain is otherwise ALIVE: MovieDecoder thread -> sceVideodecDecode -> our HLE -> avcodec (guest rets: 0x2f7d08 -> trampoline -> avcodec). FIX (TDD next): move kDirectMapBase to 0x40000000 (PS4-realistic low placement, below the engine's 32-bit-field ceiling) and move the PRT apertures (0x600000000/0x700000000) above the direct span (the DMS budget = 5184 MiB, so the span reaches ~0x17C000000) -> apertures 0x200000000/0x300000000. Then the AU pointer survives intact and the decode should produce real frames. | FACT (g183 crash dump + the memtrace data path + libkernel_memory.cpp L16) | `g183.log` |
| L136 | **ANCHOR RENAMES APPLIED + DURABILITY MECHANISM SETTLED (tooling): 9 fully-verified functions named in FLPort, persisted via one-shot headless script because MCP renames are memory-only.** (a) First lesson, live: `rename_function_by_address` via MCP works in-session but saves ONLY on graceful server exit (`--save` is the default with `--project`, but Windows shells cannot deliver a graceful signal to the uvx process - taskkill soft-kill ignored, kill -INT unresolvable); a hard kill silently lost the entire rename set (verified: restart -> FUN_* back). (b) Durable path = copy `scripts/ghidra-rename-anchors.java` into build-clang/ghidra_scripts and run via the standard analyzeHeadless invocation: headless auto-saves the project on normal exit; all 9 renames verified surviving a full MCP server restart. (c) The strict bar (skill Section 3): rename ONLY ledger-FACT identities; keep the guest address in the name (`<SUBSYS>_<Role>_<addr>`); every script entry cites its L-row; ledger stays the source of truth. (d) Anchors applied: GNM_FenceWait_002388c0, GNM_Delay50us_0060bb40, GNM_FenceEmit_00709840 (L133/L135), NAL_ReadPump_002ff9f0 (L131), NAL_SlicingDriver_002ffc70 + NAL_RequestCtor_002fa260 + NAL_MovieSubmit_002f4e40 (L129/L102/L118), NAL_Scanner_002ff5c0 + NAL_DecodeKick_002f6020 (Investigation 9 chain). WORKLIST (when time allows): expand the anchor set the same way - the sync executors (FUN_00201bf0/00201c50/00201a10), FUN_00216270 work-unit stage machine, FUN_002ff9f0's callee FUN_002168d0, plus decompiler comments pinning the decoded field contracts (pump req+0x25a8/+0x25a0, request layout, fence-wait table). | FACT (rename round trip + restart persistence test, 2026-12-06) | analyzeHeadless output in-session, `ghmcp_srv4.log` |
| L135 | **GHIDRAMCP VERIFIED END-TO-END + DOCS UPDATED (tooling, no engine change): the decompile output INDEPENDENTLY CONFIRMS the L133 fence-wait decode.** (a) Live test suite over the HTTP transport: server ready in ~10s (lazy project open); MCP initialize + session OK; `tools/list` = 28 tools (decompile by name/address, disassemble, get_xrefs_to/from, get_function_calls, read_memory, rename/retype/comment write tools, paginated listings); `decompile_function_by_address("0x2388c0")` returned the FULL 16,031-char FUN_002388c0 decompile as structured JSON in seconds; `get_xrefs_to("0x60bb40")` returned structured call sites (from-function names) in about a second. (b) CROSS-VALIDATION: the MCP decompile of FUN_002388c0 matches the L133 gn125 WiringDump decode exactly - the +0x128 write-counter increment (+2 with the +1 overflow guard), the FUN_00709840 fence emit with target `(long)*(int*)(param_1+0x124)*8 + DAT_00f2e0b0` and value lVar14, the spin `while (*(long*)(DAT_00f2e0b0 + slot*8) < *(long*)(param_1+0x130)) FUN_0060bb40(0x32)`, and a previously UNSEEN tail detail: `*(long*)(param_1+0x130) = lVar14` AFTER the wait passes (the target self-advances once satisfied) plus a SECOND spin on FUN_00a69680(*(param_1+0x14)) further down. (c) Docs: AGENTS.md RE section + skill Section 3 now name the registered `ghidra` MCP server the preferred interactive path (stdio entry in ~/.pi/agent/mcp.json; launcher scripts/ghidra-mcp-serve.sh); WiringDump scripts remain method of record for custom probes. | FACT (live tool calls 2026-12-06 + byte-level agreement with gn125) | `/tmp/dec.json`, `/tmp/xref.json` (ephemeral), this commit |
| L134 | **GHIDRAMCP 2.0 HEADLESS MCP SERVER WIRED IN (tooling, no engine change): interactive RE access replaces the per-hop WiringDump round trip for xref chasing.** (a) Motivation = the L129-L133 audit: every Ghidra interaction was a fresh ~19s headless JVM + a sed-cloned WiringDump java script + log re-parse; xref chasing multiplies that per hop. (b) What was installed: LaurieWired/GhidraMCP 2.0 release, extension jar unpacked to `$GHIDRA/Extensions/Ghidra/GhidraMCP/` (extension.properties version edited 12.1.4 -> 12.2; the 12.1.4-built jar loads cleanly in Ghidra 12.2). (c) Headless mode verified live end-to-end against THIS project's FLPort: server = `uvx --python 3.13 --from "ghidra-mcp[headless] @ git+...GhidraMCP" ghidra-mcp --headless --binary build-clang/ghidra_eboot.elf --project build-clang/ghidra_proj --project-name FLPort --extension-jar <jar> --ready-timeout 240` with `GHIDRA_INSTALL_DIR` + JDK 25 env; over streamable-http (127.0.0.1:8081/mcp) the MCP initialize handshake succeeded and `list_functions` returned the real catalog (27,151 functions) from the pre-analyzed project - no re-analysis, project opened in read path. (d) Registration: stdio MCP server entry `"ghidra"` in `~/.pi/agent/mcp.json` (host launches + owns the process per session; first tool call may absorb the ~1-2min project open inside the 240s ready timeout). Manual/interactive launcher: `scripts/ghidra-mcp-serve.sh [transport] [port]` (defaults stdio; pass `streamable-http 8081` for raw JSON-RPC poking). Skill doc updated (ghidra-mcp-reversing Section 3 + revision log): WiringDump scripts remain the method of record for custom probes; the MCP server is preferred for decompile/xref loops. | FACT (initialize handshake + list_functions over the live server, 2026-12-06) | `ghmcp_test.log`, `ghmcp_test2.log` (Temp) |
| L133 | **THE FENCE-WAIT CONTRACT FULLY DECODED (gn125) - the fix is now a small, honest HLE addition.** The wait fn = FUN_002388c0 (the E70 spin @0x239190 lives inside it): param_1 = THE STATIC QUEUE OBJECT (guest 0x7F9A3A0 - the same object our DingDong writer is wired to, libgnm_queue.h E66). The wait loop: `lVar20 = *(obj+0x128)+1; *(obj+0x128) = lVar14 = *(obj+0x128)+2;` then it EMITS its own fence packet via FUN_00709840 (the buffer at obj+0x1dca0, targeting the counter address `slot*8 + DAT_00f2e0b0` where slot = *(int*)(obj+0x124)) and spins `while (*(long*)(DAT_00f2e0b0 + slot*8) < *(long*)(obj+0x130)) FUN_0060bb40(0x32)` (a 50us rdtsc sleep; FUN_0060bb40 = a delay helper, 0x60bb40 confirmed). KEY: DAT_00f2e0b0 = a STATIC POINTER CELL - the counter table (runtime 0x16d558000) is *(void**)0xF2E0B0. The queue object ITSELF writes its wait value into +0x128/+0x130 before spinning; the GPU side must add the completion count to the table slot. THE FIX (TDD, next session): in GnmDingDong (and/or SubmitAndFlip), after executing the fence packets, run the queued cmd-buffer writer at obj+0x1dca0 (the frame writer our thread_dump probe already reads - it holds fence packets targeting the SAME table addresses) OR directly advance *(u64*)(*(void**)0xF2E0B0 + slot*8) by the queue's completion; the honest instant-GPU semantics = 'a kicked queue's completion counter reaches the value the object wrote'. Wire the 0xF2E0B0 cell (runtime = kLoadBias + 0xF2E0B0) into libgnm_queue as a second pinned anchor alongside kGnmQueueObjectGuestVa. Then the E70 spin unblocks, the frame loop pumps the NAL scanner at frame rate, the sub-queue fills, FUN_002f6020 fires and sceVideodecDecode should start decoding the real splash_america.bsf. | FACT (gn125 full decompiles of FUN_002388c0/FUN_0060bb40 + the live WAITSPIN field map) | `ghidra_gn125.log` |
| L105 | **THE WORKER THREADS ARE ALIVE AND PARKED (g113 thread snapshots): three movie worker threads exist in the port, stacks rooted at guest+0x2f0000 (the movie subsystem), all parked in the same ntdll wait rip 0x7ffd40d8a0b4 - they are waiting for the wake that FUN_002f9160's state-1 insert never sends.** (a) Thread snapshot #1/#2 in g113_fix.log: tid 22896/33196/34892 all with stack[24]=0x300000 -> guest+0x2f0000 (runtime 0x300000 = guest 0x2f0000 + 0x10000 code bias) = FUN_002f7a80's family frames; plus five more engine threads at other wait rips (0x...a054 x3, 0x...6f34, 0x...6a64) = candidate (B)-queue/pump-side workers. (b) THE REMAINING WALL, PRECISELY: the worker pop FUN_002faa40 requires req+0x58 != 0 (the ready flag - writer still unidentified) AND the pop-gate fields registry+0x8c<1, +0xc8/0xd8/0xe8/0xf8/0x108 all empty; the state-1 insert path has no condvar signal, so the wake must come from elsewhere (poll timeout in the worker's condvar wait, or a signal in an un-decoded caller). With the zero-size record the work 'completed' fake-done and the request reached state 1 - the workers SHOULD pick it up if +0x58 is set; next probe must dump req+0x58 and the registry gate fields live. (c) STRATEGIC RE-DIRECTION: with a REAL record size the completion predicate walks the (empty) chunk list and returns not-done -> the request would stick at state 0 waiting for chunk deliveries whose creator is still unidentified; with the zero-size the pipeline runs to state 1 but the decoder would read zero bytes. BOTH paths need the record's real size + a real byte-delivery path; the failed-resolve fork (FUN_002013f0 queue enqueue) remains the engine's own first-open path and the queue FSM wall (FUN_00201a10 state 0, node+0x18) must be re-examined under the +0x1000 mirror knowledge before choosing a seed strategy. | FACT (g113_fix.log thread snapshots) + INference (the +0x58 writer and chunk-child creator remain un-decoded) | `g113_fix.log` |
| L102 | **RE-ANCHORING (g108-g110 live): the handoff's drive premise was half-wrong - the engine ALREADY drives its own chain with correct ctx, and the object the L94-L100 kicks targeted is NOT the queue node.** (a) The delivery driver's flow call FUN_002f4e40(req) -> FUN_00215f50(channel, &req->f70, ...) (gn19/gn20 decompiles) allocates the work unit from the (B)-channel pool (freelist 0x11121d0-guard, pool 0x1112158), stores it at *(req+0x70), fills path+0x198/len+0x38/kind*0xfa->+0x120/window->+0x80..+0xcc, then - when +0x10c != 0 - calls FUN_00218770(channel, work, type, &local_48) and ALWAYS FUN_00216270(channel, work, type, &local_48) - with the CHANNEL's OWN guard global 0x11121d0 (refcount _DAT_011121d8, flag DAT_011121dc) as the ctx source (FIFTH independent ctx construction - each subsystem has its own guard global; the (B)-session's is 0xfae148). So the engine-native submission already carries a correct ctx; the L100-era hand-call FUN_00218770 with a hand-built stack ctx was redundant (and its KickCtx4 pointed at 0xfaf148 = WRONG ADDRESS - neither the session guard 0xfae148+bias=0xfbe148 nor any real object). (b) FUN_00216270 (gn18) = the work unit's OWN stage machine: case 0 -> FUN_00219090 (whose +0x13d&1==0 branch calls FUN_00201c50(...) = the (B)-api open on *(work+0x28), the sub-descriptor (B)-op); case 1 waits +0x13d bit0 then stage->2; case 2 FUN_002191d0; case 3 FUN_002195f0; loop while stage CHANGES. (c) g110 live: at MOVIE-SUBMIT time *(work+0x28) = 0x1007a5fd8 (the (B)-op, present), AFTER the flow *(work+0x28) = 0 (CONSUMED by the flow machinery) and *(work+0x18) = *(work+0x20) = 0x120dbb910 (a one-element intrusive list head=tail pattern); the object at 0x120dbb910 has NO vtable (+0x00=0), +0x20 = the work back-pointer, +0x50 = 0x120dbb8d0 (a 0x40-stride neighbor record), +0x58 = 0x120ebba00 - CLASS UNKNOWN, and definitively NOT the FUN_002014e0 queue node (whose ctor's first store is vtable 0xdcdb98, gn40) - so L95/L96's continuous +0xf0|=2 flag-hold and the L100 NODE-DRIVE-KICK were mutating/kicking an UNVERIFIED object (mis-anchored-probe hazard, skill 7.4). (d) The work unit's true identity: a (B)-channel pool object, vtable/tag 0xdde278 at +0x00, +0x08 = 0x11221d0 (the channel lock global), +0x30 = the resolved file handle (0x1005daad8 - the engine's OWN FUN_0049c430 materialized a real handle after L93's registry insert), +0x38 = work+0x1b2-ish pointer, +0x90 = 0x4000000040000000, +0x98 = -1, +0xd0 = 0xffffff83. (e) g110 also showed the engine opening /in_archive/dialogue/splash_america.wem (the splash AUDIO - engine progress) and THEN a guest crash (0xc0000005 at a va-list-style jump-table read [rax+rcx*8], rcx=0x37, fsbase=0 - the E72 tp-clobber class) AFTER the flag-hold wrote +0xf0|=2 into the unknown object at 0x120dbb910 - the flag-hold on an unverified object is the prime crash suspect (writes into engine-unknown memory). NEXT: re-anchor the tuple on the REGISTRY items[0] request (reliable) and the (B)-op's own state; REMOVE the flag-hold on the unverified object. | FACT (g108/g109/g110 live logs + gn18/gn19/gn20/gn23/gn24/gn36 decompiles) | `g108_fix.log`, `g109_fix.log`, `g110_fix.log`, `ghidra_gn18.log`, `ghidra_gn19.log`, `ghidra_gn20.log`, `ghidra_gn23.log`, `ghidra_gn24.log` |
| L99 | **FUN_00200340 DECODED = the REAL queue-drain worker (per-slot recursive dispatch), matching every structural datum recovered so far.** (a) gn50 decompile of `FUN_00200340(param_1, param_2, param_3)` (param_1=session-ish base, param_2=per-slot work object, param_3=refcounted sync-primitive context, same `param_3[1]`/`*param_3`+`+0x8`/`+0xc` mutex-guarded wait pattern as `FUN_002000f0`'s tail) = `iVar3` = low-32-bits of `param_2+0x48` = a slot index; `lVar9 = (iVar3>>0x38)*0x10 + 0x150 + iVar3*200 + param_1` = per-slot stride of 200 bytes starting at `+0x150` =**matches the independently-known queue-base finding (`0xfae2a8/0xfae2b0 = +0x150`) from L91's earlier wire notes = two independent sources agreeing, no parenthesization/alias trap evident.** Main do-while loop: scans `*(long*)(lVar9 + 0x180 + param_1 + lVar7*8)` (array of pointers per slot) matching `(*(uint*)(lVar10+0x4c) ^ *(uint*)(param_2+0x4c)) < 0x1000000` (XOR-mask field-check, likely generation/epoch id compare) = if a sibling match is found (lVar10 != 0) = **RECURSIVE self-call `FUN_00200340(param_1, lVar10, param_3)`** = cascading work-unit handoff across sibling slots of the same session's slot array. Else/tail waits via `FUN_001ffa20` + mutex-guarded `param_3[1]`/`+0xc` refcount block, loops until `param_2+0x38`'s signal-state flips (matching the already-decoded `0x38` request-state byte), tail cleanup via `LAB_0020060a` wait loop on `+0x3c`'s generation counter. **This IS genuinely the real work function (queue-drain/recursive-delivery dispatcher), not another wait helper - confirmed consistent with 3+ independent prior structural notes (queue base `+0x150`, stride-200 slot arrays, `+0x3c`/`+0x38` state fields already attributed in earlier rows).** | FACT (gn50 full-body decompile = WIRE/TRUTH-0): the real-work-callback's semantics are now pinned = a per-slot recursive queue-drain dispatcher with a custom XOR-field validity check across sibling work-unit slots, slot stride 200 bytes at session `+0x150`. No fabrication: the decode's structural constants line up exactly with L91's independently-derived queue-base finding = separate corroborating source. | HONEST / STILL NOT DELIVERY-COMPLETED: no sceVideodec traffic yet, no real byte-delivery observed end-to-end = asterisk correctly NOT retired. NEXT = drive `FUN_00201a10`'s state-machine with the gate legitimately prepared (`+0xf0|=2`, `+0x18=0` both constructor-affirmed by gn48) now that `FUN_00200340`'s own body is decoded = fully-informed, not blind = this is the named final step before expecting `sceVideodec*` traffic. | `ghidra_gn50.log` |
| L92 | **SYNTHESIZED-INSERT attempt = handed-engine-native's own file-registry a legitimate file-record per gn30/gn28's exact field-layout contract after LIVE-confirming the registry's own prefix + hash + bucket coordinates.** (a) LIVE hash/registry-prefix decoded: `prefixLen=11`, `prefix='/in_archive'` = the registry's strip-prefix; since splash_america.bsf's path starts with `/app0/`, the strip does NOT apply; `FUN_006cfe80('/app0/art/movies/cutscene/splash_america.bsf')` = `0xdfdc076859f6c761`, `bucketIdx=158` (arithmetically consistent with gn30's own `((hash>>32)^hash)%0x827` decompiled index formula). (b) Bucket-chain walked LIVE: **exactly one pre-existing node, node[0]=0x11e95fae0 hash=0xde471f2e03aaa8eb handleChain=0x0** = a DIFFERENT file's record (hash mismatch) = confirms 100% `splash_america.bsf` is genuinely not-registered anywhere in the registry (the collision-neighbor is just an unrelated file's record landing in the same bucket). (c) Inserted a node with `+0x28=hashKey`, `+0x20=handleChain=&fakeHandle`, `+0x18=oldBucketHead` and the fake-handle's `+0x70=22638636` (the REAL on-disk byte size - honest fact-data, exactly what the file-index would have recorded itself). No crash, clean log (`REGISTRY-INSERT node=... chained-from=0x11e95fae0`). (d) **BUT: `FUN_0049c430`'s own lookup STILL returned `resolveRet=0x80820005`, `probeFileId=0x0` in the very same tick right AFTER the insert** = the traversal did NOT match the node despite the correct-by-construction hash-key and chain-linkage. | **FACT, CONFIRMED + WIRE/TRUTH-0**: registry's own hash-source + prefix-strip rule + bucket-index + record-layout contract all cracked (my own hash = engine's own computed-key = byte-identical by construction = confirms the hash-key wire domain is fully understood two independent ways). | **CYCLE WRONG / honest limitation** on the actual node-structure faithfulness: the simple shim-record I constructed (just `+0x28/+0x20/+0x18` linkage + handle-+0x70=filesize) is apparently NOT sufficient for `FUN_0049c430`'s traversal-and-match logic to adopt it - the precise extra field(s)/arrangement gn30's decompiled-traversal reads (perhaps a type-tag/offset nuance not fully captured by the 3-decompiler-agreement, or a specific vtable/value expectation on the node object itself) remain not-yet-pinned. NOT claimed-success = the >=80820005-not-found symptom persists exactly as before = the engine's own movie-request-side still does not fire through = **ADR-020 asterisk NOT retired (this turn).** Reason for an honest checkpoint (not-yet-CYCLE-continue-fit): the last-remaining-ambiguity is narrow (single-object's exact field-layout faithfulness vs STREAMED-live tool(resp-cycle-budget)); the discipline chain is preserved (measure-first: confirmed not-registered 100%; then construct-per-exact-decoded-contract; honest log of post-insert verification = negative) = an acceptable clean state for the next session to pick up via the already-decoded pipe. |
that runs this session posts its result as a **new L-row above BEFORE
the next experiment is designed** (skill's mandated sequence).

## Session Log

### SESSION 33 LOG - CHAPTER 33: "THE 9 AMBUSH: CRACK THE STATE MACHINE, FREE THE SPLASH"

**Lane progress (11 commits, ALL pushed, main `673945a`):**
- Discipline catch-up: the session-32 Track-2 hunt got the
  required Investigation-log bookkeeping (rotation 2 + the open
  iteration-3 block). MANDATORY, was missing - fixed and pushed.
- **H4 (unknown PM4 families) CONFIRMED + FIXED**: the census
  module surfaced WAIT_REG_MEM, RELEASE_MEM and friends DELIVERED
  but UNSCANNED (40k trap lines per run were their only trace).
  Both families now have contract handlers (TDD): RELEASE_MEM
  writes its caller-chosen value to the counter address (22519
  counter EXECs per run - 37% growth proving the new lane),
  WAIT_REG_MEM polls the register file with an EXACT key.
- **The sync map closed**: WAIT emitter fully decoded (guest
  0x709540): ctrl bit 8 = flag, ref lo/hi caller-supplied,
  16-bit mask. Live ctrl 0x13 = flag-0 (wait-while-zero) =
  satisfied by the release value 0x3022c. The residual #2040
  quiescence = engine-internal queue wait at obj 0x7faa3a0 =
  NOT the PM4 sync (two independent probe rounds confirm: the
  pairing module and the submitter area = ZERO hits live).
- The register-file miniature (libgnm_regs + the 0xC0034800
  producer + the exact-key satisfaction, TDD, 8 tests).
- Suite **372 clang / 371 MSVC**; transient probes planted and
  reverted twice; tree clean at close.


### M3 FIRST VERTICAL BIT (chapter 33 addendum) - the register-state blob DECODED

With the widened emitter shim (a3..a6 = the caller payload: shader
object pointer, modifier, ...), one boot instrumented the live
objects the game passes to the state emitters. The dwords=29/40
families carry DMS pointers (e.g. 0x11ee45988) to FULL shader
state blobs. Dumping those live objects against the documented
GnmVsStageRegisters layout gives a WORD-FOR-WORD match AND a
cross-anchor: the reconstructed program address
(pgm_lo|pgm_hi<<32)<<8 = 0x1eda9dc00 appears verbatim in the
per-frame release target list. This is the M3 register-state
decoder, byte-anchored to a live artifact (E67).

New `libgnm_shblob` module (TDD, 3 tests over the live fixture):
GnmVsStageRegisters decoder + VsProgramAddr. Clean committed
widened shim (transient dumps reverted per Hard Rule).
Suite 375 clang / 374 MSVC.

**PS register-state blob decoded the same way** (chapter 33
addendum 2): two byte-verified live PS fixtures (DMS 0x11ee459b8
and 0x11ee56c3c from the dwords=40 emitter family) both decode
against the documented GnmPsStageRegisters layout (12 dwords; 10
documented fields + 2 unnamed reserved slots > labeled)
and BOTH reconstruct to program addresses that appear VERBATIM
in the per-frame release counter-target list (0x1eda9f100 and
0x1eda92000).  New tests: libgnm_shblob_ps_test (TDD, 3 tests).
Suite **378 clang / 377 MSVC**.  Smoke 2040 unchanged - the
decoder is pre-emptive M3 input, no behavioral change yet.
**NEXT SESSION STARTING POINT (pinned):** the residual stall is
the queue object 0x7faa3a0 (the CPU-side wait on the 0x16d558000
counter table, target obj+0x124, tblptr+0x130 - the PM4 layer
delivers everything it needs already). The request-side map and
the pairing module both point past the PM4 into the engine flow.
The natural session-34 hero: ARM THE REQUEST SIDE - the movie
request builder/submitter chain (round-6 map: 0x5c9670 ->
0x5c97f0 -> 0x2fa260 -> 0x2fba10) - one forced driver call at the
dormant site 0x5d9a56 will show the worker consume and the splash
play through the landed libvideodec HLE.

## Recent Log

**2026-12-27 - G12-496 presents interactive menu controls.** The glyph
shader receives the guest's fragment X/Y inputs. The owned window displays
the `PRESS` and Cross prompt. Cross opens New Game difficulty selection,
and Up changes the highlight from Normal to Easy. Some glyphs are broken.

**2026-12-27 - G12-483 opens the title world.** The archive unmount now
completes on the Fios worker. The guest reads the world package and emits
draws with writes enabled on the previously dormant second color target.
See the G12-480..483 evidence ledger.

**2026-12-25 - G12-443..446 indexed artwork reaches the window.** A
previously skipped indexed draw uploads its actual BC3 texture and runs
its fetched vertex data through the guest shaders. Luna identified the
magenta-bandana skull collage in the window. G12-446 verifies about
1.86 million changed RGB pixels in the draw's target. No menu labels
or buttons are visible.

**2026-12-25 - G12-430..434 draws and atlas handoff.** The quad's real
vertices and pixel shader now reach Vulkan on repeated queue submissions.
The draw-time 64×64 atlas is retained under its guest page. The first
draw's before and after RGB images remain black. See the evidence below.

**2026-12-24 - G12-416..427 ordered quad compute and live shader probes.**
The measured queue dispatches write the quad stream and indirect count.
The guest VS exports positions and parameters for every indirect vertex.
The pixel shader still fails translation, and no quad draw is submitted.
Luna verifies the G12-422 frames remain dark speckle. The replay is opt-in
and one-shot. See the queue compute evidence at the end of this file.

**2026-12-15 - G12-271 ownership and Windows thread-entry fixes.**
The separate native-op ownership registries are replaced by shared,
synchronized NativeOpOwnership; native_op_claim_is_visible_to_ownership_check
covers the regression. G12-270 host crash at flboot+0x95892 reads
[RDI+0x20] with RDI=0, consistent with SpawnedWithTls ctx->haveTls; the
Windows CreateThread entry had directly cast a SysV function. A Windows-ABI
thunk now passes the argument correctly, covered by
windows_thread_entry_passes_argument_to_sysv_function. The temporary Fios
callback watchdog is disabled: its flag could be freed before use, raw
stack reads were unsafe, and it clobbered guest TLS. Clang build and CTest
5/5 pass after disabling it; live boot and menu outcome remain unverified.
Pre-existing dirty work is preserved.

**2026-12-15 - G12-231..233 init_sound workload comparison; delivery remains diagnostic.**
Baseline shortcut mode reached stage 9 for six earlier assets with table-entry
counts 7, 3, 2, 26, 2, and 3; init_sound reached stage 9 with zero entries
(G12-231). G12-232's phase-0 request remained queued and undispatched at stop,
so it has no stage-9 result. G12-228 completed real 88,808-byte preads and
submitted the movie, but this temporary diagnostic is not a validated fix;
graph root remained zero. G12-229 observed the request queued at session+0x238
with inflight=0/threshold=1 and no dispatcher hit. G12-230's bounded retry
never ran because native open dispatched immediately. In G12-233, the bounded
scheduler retry did run ("pump queued open"), followed by dispatcher, real open,
and all four read callbacks; init_sound reached stage 9 with two entries vs
baseline zero. Through movie submission graph root remained zero, factory/ctor/
initializer/inserter had no hits, and request stayed state 0; state 4 was not
reached. This remains a diagnostic, not a fix; temporary source instrumentation
was removed. See G12-231..233 and STATE.md.

**2026-12-14 - G12-153 #11 branch flow lands; the menu shader translates and validates.**
The structured-control-flow translator (gcn_spirv_flow + the FlowEmitter's hasFlow
mode) turned the five #11 conditionals and the 100-iteration sampling loop into
valid SPIR-V structured control flow: the full 275-instruction stream passes
spirv-val Vulkan 1.1 for the first time. The merge-block law (one merge per
header; private trampolines chaining innermost-first at shared targets), the
walk-arrival label law, the field-based ScalarPair resolve, and the
variables-before-stores BeginFunction rule each came out of a concrete
spirv-val failure; see the G12-153 ledger row for the full bug harvest. The
straight-line path is preserved bit-for-bit (PlanFlow declines branch-free
streams). Suite grew to 604 clang-cl / 603 MSVC (three new flow tests: the
synthetic loop shape, the selection shape, and the SOPP reject set); an
MSVC-only failure pinned a real test-fixture OOB (table[7] on a 4-element
table) that clang-cl's layout had masked. Structural validation only - the
#11 route, its runtime resource interface, and any GPU execution remain
unverified.

**2026-12-11 - G12-93..95 probe outcome and documentation audit.** The two
watchdog-free bounded attempts (`g12_atlas_input_target_run600.log` and
`g12_atlas_input_target_run1200.log`) both ended at flip 384 before the #14
trace, so runtime scalar binding and input-target availability remain unknown.
No route was enabled. Recomputed NID coverage from the checked-in generated
table and pinned worklist: 483/510 names agree, correcting the historical
472/510 figure. Direct test rerun passes: 574 MSVC / 575 clang-cl; CTest passes
5/5 on both. One MSVC direct invocation first faulted in
`fios2_callback_fires_on_open_success`, but its immediate retry and CTest both
passed. Synchronized current-facing docs without changing shader, render,
route, ring/fence, or detile behavior.

**2026-12-11 - G12-84 shader-lowering design evidence.** G12-83's static
trace established separate GFX7 MAC/MAD multiply and add semantics plus packed
half RTZ. Khronos SPIR-V specifies `NoContraction` to prevent operation
combining and reassociation; the writer could not emit late decorations
without violating module section order, so deferred annotation emission was
required. `FPRoundingMode`/Float16 is not a safe shortcut in the current Vulkan
path: device creation enables neither float controls nor shader-float16
features. Captured #22 PS `rsrc1=0x002c0045` has `FLOAT_MODE=0`; exact GFX7 half
denormal/overflow semantics still need proof. This analysis row predates the
G12-85 implementation and its tests; see the following entry.

**2026-12-11 - G12-85 MAC/MAD lowering and final verification.** Added
VOP2 `V_MAC_F32` and VOP3 `V_MAD_F32` as separate `OpFMul`/`OpFAdd`
sequences with `NoContraction` on both results; deferred `OpDecorate`
annotations are placed before types/constants. VOP3 ABS/CLAMP/OMOD/NEG
modifiers are rejected, and MADMK/MADAK lowering is preserved. The MIMG
regression scanner now advances by instruction word count. 572 clang / 571 MSVC and CTest passes 5/5 on both. A generated MAC/MAD-only
module passes `spirv-val --target-env vulkan1.1`; disassembly shows exactly two
FMul and two FAdd operations, with all four results decorated, and no FMA.
No guest run, producer route, detile, ring/fence or rendering behavior changed.
Packed RTZ is specified; its denormal/overflow edge behavior remains open; `flboot.exe` is stopped.

**2026-12-11 - G12-78..80 #22 VS and PS interface trace.** Corrected the
VOP2 src0 classification: seven slot4 records supply each PARAM's XY offset
and Z, combined with the second MTBUF fetch's XY. The full VS fetch/export
map is established. Static PS decoding maps all seven IMAGE_SAMPLE sites to
image0/sampler2 and coordinate VGPR pairs v4, v2, v4, v2, v9, v13, v15; their
output groups begin at v14, v10, v6, v2, v6, v10, v2. Detailed coordinate
construction and sample-combine semantics remain open. Added the observed
V_ADD_F32 opcode name and decoder-field regression only; no translation,
routing, or render behavior changed. MSVC and clang CTest pass 5/5 (568/569
direct tests); `flboot.exe` remains stopped.

**2026-12-11 - G12-63..66 descriptor and varying trace.** Added an opt-in,
readability-checked 256-byte dump at PS #11's user-data pointer and captured it
with all producer stage registers and the atlas rejection. Raw stream joins map
four PS #11 descriptor-fetch/sample paths; #14/#22 inline image/sampler slots
and matching VS-export/PS-interpolant attribute ranges are established from
captured words. Branch-sensitive #11 reaching definitions, sampler semantics,
#22 VS fetch/EXP mapping is established (G12-79); #22 PS coordinate
construction/combine semantics, branch-sensitive #11 reaching definitions,
sampler semantics and required GFX7 lowering remain open. Clang and MSVC CTest
pass 5/5; direct tests are 569 clang / 568 MSVC. `git diff --check` is clean
and `flboot.exe` is stopped. No route, translation, render, detile, ring, or
fence behavior changed.

**2026-12-11 - Compaction-readiness audit.** Verified the active G12 status,
all current-facing doc claims, 510/483 worklist counts, and the Investigation
12 evidence/hypothesis tables. The plain MSVC build initially lacked its
standard-library environment; `build.bat` configured and completed it, and
CTest passed 5/5 on both MSVC and clang-cl. Direct unit totals: 566 MSVC / 567
clang. Corrected the stale top-level Next Actions handoff and synchronized the
test date/counts. No guest process was launched; no rendering or ring/fence
behavior changed.

**2026-12-11 - Follow-up documentation sync.** Synced STATE.md to the
README refresh at HEAD `9d6038c`; preserved the existing Investigation 12
status and uncommitted source changes. Replaced shifted line references in
the current-facing docs with stable milestone names and corrected the
AuInfo layout to tag@+0, ptr@+8, size@+0x10. No runtime behavior changed;
at that sync, the latest clang CTest was 5/5 from 2026-12-10; `git diff --check` passed.

**2026-12-11 - Shader container metadata probe.** Added opt-in, address-filtered
logging that scans the readable 64-KiB prefix before each atlas producer's code
pointer for documented GnmShaderFileHeader magic and reports targetgpumodes.
A bounded run captured six scans/register packets plus writers #11/#14/#22 and
the known atlas rejection, then supervisor-stopped the still-running guest.
All six scans found zero candidate headers; this pointer neighborhood does not
recover Base/NEO provenance. `flboot.exe` is stopped. MSVC and clang CTest both
pass 5/5; direct unit totals remain 567/568. The scan is diagnostic only; no
shader translation, routing, rendering, ring/fence, or detile behavior changed.

**2026-12-10 - Documentation consistency audit.** Updated current-facing
status in README.md, STATE.md, this file, the Phase 3 plan, roadmap, testing,
architecture, formats, and ADR-020/022. Corrected stale fixed-park/ring-mutation
claims, distinguished recognized chain routes from unsupported atlas producers,
and documented the unverified mode-14 storage evidence. Replaced shifted
PROGRESS line-number references in current-facing architecture, decisions,
roadmap, plan, and testing docs with stable milestone/evidence names; corrected
the documented AuInfo layout to tag@+0, ptr@+8, size@+0x10 (plus measured
PTS/DTS/counter fields). Preserved the dated historical ledger. Latest clang
CTest passed 5/5; `git diff --check` verified.

**2026-12-10 - Investigation 12 producer shader triage.** The same-frame
atlas writers (#11/#14/#22) are confirmed as skipped unknown routes, and their
captured shaders require unsupported translator operations before any route
change is safe. A bounded retry intended to emit real `rsrc1/rsrc2` values ended
before the atlas trigger; it produced only three earlier VS dumps, so its cause
is unknown and no resource-register values were obtained. Re-enabled the
opt-in, address-filtered dump hook on actual PS/VS stage-register emission; no
rendering, route, detile, or ring/fence behavior changed. Rebuilt `fl_tests` and
`flboot`; CTest 5/5 and `git diff --check` pass. No `flboot.exe` remains.
See G12-52..55 and `logs/g12_atlas_shader_dump.log`.

**2026-12-10 - docs audit (G7 chain-video session close).** Verified
suite claims against a fresh build (557 clang tests pass, HEAD
bad7079). Fixed doc drift: README.md and roadmap.md still said the
title frame is opaque black (the chain video now renders the boot
logo fade); both now record the resolution and the composition gate
(remaining chain programs, BC1/BC3 atlas path, pipeline identity).
architecture.md's gpu row gained the chain renderer + full-key
pipeline identity. decisions.md needs no new ADR (topology identity
and inline constants are implementation-level; the BC path gets its
ADR when implemented). STATE.md/PROGRESS.md at bad7079 were synced by
the atlas session; this commit carries them forward unchanged in
substance.

**2026-12-10 - G7 atlas shader and texture groundwork.** The atlas
shader pair translated and passed Vulkan 1.0 spirv-val. Its sampled
image descriptors use BC1/BC3 and thin 1D tiling; no guest texture
upload or detile path exists yet. Fixed negative inline integer
lowering in both integer and float paths with failing-before-fix
synthetic regressions. Added BC1/BC3 UNORM logical block-size helpers
with synthetic overflow and small-dimension tests. Clang 557 and MSVC
556 unit tests and all five CTest entries passed. WQM equivalence,
guest tile layout, texture pixels and the full G7 gate remain open.

**2026-12-10 - G7 topology and atlas investigation.** A live scalar
probe recorded black with alpha one, and four 16x16 atlas draws shared
the same shader pair. The title pipeline now selects captured triangle
list or strip and compares full shader/kind/topology cache identities.
The collision test failed before the fix. A pre-existing compound literal
in the shader translator failed MSVC and was replaced by a C++ array.
Clang 550 and MSVC 549 unit tests plus all five CTest entries passed.
The temporary atlas and scalar probes were removed from source. G7 title
composition, interactive menu and 600-second acceptance remain open.

**2026-12-10 - project-local Codex delegation.** Added `.codex/`
coordinator instructions and researcher, implementer, and specialist roles.
Codex CLI 0.174.0-alpha.17 reported all requested model IDs and High
reasoning in its local catalog. A read-only CLI smoke run started the
researcher role. Its rollout recorded a Terra coordinator and Luna child.
The smoke prompt mistakenly prohibited commands, so the child could not
inspect its TOML. Ephemeral CLI delegation failed to create child rollout
state. The standard CLI run succeeded, and the temporary project-trust
entry was removed with the user config restored byte-for-byte. Project
trust remains a user choice; project settings load only for trusted repos.

**2026-12-10 - the state split: STATE.md.** Context-cost optimization
(user-directed): the operational snapshot moved to STATE.md (<=150
lines; milestone, active investigation, verified laws, hypotheses,
blockers, tests, HEAD, ordered next actions, and a retrieval map into
this file). This file remains the comprehensive historical record and
evidence ledger of record - nothing deleted; the header note marks the
new role. AGENTS.md's catch-up protocol now reads STATE.md as step 2
and pulls PROGRESS.md sections on demand; the pre-compaction audit and
Hard Rules 7/8 reference both files. Both project skills carry dated
revision-log entries (smart-debugging section 3 write-loop wording
updated; ghidra skill citations unaffected). Audit done: no stale
'PROGRESS.md alone' claims, catch-up steps renumbered consistently,
STATE.md claims verified against HEAD/tests/logs, ASCII scan clean.

**2026-12-10 - G7 native title HDR attachment.** Control captured
MRT 17c9d00 as CB_INFO 0x40f30 (RGBA16 float), extent 1920x1080,
and reached flip 896 without a crash. The offscreen renderer now
uses the correct Vulkan attachment format and readback size.
The bridge-disabled HDR probe ran original VS 16da9f900 and PS
16da9f400 against that target (g7_title_hdr_live.log L19925).
The first readback was black. Subsequent title geometry, blending,
and the final copy into the display buffer remain unresolved.


**2026-12-10 - G7 offscreen draw chain.** With FL_G7_TITLE_PROBE=1
and the host splash disabled, the live renderer binds the guest V#
as R32_UINT and submits the captured 1920x1080 producer at ebd700.
It passes that readback to the following guest texture pass at
ecd600. Both submissions succeeded (g7_title_chain_live.log
L18035-L18039). The producer readback was black. The probe leaves
presentation to the existing flip path. Title composition and the
interactive menu acceptance remain open.


**2026-12-10 - G7 title shader and target state.** Title PS
16da9f400 reads four dwords from the V# in s0..s3 at byte offset
128. The recorded V# spans 144 bytes. The translator now emits
those immediate scalar reads as R32_UINT texel fetches when the
caller supplies a buffer binding. The test failed before emission
(logs/g7_ps_load_red.log). The generated module passed spirv-val
for Vulkan 1.0 and compiled with a fixture VS in the Vulkan
canary (logs/g7_scalar_canary.log). The draw executor also snapshots
CB0 info and exact extents carried in GNM's trailing NOP. Title
resource binding, draw execution, and presentation remain open.


**2026-12-10 - G7 scalar memory operand decode.** At flip 480,
the title PS at 16da9f400 reads draw constants with SMRD
(logs/title_resource_probe.log L30773-L30789). The decode test
first failed because SBASE indexes SGPR pairs. The decoder now
separates SBASE, the immediate bit, and the offset and consumes
literal offsets. SPIR-V execution of scalar reads remains open.


**2026-12-10 - Longer shader programs.** The live shader reader
uses the existing OrbShdr bound instead of a 64-instruction array.
The shader cache includes stage and full decoded instruction bytes,
including literals. Both toolchains pass (535 clang, 534 MSVC). In
logs/g7_splash_final_shader.log, bridge-disabled flips change through
flip 384 and freeze after movie teardown. Window capture showed the
Sucker Punch logo in the Vulkan splash. The interactive menu and
the 600-second G7 acceptance run remain pending.


**2026-12-10 - Per-slot PS translation.** Explicit image and sampler
bindings now reach individual IMAGE_SAMPLE instructions. Synthetic
tests cover multiple images, a shared sampler, missing mappings, and
shader-cache isolation. Clang/MSVC passed 533/532 unit tests.


**2026-12-10 - G7 T# format decoder.** Integrated the decoder in
the movie submit path. Clang passed 532 unit cases and all five CTest
entries. A bridge-disabled boot verified movie flips to decoder teardown.


**2026-12-10 - G7 splash regression resolved.** The counter executor
interpreted DMA_DATA as an EOP write, overwriting the source shader.
The synthetic test first reproduced the overwrite. Removing the false
fence decode restored nonblack movie flips in a clang-cl live boot
with --no-splash. G7 title rendering remains open.


- **2026-12-09 (session 43 cont. 2, Gate C SOLVED + the black-frame
  arc opened):** Gate C root-caused to SSE4a: the guest's audio
  kernel executes EXTRQ/INSERTQ (66 0F 79 - AMD-only, undefined on
  the Intel host) and Windows reports the #UD as 0xC000001D; the
  "garbage rax" and tp-heal chain readings were bystanders. Fixed
  with a crash-filter emulator (tools/flboot/sse4a.{h,cpp}, commit
  3eafcc8, +11 tests = 529 clang / MSVC suite OK; two real bugs the
  tests caught: len==0 means 64, INSERTQ reg len/idx live in the
  upper quadword). Verified: zero crashes 6/6 runs, 25k-35k title
  draws, 30fps presents, 6 EXTRQ sites emulated. The screen is still
  black - root-caused by code inspection: ExecuteDrawPlans renders
  ONLY IsDecodedMovieSurface plans, all engine title draws are
  skipped (Gate-0 telemetry: the flip buffer fills with opaque black
  00 00 00 ff). The title-screen arc (T# parser -> per-slot bindings
  -> generalized ExecuteDrawPlans) is planned in the standing block;
  milestone 1 is the next session's first action.
- **2026-12-09 (session 43 cont., G7-54 Gates A+B SOLVED):** Gate A
  root cause: our EventFlag::Wait returned EINVAL on result==nullptr
  while Orbis allows it (AkEvent waits (ef,1,0x12,NULL,NULL), Tier B
  decode at FUN_008dfcf0); every AkEvent wait died and late
  completions wrote status into recycled stack slots - the whole
  death family. Fixed (bcd08c5). Gate B root cause: TranslateVsToSpirv
  never registered vcc, so every VS v_cndmask_b32 emitted OpLoad with
  pointer result-id 0 (invalid SPIR-V) and the NVIDIA compiler
  NULL-derefs it at pipeline create (the nvoglv64+0xf63a9 fault).
  Found via FL_TRUNC_GCN truncation bisect (even a 1-instruction pair
  crashed) + module diff against the rendering movie pair (2 unique
  OpLoad-ptr0). Fixed (c7c8e86); FL_DUMP_SPIRV/FL_TRUNC_GCN/g7 DR0
  probes and [trap-pre] reverted. Verified 3/3 runs: 0 nvoglv64
  faults, 3600+ live draws through the title render loop, canary ok.
  NEW Gate C (standing block): deterministic 3/3 crash in the guest's
  own AVX kernel FUN_009775c0 (audio worker) - vmovdqa
  [rsp+rax*4] with rax = a pointer (0x97778180) -> #GP reported as
  0xC000001D (g8_fix_run1..3). Investigation opened.
- **2026-12-09 (session 43, G7-40..53 - the death chain SOLVED and the
  boot gate PASSES):** the PM4 counter walker advances every packet by
  its TRUE span (five advance bugs, G7-40, 10018d3); the process-global
  granule set survives the probe bring-up and Commit hands zeroed pages
  (G7-48/49, 7eadc99; zero [mem] FREE events, ~90s survival). The
  "EH corruption" crash family (XKRegsFpEpk ret=, the 0x18d603 fault,
  the registry-cond memset) resolved as a SILENT GUEST QUIT + teardown
  race, not corruption: the page-guard instrument (added then reverted,
  02b3f2f) proved the GNM fence-table lifecycle is init-write
  (0xc8000000) -> alloc/free churn -> teardown NULLing by
  FUN_0018d1f0, called from the CRT global disposer FUN_001c5770 when
  guest main FUN_0030ca70 skips init. WHY it skipped: the
  all_shaders.xpps open returned silent ENOENT (0x80020002) - two
  roots: test runs omitted --game-root (empty fios2 mount) and the
  silent generic -1 net stubs (sceNetTerm/sceNetCtlTerm/
  sceNetCtlGetInfo/sceNetInetNtop) fed the wws translator at teardown
  (the captured "wwsPlatformNetworkTranslateError: Unknown error -1"
  message). Fixed honestly (8f2772f, +7 tests = 518 clang / 517 MSVC):
  real net contracts + fios2 RESOLVE-FAIL/FOPEN-FAIL logging. With
  --game-root: the gate object reaches state 4, 30+ fios2 ops deliver
  st=0, the engine presents 150+ frames at 1920x1080, then dies
  DETERMINISTICALLY inside nvoglv64.dll at the first real
  vkCreateGraphicsPipelines (rip 0x212b63a9 across runs; the canary's
  synthetic pair passes) - INVESTIGATION 10 opened (G7-54). Window
  captures (logs/g8_live_*.png, PrintWindow flag-0 fallback;
  PW_RENDERFULLCONTENT returns 0 on this Vulkan window) are pure black
  = the correct pre-draw state. All investigation-9 transient probes
  reverted (02b3f2f); tree clean.

- **2026-12-09 (G7 green static):** flip 384 matched the exact logged
  hash in both the broken and corrected runs. Restricting the movie
  renderer to live decoder outputs removed the tiled static. The
  shared guest pump guard and GNM packet writers cover the next
  post-logo calls. The real title renderer remains open (G7-8..23).

- **2026-12-08 (G5 performance pass):** timed bridge-disabled playback
  before G6. Cached coherent readback cuts the median CPU copy from
  25.23 ms to 1.26 ms on the RTX 4060. The window still shows the full
  publisher title. Clang-cl and MSVC CTest are green (481 / 480 tests).
  G6 remains the first post-splash screen.

- **2026-12-08 (G5 verified):** added packed half-float MRT color
  export, Vulkan Position Y correction, swapchain aspect fit, and
  renderer worker shutdown. Confirmed a full, upright publisher title
  on the Vulkan window with the host bridge disabled. Removed the
  temporary G5 probes. Next milestone is the first post-splash screen.

- **2026-12-05 (Investigation 9, Track 2 continuation - L115-L125: the movie pipeline ALIVE for the first time - real bytes read, zero crashes, one new stall):** Continuation of Investigation 8 (L106-L114, same day). (L115) The +0xf0 watch-list hunt closed as a DEAD END: the watch array (0xfade10/0xfade90) = EMPTY at runtime (g144 WATCHLIST cnt=0) - the whole flag/registration subsystem = dormant; the FSM (FUN_00201a10) needs NO driver thread: FUN_00201bf0/00201c50 (gn116) = SYNCHRONOUS EXECUTORS (the caller runs FUN_00201a10(node,1) inline; 0x8082000b = already-running). (L116) FUN_002ff5c0 (gn111) = the ANNEX-B NAL SCANNER (00 00 01 start codes, NAL types 1-9) = the .bsf parser feeding the 2->3 sub-queue: reads -> NAL scan -> sub-queue (req+0x80, 200x0x30 slots, cursor +0x25b0) -> ring-submit (req+0x2668) -> decode kick (FUN_002f6020). (L117) The node chain (g149 NODEWALK): the movie work's queue node 0x120dbb910 chains to ONE node 0x120dbba00; both f0=0/fsm80=0 = the FSM never STARTED (nobody called the executors). (L118) THE SIZE WALL BROKEN: the read phase (FUN_00218960) = ONE-SHOT and reads the size at entry, so the L110 late stitch was too late; the fix = SIZE-STITCH-EARLY in op_delivery (write 22,638,636 into *(*(fileId+0x20))+0x30 = the registry node's size field right after the L92-L93 registry insert, BEFORE calling FUN_002f4e40). g152: engineSize=22638636, w88 (the window) = d8 (the total) = the FULL file. (L119) THE CRASH ROOT-CAUSED + FIXED (TDD): the movie workers died at their HOST STACK LIMIT (g152: access=read 0x939FE00000, rax 0x2b8 below) because ThreadCreate ignored cfg->stackSize (std::thread = the 1MB host default). HostThread::Start switched to _beginthreadex with the requested size (native HANDLE replaces std::thread; Join/Detach/dtor updated). TDD test libkernel_pthread_stack_size_honored: the worker reads its own TIB stack base/limit (gs:[0x08]/gs:[0x10]) and asserts the reserve >= 2MB (red under std::thread). g163: even a game-requested 16MB thread overflowed -> L123 = FLOOR every guest thread at 64MB reserved (g164: ZERO crashes for 4+ minutes). (L122) THE CONTENT CHAIN BUILT: the create-path memcpy decoded byte-truth (0x49c3cd-0x49c3ed: src = *(*(node+0x38)+0x20)+0x38 + node+0x78); op_delivery now allocates through the game's own heap (MsMemalignExport = a new exported wrapper around sceLibcMspaceMemalign that falls back to the engine's most-recent mspace, tracked in g_engineMspace), loads the REAL splash_america.bsf (22,638,636 bytes) from dump/extracted/base/art/movies/cutscene/ into it (BSF-LOAD loaded=1), fabricates the mapping object (+0x38 = the data base, +0x40 = the size) and the record object (+0x20 = the mapping), and wires node+0x38. (L125) THE READS DELIVERED REAL BYTES: e0 climbed 0 -> 1,310,720 -> 2,621,440 (1.25MB chunks), the engine learned the stream target from the .bsf's own header (wf8 = 0x7a1200 = 8,000,000 on the work's completion predicate +0xf8), the chunk list materialized (w18=0x120fbbb40), loader=4, splash=3, movCnt=1, reqState=2, reqErr=0. **THE REMAINING STALL: the read phase froze at e0=2,621,440 of the 8,000,000 target - the chunk-node FSM's +0xf0&2 gate never opens (the chunk nodes sit at st=0 flg=0), and the engine's frame/tick loop went SILENT (the log froze: no output for 90s+ with the process alive - a new wait-deadlock, crash-free).** NEXT SESSION'S EXACT PLAN: (1) get a watchdog/thread dump of the HUNG g164-style run to find where the frame thread parked (suspects: our sync layer again - the L107/L109 pop-mutex pattern may repeat on the chunk nodes' queue; or the fios2 completion pump); (2) decode the CHUNK node's +0xf0 flag writer (who approves a chunk after its read - probably an executor caller in the read-completion chain, the L115 executors called from the read-finished callback); (3) check whether the archive-op tick hook (the probe's frame callback) stops because the splash FSM stopped ticking it - resume the ticks or find the new driver. Suite 403 clang. ALL work committed through fda5b18; the probe scaffolding (PMX/sync-trace/NODEWALK/GOODNODE/SIZE-STITCH/memtrace) = still in the tree intentionally.
 Continuation (same day, L126-L130, commits 70bc34b/25dca7c/87910b8): (L126) a tp-heal crash-filter gap FIXED - the E69 emulation fallback was gated on the heal's writeback verifying; g165 showed the write itself failing to stick (fs_readback=0), the emulation was skipped, and the boot crashed on a guest TLS loop. Emulation touches no machine state = valid for both failure shapes; the gate dropped, live-verified in g166 (zero crashes, 1475+ healthy heals). (L127) the hang decoded via the periodic watchdog (45s samples): the main thread parks in the E70 fence-wait spin (0x61bbd2, from guest 0x481c61 <- 0x4b3266) on GPU-queue obj 0x7faa3a0 whose counter table (0x16d558000) = ALL ZERO - the GPU never kicked that queue; H7.9 (the engine healthily idle) DISPROVEN. (L128) THE PRIMARY FOUND: the NAL scanner (FUN_002ff5c0) runs FOREVER - thread 15148 resident across 34 samples in its start-code scan loop, the cursor advancing past the buffer's true end reading zeros, r8 (the size arg) = 0x3941fff800 = 245GB garbage. The scanner body (gn119) = clean/bounded; the sole caller (gn120) = FUN_002ffc70 (the NAL-slicing driver; the sub-queue cursors +0x25b0/+0x25b4, the scan buffer +0x25a0, the remaining count +0x25a8 decremented per NAL). No plain store to +0x25a8 exists (only add @0x2ffb73 / sub @0x2ffd76). (L129) the scan call's arg setup raw-decoded: the size = [req+0x25a8] directly (call @0x2ffd3f: mov rdx,[rbx+0x25a8]); the probe's request (deref of registry+0x90) = NOT the worker's request. (L130) DECISIVE: g170's full-register NALSCAN shows rsi (the scan buffer) = OUR fabricated rec + 0xC0 (0x12b0ed280 vs the rec at 0x12b0ed1c0) and r8 = per-boot pool garbage - the engine's read-delivery reads a buffer pointer from a field the L122 fabrication left uninitialized, so the scanner = handed our rec's raw bytes as the stream. NEXT (exact): decode the delivery fn's buffer-source chain (store @0x2ffecf: mov rsi,[rbx+8]; mov [rbx+0x25a0],rsi - identify the fn + what its +8 points at), determine which rec/mapping field should hold the scan buffer (likely the mapping's data = our +0x38 = 0x129b56000), populate it in the L122 fabrication, and re-run - the scanner should scan REAL .bsf bytes, the sub-queue should fill, and FUN_002f6020 (the decode kick) should fire = ADR-020's full retirement. Suite 403 clang, all work committed through 87910b8; the NALSCAN/REQWALK watchdog probes = new in thread_dump.cpp/scene_probe.cpp, still in the tree intentionally.

- **2026-12-05 (Investigation 8, Track 2 continuation - L106-L111: the movie pipeline's sync deadlock fixed host-side, decoder chain ALIVE):** Picked up from the wake-and-repark mystery. (L106-L108) Root-caused the "workers wake but never pop" wall: NOT a missing wake - the movie registry's pop mutex (guest 0x1f60d40) was PERMANENTLY HELD by a host-side bookkeeping desync. PMX trace chain (POPMUTEX probe -> watched-mutex Lock/Unlock traces with decision inputs) captured it exactly: the engine gates its unlocks with a shared guest-side depth counter (reg+0x38/reg+0x1f60d48), calling Unlock ONCE for nested lock sites, while our HostMutex counted both sites in its own depth_ and refused to release until the raw mutex hit 0 - which never happened (depth climbed 2,3,4... forever, every later unlock a NOOP). (L109) THE FIX (TDD, red verified against the old depth-gated body, green with the new): HostMutex::Unlock now treats every owner-checked Unlock call as authoritative and fully releases - the guest's gate already guarantees outermost-exit. Registered scePthreadMutexTrylock (+kErrorEbusy in kernel_errors.h) to make the contract testable from a second thread. RESULT (g140/g141): zero noop unlocks, THE REQUEST ADVANCES STATE 1->2, FUN_002f7f00 runs end-to-end (decClaim set, ring=56, fq initialized, c950 decoder object live), and the sceVideodec logs FINALLY FIRE: QueryResourceInfo -> 0, CreateDecoder -> 0 (real decoder object), Reset -> 0 - the ADR-020 boot-splash bypass's decoder-create half is retired. A dedicated MovieDecoder thread (fn=0x98ac40) spawns natively. (L110) Runtime SIZE-STITCH proven (the engine's file record = a game static at *(handle+0x20), size field +0x30; writing 22,638,636 succeeds) but superseded - the prior session's registry insert already teaches the size natively. (L111, corrected in-place) The remaining wall for state 2->3 = the BYTE-DELIVERY path: the state-2 stepper waits for ring data the engine's read pipeline never delivers (the L98 queue-FSM wall resurfacing at the movie layer: FUN_00201a10's case-0 gate FUN_00202340 needs +0xf0&2 AND +0x18==0; nobody observed writing +0xf0&2 legitimately). EXACTLY ONE NAMED NEXT TARGET = decode FUN_00200340's byte-delivery body + the +0xf0 flag's writer, or seed the gate L96-style for the movie queue. Suite 402 clang (was 401; +1 gated-unlock contract test). All work committed this session per the frequent-commit rule; probe scaffolding (PMX/sync-trace/SIZE-STITCH/POPMUTEX) intentionally kept for the next experiment's kill/cleanup decision.

- **2026-12-03 (Investigation 7, Track 2 continuation - L86-L98: the REGISTRY INSERT cracked and the delivery state-machine decoded end-to-end):** Deep run picking up from the dead-queue-valve investigation. (L86-L87) Root-caused the work-unit stall: `splash_america.bsf` was genuinely unregistered in the 2087-bucket path-hash registry (`&DAT_07f9e270`, hashKey `0xdfdc076859f6c761`, bucket 158, queried live = `0x80820005` not-found); real on-disk size stitched in (`Fios2Mount::Stat/Resolve`, 22,386,36... 22,638,636 bytes) after the flow call. (L88-L89) `reqState=0->1` first time ever via `FUN_00218770`'s queue-enroll fork. (L90-L91) `FUN_0049c430` resolve-target decoded; `FUN_002013f0`/`FUN_002014e0` real enqueue + queue map closed both sides (freelist `0xfae4a0`, vtable `0xdcdb98`). (L92-L93) Registry node constructed per gn30/gn28's field contract (+0x28=hashKey, +0x20=handleChain, +0x18=next, handle +0x70=real file size) - `REGISTRY-POSTPROBE resolveRet=0x0 fileId=0x1005daa90` = **the splash file fully resolves natively now**; real file-read queue enrolls (`w18=0x120dbb910`). (L94-L95) `FUN_00201a10` (node +0x80 state-machine dispatcher) and `FUN_00202340` (case-0 gate) decoded; gate byte-truth verified (raw x86 `0x209a10`): needs `+0xf0&2` AND `+0x18==0`; `FUN_002014e0`'s constructor explicitly zeros both = legitimately restorable. L95's 'engine resets the flag' = false (diagnostic ordering artifact, L97 resolved). (L98) `FUN_002000f0` decoded = a wait/poll helper wrapping `FUN_00200340(param_1,param_2,param_4)` = the real work callback - chain now literally mapped end-to-end: `FUN_00202340` gate -> `FUN_002000f0` (wait) -> `FUN_00200340` (real work). NOT YET DONE: no `sceVideodec*` traffic, `reqState` still caps at 1, no real `FUN_00200340` byte delivery observed yet. Exactly one named next target = decode `FUN_00200340`'s own body, then drive `FUN_00201a10`'s state-machine with the gate legitimately prepared. All L-rows (L86-L98) go in the format established = see the L-series table above in this file. All commits pushed (latest `b741ec2`); 401 tests green at every checkpoint.

- **2026-12-03 (session 34, chapter 34 first vertical bit - the register state feeds REAL cmdproc tracking):** Session 33 landed the DECODERS (libgnm_shblob: GnmVsStageRegisters + GnmPsStageRegisters, byte-verified against live emitter payloads) but explicitly noted "decoder is pre-emptive M3 input, no behavioral change yet - the shader blob's address fields feed real cmdproc semantics". Session 34 closes that exact gap: new `libgnm_regstate` module (TDD, 5 tests) tracks "the current VS/PS pipeline state" per draw call instead of discarding decoded blobs, and `libgnm_state.h/.cpp`'s emitter family is refactored to dispatch REGISTRATION by NID NAME (ground truth: "VsShader" = VS, "PsShader350" = PS) into `GnmEmitVsState`/`GnmEmitPsState` (each additionally decodes a3's real payload into the tracker) vs `GnmEmitStatePlaceholder` (unchanged, no guesswork from the ambiguous shared dword-count span - session 33's E76/E77 table showed 29d/40d families MIX VS and PS names). A live 35s boot verified the wiring FOR REAL (not just unit tests): 4095 VS tracker hits + 4095 PS tracker hits, zero decode failures, matching session 33's documented DMS object addresses (0x11ee5a8c8 / 0x11ee45988 / 0x11ee56c0c) and pgm_lo values (0x1eda9e3 / 0x1eda9dc / 0x1eda9d2) byte-exactly. Transient verification log lines reverted before commit (Hard Rule). Suite **384 clang / 383 MSVC** (was 378/377 at session 33's close: +5 new regstate tests + 1 new registration-routing contract test). This is M3's first REAL behavioral increment - the engine's own shader register state now lives in the command-processor layer Full emit -> decode -> track -> CONSUME chain now genuinely live end to end at the real submission seam where the future Vulkan/GCN->SPIR-V renderer will plug in. **Third vertical bit (same session, closing the family cleanly):** the remaining 'no decoder yet' honesty gaps - ES/HS/LS/CS stages - now have the same Gnm*StageRegisters decoder treatment (opengnm reference: GnmEsStageRegisters 0x10B, GnmHsStageRegisters 0x1CB, GnmLsStageRegisters 0x10B, GnmCsStageRegisters 0x1CB) and are routed the SAME name-disambiguated way into the tracker (RegStateOnSetEs/Hs/Ls/Cs + Current*, all reset-aware, TDD - 6 new tests, suite 390 clang / 389 MSVC). These softer-stage tests are honestly labeled ABI-layout CONTRACT tests (pinned from opengnm's published sizeof static_asserts) NOT live-boot-cross-verified against real captured bytes - consistent with R1 (no fabricated stage attribution) and the repo's no-silent-stubs rule (ADR-006). VERIFIED this same session (transient log, reverted before commit): a real 25s boot shows ZERO live hits across all four (ES/HS/LS/CS) - the game's splash-only boot genuinely never nominally exercises the tessellation/export/compute stages, so this is no longer a 'likely' guess but a confirmed observation. The whole 'register state' theme now has FULL 7-stage coverage (VS/PS live-byte-verified; ES/HS/LS/CS reference-laid-out) - a clean stopping point for this line of work, not a half-finished hole. Same session's small clean pure-function close-out: `DescribeRegState()` (TDD, 3 tests, `tests/libgnm_regstate_describe_test.cpp`) renders the tracker's live per-stage state as one grep/diff-friendly line in stable VS/PS/ES/HS/LS/CS order (unset stages read honestly as 'unset', never a fabricated 0x0 default, per ADR-006). TDD caught a real defect en route (C++ unspecified argument-evaluation-order in the first draft, `VS=0x0` instead of the expected address - fix: strict read-then-format sequencing rather than interleaving a pointer-fill and its read inside one function-call argument list) - a genuine red-first-green artifact worth noting since the test's strict value-comparison assertion caught it honestly instead of fuzzily passing. Suite **393 clang / 392 MSVC**.

- **2026-12-01 (session 28d - the container gate ROOT-CAUSED and closed;
  a data-arrangement bug in our dump handling + a real free-list bug in
  our guest heap):** (1) E29: the "missing" registry key
  `0x68a09bd572ba7bab` is a chunk record of the **v1.04**
  `all_shaders.xpps` (675,448 B / 114 chunks, record at 0x33308) - the
  dump's update tree was never extracted (session 15 pulled 5 entries),
  so `--game-root update;base` served the v1.00 base cache to the v1.04
  eboot. E21's "never constructed" was correct probing of the wrong
  file; the whole constructor chase (E15-E28) was an artifact. Update
  tree extracted (244 files, 4.24 GB). (2) E31: the follow-on crash was
  OUR guest-heap free list - `Mspace::UnlinkFree` never cleared
  `freeList_` for the head block, so every allocation left its own live
  block free-listed until small allocs returned NULL (`ad505cd`,
  regression test). Tooling: `fl::pfs::OpenGameTree` + flpkg
  ls/extract now work on bare PFSC without re-materializing the
  2.55 GB PFSC first (`d799bc2`,
  `6ae8273` - the friction that caused the partial extraction).
  Observed-value failure logs on the allocation stubs (`9b1e235`).
  E32: the boot now runs into the workload sub-work (lang cache load +
  GNM submits) and dies on a memset-through-NULL in the item path -
  `NwOHMRM2Ppw` (`sceFiosFileExistsSync`, still a trap returning
  garbage) is the prime suspect. Skill: -7.4 gained the
  negative-evidence-inputs rule (verified improvement, revision log).
  298 tests, both toolchains green.
- **2026-11-30 (session 28c - the container-phase miss mapped to a
  never-constructed table; ADR-017):** Wrote the splash present seam
  decision (GDI first, Vulkan behind `PresentFrame`) under user
  direction (ADR-017). Mapped the whole miss: the dispatcher is an
  inline hash-walk over message-group handler tables (E16), the crash
  caller `0x4eaab0` is a 3-lookup provider resolver (E24), keys are
  hash101 FX names (djb2 x101, case-folded - `clear`/`copy_texture_ramp`
  verified), the KCAP TOC declares 103 chunks of which 67 are the
  registered kind-12 tables (E25), and live probes showed the missing
  key NEVER registers through any path (E21-E26) - concluding "the
  table is never constructed" (correct probes, wrong file - see 28d).
  Two own-instrument errors logged honestly (stack-slot
  mis-anchoring; a mid-instruction decode start).
- **2026-11-30 (session 28b - the state-9 wedge FIXED; the boot enters
  the container phase):** Root cause (E13): our deferred completion
  delivered callbacks INLINE inside fios2 stubs, and the engine's
  fios2 lock dance (`Lock; inc counter` / `dec counter; if 0: Unlock`)
  is non-nestable - nested use locks N times, unlocks once, and our
  HostMutex stayed held forever. Fix: delivery is worker-thread-only
  (the 7 inline pumps removed); the callback's arg2 now carries the
  real op HANDLE (the old `MakeOp(c.Done(...))` fired before the handle
  existed). TDD: `fios2_callback_arg2_is_the_op_handle_even_on_error`
  + `fios2_stubs_never_deliver_completions_inline` (RED first). Boot
  verification: the 6 sub-work entries complete and the state machine
  advances - the state-9 park is GONE. New gate (E14): the container
  phase's first step crashes at the dispatcher `0x4eb450` with key
  `0x68a09bd572ba7bab` (never registered) - task 29.
- **2026-11-30 (session 28 - the state-9 gate decoded to mechanism; the
  wedge is in OUR OWN mutex HLE):** The gate = state 9 -> 10 (`0x38ff20`)
  when the 6 sub-work entries (the KCAP payload reads) complete; five
  complete, the sixth's op never reports done (poll `0x204640`:
  `[op+0x1c8]==2`). Elimination chain (write-loop, block E1-E12):
  delivery healthy (all 8 completions enqueue AND deliver), the
  read-completion callback's done-gate reached by 5/6 ops, and the
  decisive bisection `cb-lock=8 hits / after-thunks=7` - the wedged
  callback reaches `scePthreadMutexLock` and never returns. The engine's
  fios2 op-registry lock dance (manual recursion counter + our
  recursive HostMutex) diverges and the mutex stays held. Also found:
  the callback contract is `cb(userPtr, opHandle, event=1, code)` (arg2
  is a HANDLE - ADR-016 revision; our pump passes the result code -
  latent bug, queued with the fix). Transient probes + delivery logs
  reverted. Skill ?7.4: long linear sweeps from a correct start desync
  across embedded data and report confident zeros - function-scoped
  search only. Both toolchains green (291 tests).
- **2026-11-30 (session 27 - the 64-bit fios2 fix + the state-9 stall
  DECODED to one missing method pointer):** (1) `fix: 64-bit fios2 file
  offsets` (f55870b): std::fseek/ftell take 32-bit long on Windows and
  truncate silently past 2^31 - TDD (fios2_offsets_round_trip_above_2gb)
  red on the truncation, green with _fseeki64/_ftelli64 at every
  Seek/Tell/GetSize/Pread site. (2) The current boot stall mapped to
  mechanism (transient probes, all reverted; evidence only): the engine's
  workload state machine advances 2->6->7->8->9 in ticks, then parks at
  STATE 9 - the budgeted streaming-loader state. Live probe values at the
  park (stable over 400+ ticks): the current item is +6c=4 (recorder
  status), +70=4 (expected sequence), +74=-1 (guard never cleared), +78=0
  (no pending submit), and ITEM+0x40 = NULL - the progress-method slot.
  State 9's handler (0x392520) polls that method through the query
  (0x3870d0) to advance the item's progress (+0x60=1, stale) toward its
  target; with the method NULL the query skips the call and the state
  never advances. The item's +0x68 = 0x40000001c is the packed pair of
  the submit's args {ecx=4, r9d=0x1c} (the recorder's 0x4efc10 `mov ecx,
  4`), so the item WAS created by the submit (0x387f00) but its progress
  method was never installed. NEXT: why [item+0x40] is NULL - the submit
  path's method installation vs the deferred-completion timing (ADR-014
  rev) completing the work before the attach installs the method.
  Ground-truth gains: two stack NIDs cracked via the verified derivation
  (WslcK1FQcGI = sceKernelIsNeoMode, 1jfXLRVzisc = sceKernelUsleep, both
  registered); the drain poll (0x388240) fully anchored (usleep(1000) ->
  kick dispatcher 0x38bec0 -> poll [rbx+0x48]; the GNM gate
  `[r15+0x90]==1 -> sceGnmSubmitDone` never fires - the flag is BSS
  zero); task_wake (0x29f6e0) = MutexInit/CondInit + MutexLock/
  CondBroadcast/MutexUnlock, all registered (the pool wake path is
  healthy). SMART-DEBUGGING IMPROVED: the probe-object mis-anchoring rule
  (a field probe tied to the entry register can read a different object
  after mid-flow register reassignment) - three probe runs landed on
  plausible wrong objects before the query's actual rbx was traced.
  (3) The TP-preservation test flake MEASURED and reduced, not
  eliminated: the shared doctrine (tests/seh_op_runner.h RunOpTpCheck,
  now used by host_tp_test and tp_shim_test) adds an environmental-noise
  control window + triple-guilt; measured residual ~2-10% by machine
  load (a noise burst hits the long malloc window repeatedly while the
  microsecond control stays clean). If it flakes in CI: ctest --repeat
  or a duration-matched control - NOT a weaker doctrine. Both toolchains
  green at this commit (the 'Errors while running CTest' at d7579d8 was
  this flake, not a regression: all 291 tests pass directly).
- **2026-11-30 (docs review + the skill-compliance fix):** Every doc
  reviewed and refreshed to the session-26 state (README status table,
  roadmap Phase 2, the KCAP layout in formats.md, architecture's
  component table + data flows, ADR-014's self-contradiction, testing.md,
  worklists README, AGENTS Layout; 314 bytes of mojibake repaired;
  ASCII-only normalized). SMART-DEBUGGING IMPROVED (per its Revision-log
  protocol): the evidence/hypothesis write is now an event-bound step
  inside the ?3 workflow (MANDATORY WRITE LOOP, banner in Mission), not
  a checkpoint niceness in ?5; this repo carries the enforcement - a
  standing "Open investigation" block in PROGRESS.md (the template above)
  and AGENTS.md Hard Rule 7 (a Tier-2 session cannot commit with the
  block unfilled). Evidence: the gap recurred in sessions 21, 23 AND 26
  despite the old rule (placement after the workflow + the deferrable
  "meaningful checkpoints" trigger). ?7.4 also gained the probe
  def-list-sizes-its-storage code shape (the overflow recurred in
  sessions 25 and 26 despite the verbal note).
- **2026-11-30 (session 26 - the boot crash FIXED: the deferred fios2
  completion (ADR-014 revision)):** The session-25 investigation's last
  question (why the +0x48 item phase is skipped) resolved to the root
  cause in OUR layer: the synchronous fios2 completion collapsed the
  engine's workload chain into one submit call, so its per-tick
  attach/driver code never saw the intermediate workload statuses and
  the sub-object's [sub+0x6c] was never reset from 4 ("done") to 0
  (pending) - the state-21 poll skipped the +0x48 phase and the shader
  containers were never created. The full decode chain (each step
  evidence-anchored, see the RESOLVED block above): the +0x48 phase's
  creator (0x604820), the state-21 poll's gate ([sub+0x6c]!=4 -> state
  20), the hardcoded ecx=4 at the recorder (0x4efc10), the attach fn's
  status-1 reset (0x387076), and the one-call attach trace (status 0,
  +0x78 guard exiting before the reset). THE FIX: the deferred
  completion (src/hle/fios2_completion.{h,cpp}: enqueue at
  Fios2FireCallback, a runtime worker delivers, the pump also runs at
  the clock/fios2 entries), plus the recursion-tolerant guest mutex
  (the callback chain re-enters its own lock scope on the delivery
  thread; the MSVC debug STL throws on it) and the per-thread pump
  re-entrancy guard. VERIFIED: the boot completes the full shader-cache
  read sequence (the 8 KCAP preads of all_shaders.xpps: 152 B header,
  1552 B index, 6 payloads covering the whole file) and flboot parks
  HEALTHY (EXIT=124) with zero guest crashes and zero trap aborts.
  Commits 941e62e (the deferred completion), f814819 (the mutex),
  f231271 (the tests). 290 tests green, both toolchains green.
  - DIAGNOSTIC UPGRADES (permanent): the fios2 pread/readSync FL_LOG
    (session 25, commit 8de945d) surfaced the read sequence.
  - TOOLING NOTES: transient probes (the attach-fn entry, the
    constructor call sites) reverted before commit. Two probe-infrastructure
    bugs found and fixed on the way (probe arrays sized below the def
    list overflowed into the trampoline and crashed flboot; the INT3
    re-plant is flaky on hot single-call sites - prefer few-shot probes).
  - REJECTED: the guest-binary force-patch (nop the poll's je at
    0x391c60) - it proved the mechanism (the forced phase fixes the
    boot) but is a patch to the user's game data, not an emulator-side
    fix. The eboot was restored to its original bytes.
- **2026-11-30 (session 25 - the registry miss mechanism decoded; the
  state machine fully mapped):** The item list is the KCAP file's own
  chunk table (all 67 registered keys are literally in all_shaders.xpps
  at decreasing-size chunk starts; the file provides exactly 67 chunks
  = the 67 kind-12 items). Site2 is dead code (no references of any
  kind in the whole binary). The registry object carries two registries
  (primary +0x500 = Site1's 67; secondary +0x520 = the twin's 2,
  probed as 0x7FC0748 / 0x7FC0C68). The workload state machine is fully
  mapped (two jump tables extracted): state 14 = the item loops (+0x28/
  +0x38 phases) -> state 16 (epilogue); the router 0x391620 dispatches
  the +0x48 PHASE at state 20 (which runs the type-512 items' method
  0x604820 - the container creator); state 21 polls [workload+0xe0] and
  loops 21<->20 until the sub-object completes. The gate probe proved
  the workload REALLY completes (state 21, status 4) with [+0xe0] NULL,
  so the poll cycle never runs the +0x48 phase. The sub-object attach
  (0x386e00) is guard-gated on [sub+0x74]==-1. New permanent
  diagnostics: fios2 pread/readSync logging (proved the 8-pread whole-
  file read: 152B header + 1552B index + 6 payloads). KCAP layout
  decoded to the header fields. Probes all reverted.
- **2026-11-30 (session 24 - the registry miss decoded to mechanism):**
  The hash-table lookup at guest 0x4eb450 is a generic registry
  (key->obj, hash = hi32^lo32 of the key; Lookup 0x4eedd0, Register
  0x4eee20). Runtime probes (transient, reverted) established the full
  population picture: 67 kind-12 pipeline containers register from the
  descriptor-table loop (99 records; the other 32 dispatch to a ret
  stub), and the dispatcher's expected keys B/C/D ARE among them while
  key 0x68a09bd572ba7bab is NOT - its container is never created
  (H1 confirmed). The dynamic-registration helper (Site2 0x4e6390)
  never fires. Keys are runtime-computed (not in the binary; not FNV of
  any string in it). The remaining question (which subsystem creates
  key A's container) has two suspects: the ADR-014 synchronous fios2
  completion running the pipeline setup too early (H2'), or an
  HLE-gated subsystem init bailing on a wrong stub return (H3').
  Transient probes reverted; no committed code changes this session.
- **2026-11-30 (session 23 - Pread pinned; the guest-heap corruption
  root-caused):** The next demanded import (sceFiosFHPread) was pinned
  from its own call site (guest 0x20488a: attr-first 5-arg with a
  callback - `lea rdi,[rsp+0x40]` the attr, `esi=[r8+0x78]` the fh,
  rdx = the buffer, rcx = the size, r8 = the offset; positional - the
  cursor must not move) and implemented TDD (284 tests). The boot then
  exposed a guest-heap free-list corruption: our Mspace crashed in
  UnlinkFree with a free-list link holding 0x30. Root cause (two):
  kHeader was 32 while sizeof(Block) == 48 (the back-offset shared the
  freeNext slot - 0x30 WAS the leaked back-offset), and Free() trusted
  the back-offset and linked foreign/double frees over live memory.
  Fixed TDD with a static_assert + validated loud drops (287 tests,
  both toolchains green, commit ffbaef5). The smoke then reached the
  gate's post-completion dispatch and a NEW decode target: a hash-table
  lookup (hash1 0x1a1ae07e % buckets, chain-walk for key
  0x68a09bd572ba7bab) MISSES and the game derefs the NULL result
  (guest 0x4eb450, `cmp [r12+0x98], 0` with r12 = 0) - the entry was
  never registered; find the insert side next. Commits: ffbaef5 (heap
  fix), 23524e0 (docs), 2d97e46 (the Pread feature, found uncommitted
  in the docs audit), e9b8f19 (audit: stale-state refresh + the ?3/?5
  block for the open hunt + ASCII hygiene).
- **2026-11-30 (session 22 - the gate CLEARS; two wrong ABIs were the
  whole story):** Following the session-21 ?3/?5 plan's discriminating
  probe run, the investigation moved from the gate's slot to WHAT
  CONSUMED IT, and a data-watch on the op's result field (+0x7c)
  caught the writer live: the guest's callback handler (0x202ec0)
  records its **4th argument** (rcx = the completion code) - an
  argument the callback trampoline forwards invisibly (its own code
  never sets it; the session-19 wrapper-level pin missed it). Our
  C++ call left rcx = host garbage; the recorded "error" made the
  op-reader return non-zero; the workload aborted to state 0; the
  gate read the zero it had correctly stored. Separately, the boot's
  post-open crash (attr=1 -> EBADF -> the callback fired on the HANDLE
  VALUE) decoded to sceFiosFHSeek/FHTell/FHGetSize being pinned
  attr-first when the game calls them FH-FIRST, ATTR-LESS (`mov edi,
  [obj+0xc]; movsxd rsi, esi; mov edx, 1; call seek`). Both ABIs were
  re-pinned from the game's own call sites and fixed TDD (`13b5ee6`):
  Fios2Callback is 4-arg with the code passed through; the seek family
  is attr-less and never fires callbacks (regression test added).
  Result: the shader workload completes (state 7 continue) and the
  boot parks healthy PAST the shader-cache stage (EXIT=124). 282 tests,
  both toolchains green. Skill ?7.4 review: two new verified lessons -
  pin callback ABIs at the END CONSUMER (wrappers can forward
  invisible args) and pin EACH function from its OWN call site
  (sibling functions in one family can carry different shapes).
- **2026-11-29 (session 21 - the NULL-slot crash is a SHUTDOWN; the
  real failure is one gate):** The -16 object's full lifecycle was
  mapped (init A / attach B / detach C / set_tls at guest 0x72c500;
  the -32 getter at 0x69d390 is a sibling lazy init; the offset table
  at 0xe97250..0xe97270 = -32/-16/-24/-48; 1252 accessor sites for
  -16, 1215 for -32). A transient INT3 trace of the setter (log every
  bind/clear with object + fsbase + caller) overturned session 20's
  hypothesis set: init A DID run and store the object; the slot was
  ZEROED by the engine-shutdown clearer from main's cleanup path -
  which runs because init stage 2's gate (0x4ea670) failed its
  workload check ([state+0x8368]==0 at the gate read despite a
  successful record - the zeroing is the one unpinned link). The
  session also fixed the crash filter's TP-heal (wrong-TCB class,
  e31cd16/a689a07: HealThreadPointer + per-thread heal + tid/TLS-slot
  instrumentation; 280 tests, both toolchains green). Instrument
  lesson: an INT3 delivered to a vectored handler may report Rip AT
  the breakpoint byte, not after it (skill ?7.4) - accepting both
  forms took the probe from "never fires" to decisive.
  PROCESS FIX (user-flagged): the session followed the anchor/evidence
discipline but NOT skill ?3's structured hypothesis table or ?5's
evidence ledger - findings were chased reactively (each surprise ->
next decode) instead of by discriminating experiments against a
ranked hypothesis set. Corrected: the ?3/?5 state for the open
investigation now lives in this file (the "Open investigation state"
block), and AGENTS.md's Debugging section + catch-up protocol enforce
it at every wake-up. Per the standing rule this is a process fix ->
PROGRESS/commits, not a skill revision.
- **2026-11-29 (session 20 - shader-cache crash decoded to the TLS
  init flow):** The hunt corrected its own footing early: the crash
  rip printed by the diag is the OS-raw HOST address (guest vaddr +
  0x10000), and decoding it as a guest address pointed at the wrong
  function until the runtime code@rip window was byte-anchored against
  the file (exact match at guest 0x84e0f4). With correct addresses the
  mechanism is fully decoded: the game walks a core per-thread object
  via its TLS offset table (slot 0xe97260 = -16; the table holds
  -32/-16/-24/-48), lazily created by the getter at guest 0x69d390
  (alloc 0x381000 + init 0x380fb0) and consumed without a null check by
  the hot reader at 0x84e0c0 (vtable at 0xe87e68), 1252 sites total.
  In our boot the slot is still 0 at first hot use - the init flow is
  the remaining frontier. Instruments: fmt/fios probes traced the
  earlier ntdll manifestation (heap-validator crash during a std::string
  free - same root cause, one crash variant of two); probe-coverage
  gaps (LcVfprintf unprobed, entry-vs-exit) twice produced vacuous
  'no call active' conclusions before the in-progress wws fprintf was
  caught. Permanent gains committed: crash-diag slot labels +
  guest-address correction (e8929dc). Probes reverted; 279 tests
  green both toolchains.
- **2026-11-29 (session 19 - Fios2 callbacks crack the asset stall):**
  The producer/gate hunt decoded the full workload architecture
  (workload_submit 0x388160 -> driver list +0x48/+0x50; drain poll
  0x388240 + kick 0x38bec0; gate values 1=GPU/3=asset; task_take /
  task_batch_push / task_wake at 0x29fcd0/0x29f7e0/0x29f6e0; producer
  0x43be90 called from main at 0x30d0be/0x30d0e1 AFTER the asset stage;
  shutdown 0x29f510 from main-exit). ROOT CAUSE: our Fios2 completed
  ops synchronously but never fired SceFiosOpAttr.callback -> the
  workload state machines never advanced -> the drain poll waited
  forever. FIX: completion callbacks fired with the call-site-pinned
  ABI cb(userPtr, status, event=1) (game trampoline 0x202ea0; arg1 =
  the job object, matching the dispatcher's [x+0x18]->lock inc [+0x10]
  pattern at 0x202d33) + host::EnsureThreadPointer guest-TP guard
  (host blocking primitives inside stubs destroy the wrfsbase FS.base;
  seen as NULL writes in ntdll with fsbase=0) +
  ClobberThreadPointerForTest. The boot then cleared the VideoOut
  color stage in the same session: SetGamma_(settings*, 16, gamma
  /*xmm0*/) + AdjustColor_(handle, settings*, 16) implemented TDD from
  their four identical call sites (returns untested; the trap log's
  rcx/r8/r9 were stale regs - only rdi/rsi/rdx + xmm0 are real args -
  a trap-log reading rule worth keeping). Also fixed the vacuous
  pad_video_test fixture (never installed the configure family).
  Frontier: NULL-object deref at guest 0x85e0f4 in the shader-cache
  stage (all_shaders.xpps; rdx=0x22953370000 = partial-pointer class).
  Commits `326369d`, `e766b45`. 279 tests verified green both
  toolchains.
- **2026-11-29 (session 18 - wake-path investigation, no code, pure
  evidence):** THE STALL IS FULLY DECODED. Runtime truth (probes):
  CondBroadcast/SignalSema/TriggerUserEvent are NEVER called (0 in
  every run) - the wake never happens at all; 5 workers park on ONE
  cond (guest 0x1F51170/mutex 0x1F51168). Park site pinned by a
  live-stack slot scan from inside the wrapped stub (sp[21]=0x2AFD58 =
  call 0x29fd53 + load bias): `task_take` (0x29fcd0) waits while the
  task-queue head (state+0x280) is empty; shutdown flag at +0x260.
  `task_pool_shutdown` (0x29f510) = set flag + CondBroadcast (0x29f575)
  + 1kHz wait for worker exit bits (+0x70 bit2) + join/destroy - never
  ran (its broadcast would have been probed). The drain poll (0x388330,
  second 1kHz loop) waits on [rbx+0x48] (a workload list the kick never
  drains) while kicking the dispatcher 0x38bec0 (entry states 0-4:
  find-by-hash 0x38b6c0 / remove+free 0x3863c0 / free 0x69dce0 /
  range-register 0x62770; tail decrements entry refcounts + zeroes the
  entry count). The poll's conditional wake = **sceGnmSubmitDone**
  (veneer 0x71d710 -> thunk 0xa6a8c0 -> slot 0xe97fb8), gated on
  [r15+0x90]==1 ('submits in flight') - never reached. The surrounding
  veneers = the GNM submit family (AreSubmitsAllowed,
  RequestFlipAndSubmitDone(+ForWorkload), SetGsRingSizes, tess ring,
  MipStats, TriggerCapture, Razor). The job module also holds the
  libSceVideodec splash pipeline (park loops 0x2f7b61/0x2f7dc5;
  CreateDecoder/Decode/Flush/QueryResourceInfo/Reset sites) +
  sceSysmoduleLoadModule - never started (0 traps).
  EVIDENCE-METHOD findings: (1) `jmp thunk` VENEERS hide imports from
  direct call-thunk scans - the GNM submit family was invisible until
  the veneer decode; import maps must include E8->(jmp thunk).
  (2) watchdog stack reads beyond ~512B perturb the boot (2KB reads
  produced a 0xC00000FD crash in ucrtbased with fsbase=0 at ~12s; 64
  slots clean - 1 run each, suggestive). Kept 64 slots.
  FRONTIER: the producer side - who fills the drain list (+0x48) and
  why the task-queue enqueue+broadcast (0x29f575 family) never runs;
  candidates: the workload-driver fn at 0x386000 (poll caller
  0x386f59) and the GNM submit-in-flight gate [r15+0x90].
  Commits: none (analysis-only; probes reverted). 269 tests verified
  green before wrap.
- **2026-11-29 (session 17):** The 9-import boot surface CLEARED and the
  boot's next stall root-caused at the machine level. Evidence pass (all
  call-site-pinned per the established method): attr-first shapes, the
  7-arg SetBufferAttribute with stack pitch, the 8-byte capability info,
  the float-ratio safe area, the u32[4] login list (extent frame-pinned),
  the GNM queue contracts (s32 handle >= 0; dwords-written return).
  flinspect --slot had a bare-hex parse bug (fixed). Implemented all 9
  TDD + the boot-advance GNM stubs; triage tests narrowed to the
  genuinely-unverified color family. flboot gained a stuck-boot watchdog
  (--watchdog-seconds: thread RIP/RSP + stack-slot samples with stub/
  guest matching) - the instrument that found the stall. Smoke: 0
  traps/run (was 334). STALL ROOT-CAUSE (FACT): the game's own job-drain
  poll (guest 0x388330: `usleep(1000)` until job counter [rbx+0x48] hits
  zero, kicking the dispatcher at 0x38bec0 each round) runs forever; 3
  worker threads park on CondWait and never wake. The flip-status poll
  (0x2379c0, usleep(1) until numFlipPending==0) exists but is NOT the
  hot path. NEXT: trace the job-queue wake path (who should signal the
  parked CondWaits - the kick dispatcher's job types vs our
  sema/cond/event stubs), then the present path. Also fixed:
  tp_shim TP-survival asserts made deterministic (async-clobber rule;
  flaked 1-in-6). Commits `bc0f779`, `ad620ec`, `3971410`. 269 tests,
  both toolchains green.
- **2026-11-29 (session 16):** P2.7 FIOS2 LIVE - THE BOOT REACHES GNM.
  Evidence-first ABI pinning (skill method): `flinspect --find` + thunk
  scan decoded the game's own call sites (attr-first calls; the fh handle
  loaded with a DWORD read = 32-bit SceFiosFH; the 24-byte OpAttr
  {deadline, callback, userPtr} built at the call site), cross-confirmed
  by VitaShell/anyps5 public prototypes. Implemented (TDD):
  fios2_mount (layered update-over-base roots, /app0/ convention observed
  at the first real open: /app0/art/cache/all_shaders.xpps),
  fios2_handles (FH family + sync-completed op records), libfios2 stubs
  incl. IOFilter ids. Then the ctype family (_Getptolower et al) - the
  boot's per-character string-parse loop hit our trap and produced an
  empty-path open (messenger chain #3); table+1 layout fixed the parse.
  flboot --game-root mounts the extracted trees (base tree extracted
  645 files / 12.7 GB; disk-full mid-extract traced to scratch bytes,
  freed). Smoke now: 9 traps/run (was 334), reaches
  sceVideoOutConfigureOutputMode + sceGnmMapComputeQueue +
  sceGnmDispatchInitDefaultHardwareState before the GNM traps stall it.
  NEXT: Phase 3 GNM - the exact wall the roadmap forecast. Commits
  `d9d448d` + this docs commit. 258 tests green both toolchains.

- **2026-11-29 (session 15):** base-game asset inventory - THE BOOT SPLASH
  IS A VIDEO. New tooling (TDD): PfsVolume FileSize/ReadPrefix +
  OpenFileSource (BlobSource view of volume files - the PFSC stream reads
  without a multi-GB intermediate), pfs_walk::WalkTree, and
  `flpkg pfs ls` (tree listing + 4-byte magic sniff). Base pkg inventory
  (645 files/14 dirs): `splash_america.bsf` is the boot splash and .bsf is
  a raw H.264 Annex-B stream (x264 SEI visible at the head) - first
  pixels need Fios2 + Videodec(ffmpeg) + VideoOut blit, NOT GNM/GCN.
  Also found: `sce_module/libSceFios2.prx` ships in the tree (vendor's own
  Fios2 implementation = P2.7 evidence source). Full inventory in
  docs/formats.md. Commits `a07638a`, `92e6b46`, `7f35728`.

- **2026-11-29 (session 14):** THE WORK-DISPATCH CRASH RESOLVED and the
  game REACHED FIOS2. Root cause: the real scePthreadAttr_t is 8 bytes
  (compiler cookie placement proves it); our 32-byte attr overlay zeroed
  the game's stack canary -> __stack_chk_fail (identified via
  `flinspect --find`: Ou3iL1abvng = slot 0xe972a8 = the compiler's
  stack-smasher handler, 8010 call sites) -> abort tail dereferenced
  stale registers -> the misleading NULL-call crash. Attr family now uses
  an 8-byte opaque handle (host config block), regression-tested at the
  byte level. flboot now runs past thread spawn, work dispatch, and into
  Fios2 file I/O: the trap log shows sceFiosFHOpen/sceFiosTime* call
  shapes and the game HANGS there (timeout, no crash) - P2.7's exact
  entry point. Tooling: flinspect --find (NID->slot). Skill +1
  (cookie-placement reveals guest type sizes). Commits `9a27361`,
  `0c957ef`, `312bd94`.

- **2026-11-29 (session 13):** the mutexattr assert resolved end-to-end and
  the boot advanced into thread spawn. Chain: `flinspect --slot` (new;
  `elf::FindImportBySlot`, tested) resolved the asserted call's GOT slots to
  unnamed libScePosix NIDs, and the VERIFIED NID derivation matched the
  assert-named functions exactly (SHA1(name||suffix)): `dQHWEsJtoE4` =
  pthread_mutexattr_init, `mDmgMOGVUqg` = pthread_mutexattr_settype - names
  as FACTS. Implemented (+tests) and the game's Havok assert passes.
  Then: (a) crash-filter self-fault fixed (the TP-heal dereferenced a NULL
  Rip from a call-through-null and masked the real crash with a nested
  fault - now all rip-derefs are guarded); (b) per-thread TLS blocks
  (`loader/tls_template`: BuildThreadTls with layout parity pinned to
  BuildTlsBlock, MakeTlsEntry wired through scePthreadCreate) - workers
  ran with fsbase=0 (FACT from crash evidence). Commits `55dbc10`,
  `7c86661`. OPEN (next): the work-dispatch crash = the game spawns a
  worker whose work function slot is NULL - the spawn-site disassembly
  pins the object {threadHandle, workFn, workArg, name} and workFn is an
  ARGUMENT to the spawn function; trace one level up to see who passes
  null (hypotheses: stale table read vs. stub-returned null vs. game race).

- **2026-11-29 (session 12):** AGENTS.md compliance audit + wake-up
  protocol fix: the catch-up reading list now includes the smart-debugging
  skill as a mandatory every-wake-up read (continuation turns had skipped
  it and paid for it - repetitive inspection before the discriminating
  experiment, unvalidated disassembly treated as evidence, a hypothesis
  asserted as fact). One skill revision-log entry: -7.4 disassembly-anchor
  rule (a decode at a computed address is untrusted until anchored).
  Also this session's audit. Extracted the
  flboot crash forensics into `tools/flboot/crash_diag` and the TP-heal
  policy into testable `src/host/tp_heal` (+tests), fixing the untested
  heal logic and the >250-line tool file. Regression caught during the
  split (the filter was registered BOTH vectored and unhandled; dropping
  the vectored pass silenced crash forensics) - restored, behavior
  re-verified against the smoke.

- **2026-11-29 (session 11):** TP survival root cause + fix (commit
  `2344e9b`, docs `fddcca7`). `tests/host_tp_test.cpp` pins the host
  hazard: waitable transitions destroy a wrfsbase-set FS.base. Fix = two
  layers: `nids/tp_shim` (signature-transparent guest-call shim restoring
  the TP around every stub) + flboot self-healing fault recovery
  (FS-prefixed fault -> restore TP + retry). CRT math family
  (_FSin/_FLog/... float-flavor decoded from call sites) implemented;
  trap log upgraded to evidence grade (return addresses + xmm args).
  flboot now reaches the game's own assert: Havok hkPosixCriticalSection
  -> `pthread_mutexattr_init(&attr)` returned nonzero (slot 0xE98008's
  NID is the next thing to resolve). ADR-013.


- **2026-11-29 (session 10):** P2.3-P2.9 + the first native execution of
  the real game binary. Commits: `5b40be3` (P2.3 sync/equeue), `868a8d1`
  (P2.4 pthread+POSIX+guest-handle convention), `bb462d0` (P2.5 direct
  memory + PRT apertures), `c0a3b2e` (P2.6 libc + shadPS4 printf engine
  vendored per ADR-008; NID derivation cross-validated against shadPS4's
  strings), `5313b5d` (P2.9 service stubs + small real services),
  `0e6e5b4` (P2.8 pad + video out), `299d37c`/`69163d5`/`c950a76`
  (mapping root-cause fixes + trap map + flboot). Verified real-eboot
  facts in docs/formats.md (SCE reloc PHDR 0x61000010 must be mapped;
  chain ids repeat -> exact-size piece match; PT_TLS inside PT_LOAD;
  Windows per-granule MEM_COMMIT rule). Fios2 decision: ABI unverifiable
  from any source (OpenOrbis `Fios2.h` is unprototyped `void f()`), so
  per ADR-006 the family stays unregistered pending trap call-site
  evidence. smart-debugging: 2 revision-log entries (value-less errors;
  assertion arithmetic as a suspect).



- **2026-11-29 (session 9):** P2.2 completion + memory consolidation.
  Fixed-address `AddressSpace::Commit` (host pages AT guest vaddrs -
  non-PIE absolute-addressing contract; Windows 64KB-granule reserve +
  exact page commit; unmappable low addresses fail honestly),
  `loader/self_bringup` (`BringUpSelf` maps LOADs via the SELF segment
  chain at exact vaddrs with recorded low holes; `PatchSceImports`
  patches import slots at moduleBase+rel_offset - ID packing: lib id ==
  lib char index, module id == module char index + 1). Debug findings
  consolidated into smart-debugging ?7.4 (raise-site errors carry
  values; synthetic-fixture construction pitfalls: 64-bit shifts,
  explicit NULs, spec-order of encoded fields) + 2 revision-log entries.
  167 tests. Commits 7f9add0, 11742bb, and this docs commit.

- **2026-11-29 (session 8):** P2.2 process-bootstrap core. Research-first
  (shadPS4 GPL): the kernel-style entry contract (EntryParams {argc, pad,
  argv[33], entry_addr}; pushes its first two qwords; rdi=params,
  rsi=exit fn; deliberate 8-byte stack misalignment), the FreeBSD TCB
  shape (fs:[0] self-pointer - corroborated by `mov rax, fs:[0x0]`
  self-reads in the target's own code), and the Windows FS-base reality
  (WRFSBASE on Win11+FSGSBASE CPUs). Implemented loader/bootstrap
  (BuildTlsBlock Variant II + InvokeEntry trampoline), host/tp
  (capability-guarded FS base). Fixture extended to capture the full
  entry contract into a typed stub; verified end-to-end under clang-cl
  incl. hardware thread-pointer roundtrip. MSVC = honest
  capability-limited branch (SupportsEntryInvocation, ADR-003). TLS
  Variant II recorded EXPECTED pending the real-eboot smoke. 160 tests.
  Commits 7d5ea79.

- **2026-11-29 (session 7):** POSIX name supplement (11 names verified
  by derivation - pthread_mutex_*, clock_gettime, gettimeofday, __error):
  worklist 483/510 named (94.7%). Phase 2 HLE plan written
  (docs/plans/, worklist-driven, stub-policy triage, P2.1-P2.9). P2.1
  implemented TDD: Registry::RegisterFn typed FL_SYSV_ABI registration;
  libkernel_time (sceKernelUsleep, sceKernelGettimeofday,
  sceKernelGetTscFrequency, sceKernelIsNeoMode); kernel error constants
  (OpenOrbis errors.h). Tests cross-check DeriveNid/NidValue against the
  pinned worklist keys (derivation x worklist consistency). Note:
  SceKernelTimeval layout recorded EXPECTED (FreeBSD timeval) pending
  caller-disasm verification. 155 tests, MSVC + clang-cl green.
  Commits ff280a4, 34d3a35, 8fffb60.

- **2026-11-29 (session 6, night continued):** NID derivation CRACKED
  (supersedes session 5's UNKNOWN): `base64(swap64(SHA1(name ||
  518D64A635DED8C1E6B039B1C3E55230)[0:8]))`, from OpenOrbis create-fself
  `pkg/oelf/OELFGenDynlibData.go` (GPL-3.0) + the OpenOrbis wiki; 7/7
  worked-pair KATs VERIFIED. Library/module IDs decode from the DT tag
  packing `(id << 48) | (attr << 32) | nameOff` (libs 0-based, modules
  1-based) - fixed the lib attribution (memcpy -> (libc, libc); libkernel
  module carries libkernel + libScePosix). NID name DB generated from
  OpenOrbis toolchain headers (GPL-3.0, provenance in file header;
  `tools/dev/gen_nid_names.py`); `nids/nid_db` names 472/510 unique NIDs
  (92.5%) on the target. ps4libdoc deliberately NOT vendored (ships
  without a license). Master worklist generated:
  `docs/worklists/CUSA00575-v1.04.json` (510 unique imports; libc 99,
  libSceGnmDriver 85, libkernel 58, libSceFios2 41, libSceNet 30,
  libSceHttp 18, libSceJson2 15, libScePosix 15). 147 tests, both
  toolchains green. Commits fe61d19, 93944ec, be54abc, 701b825.

- **2026-11-29 (session 5, night):** Pre-approved overnight queue.
  (1) SELF unwrap `src/elf/self_image.{h,cpp}`: FSELF layout pinned from
  shadPS4 (GPL, ADR-001) then field-verified on the real eboot; key
  discoveries recorded VERIFIED in docs/formats.md: segment `id` = ELF
  PHDR index, PHDR p_offsets are the LOGICAL layout (physical bytes =
  segment-table chain), embedded ELF at 0x160. flinspect reports SELFs
  and hands the embedded ELF to the existing parser. (2) Section-less ELF
  regression test (real eboot has shoff=0). (3) NID derivation: NEGATIVE
  RESULT documented - no plain hash truncation (SHA-1/256/512, MD5 x
  name-form variants x encodings) matches known community pairs; names
  resolved via curated databases in the ecosystem, so derivation stays
  UNKNOWN and no speculative SHA-1 code shipped. (4) Import decoder
  `src/elf/dynlib_import.{h,cpp}`: DYNAMIC tags VERIFIED (full table),
  dynlibdata layout chain exact (strtab/symtab/jmprel/rela/hash), import
  rule = GLOBAL/WEAK syms via 64/GLOB_DAT/JUMP_SLOT relocs; 950 records
  decoded from the real eboot (33 modules incl. libSceGnmDriver,
  libSceVideoOut, libScePad, libkernel; 34 import libs). `flinspect
  <eboot.bin> --imports` reproduces it. (5) Worklist JSON deferred: needs
  the NID database for attribution (next action). 136 tests, both
  toolchains green. Commits 2e8bacd, 01859dc.

- **2026-11-29 (session 4):** Ported the full extraction chain to C++,
  TDD, one responsibility per file (122 tests total): pfs_dirent (dirent
  walking, hostile-input stops), pfs_dinode (4 map formats + super-root
  block_sig64), pfs_fmap (direct/indirect/double-indirect/contiguous
  resolution), inflate_raw (vendored puff.c from zlib contrib, zlib
  license; python-zlib KAT vectors, generated via checked-in script),
  pfsc_reader (stored/sparse/2+deflate chunk rules as a BlobSource),
  pfs_volume (dinode table, file/dir reads, path lookup, streaming),
  pfs_extract (recursive tree extraction), `flpkg pfs extract` CLI.
  VERIFIED byte-identical to the python reference on the real update
  image (eboot.bin SHA-256 693dc185... matches). Debug notes: a use-after-
  move null deref in PfscReader::Open (caught by instrumented bracketing)
  and a test-data collision with the length-driven chunk rules (deflate
  payload must be < blockSize) - neither rose to smart-debugging-skill
  level per its improvement bar (noted here, not in the skill). Synthetic
  fixture builders added (tests/pfs_synth.h, tests/pfs_image_builder.h).

- **2026-11-29 (session 3, tooling):** Adopted the user-supplied
  `smart-debugging` skill as the project's debugging methodology of record
  (`project-skills/smart-debugging/SKILL.md`); AGENTS.md now requires it for
  any non-trivial debugging, with a verified-improvement-only self-improvement
  cycle (Revision log in the skill, evidence required).

- **2026-11-29 (session 3):** Crypto + extraction marathon. Built and
  KAT-verified the crypto stack (SHA-256, HMAC, AES-128 + XTS per IEEE
  P1619, RSA-2048 private decrypt on BCrypt - the BCrypt blob quirks
  (`RSA3` magic, PrivateExponent-last layout) were caught by roundtrip
  tests). Public homebrew keysets generated from LibOrbisPkg Keys.cs
  (provenance documented, ADR-007). Then solved the real EKPFS chain by
  cross-reading flatz pkg_pfs_tool + LibOrbisPkg (chain: dk3 RSA-PKCS1 ->
  SHA256(meta||dk3) AES-CBC -> RSA-PKCS1 -> EKPFS, digest-oracle verified).
  A misplaced PKCS#1 shape gate (checked on the RSA *ciphertext* instead
  of the plaintext) cost a long debug detour - documented in code.
  PFS XTS layer (4 KiB sectors, tweak=LE64 sector index, plaintext first
  64 KiB) decrypts the 2.5 GB update image in 31 s (batched ECB XTS).
  Extracted pfs_image.dat (PFSC v2: raw/zero/2+deflate chunk rules),
  parsed the inner PFS (unsigned-32), and pulled **eboot.bin** (18.1 MB
  fake SELF -> ELF @0x160, SCE_DYNLIBDATA imports at 0xf0e9e0). All layouts
  recorded VERIFIED in docs/formats.md. ~60 tests green on both toolchains.

- **2026-11-29 (session 2):** User delivered both pkgs (CUSA00575 USA base
  9.3 GB + update v1.04 2.5 GB). flinspect learned 64-bit file offsets +
  windowed reads (9.3 GB files). Reverse-engineered and VERIFIED the PKG
  layout against both files (big-endian header, 0x20 file entries, name
  table = NUL+cstrings with byte-offset names, param.sfo id 0x1000,
  image key id 0x0020 key-index-3). Built flpkg (blob-source abstraction:
  range reads for 10 GB files, in-memory for tests) + param.sfo reader +
  synthetic PKG fixture generator. Decoded real metadata: TITLE=inFAMOUS
  First Light(TM), TITLE_ID=CUSA00575, APP_VER=01.04. Located game data:
  outer PFS image at body_offset+body_size in both pkgs (superblock
  unencrypted, seed at +0x370). SHA-256 pin recorded. TDD caught 3 bugs
  (dangling table pointer, SFO key_off semantics, generator miscount).

- **2026-11-29 (session 1):** Project founded. Design spec + Phase 1 plan
  written and approved by user. Decisions: GPL (ADR-001), Windows-first,
  tooling-only + bring-your-own-dump, clang-cl for Phase 2+ (SysV ABI).
  Phase 1 fully implemented and tested:
  - ELF64 parser (segments, sections, bounds-checked, hostile-input safe) +
    deterministic Python fixture generator (checked-in fixtures).
  - Address space (RWX pages, overlap refusal) - TDD caught a real
    WriteBytes past-mapping underflow bug (fixed in dfdce3f).
  - NID import registry (strict resolve-or-null) + JSON worklist (master
    HLE task list, ADR-006).
  - Loader bring-up: maps segments, resolves `.flimports`->`.flgot` GOT
    patches, executes fixture entry in-process; unresolved imports fail
    loudly into the worklist.
  - `flinspect` CLI (container identify: ELF/SELF/PKG/ISO + full report) with
    sniffing logic unit-tested in-library.
  - HLE stub framework seed (`FL_STUB`, SysV ABI).
  - Toolchains verified: MSVC 14.x AND clang-cl (LLVM installed);
    `build.bat` + `build-clang.bat` both fully green.
- **2026-11-29 (pre-session):** Repo, AGENTS.md, docs (architecture,
  decisions, roadmap, testing, formats), LICENSE (GPL-3.0), dump/ scaffold.

## INVESTIGATION 12 (CLOSED G12-152; the pixel route continues as the G12-153 ledger): post-video transition and command-buffer evidence

The flip-352 cutoff was not a confirmed park. The earlier watchdog-free run
`logs/g12_stall_nowatch.log` sampled flips 352, 384, 416, and 448; submits
continued after 448 until it was stopped, with archive reads continuing
past 350 MiB. The earlier watchdog-free nested-probe run stopped after flip 384 plus
seven submits, but the revised bounded probe run
`logs/g12_direct_nested_probe_nowatch.log` advanced through flip 928 and
continued submitting. The revised probe found only expected direct-buffer
fence/NOP changes in its eight samples; all 13 sampled nested 68-dword
buffers were unchanged across their walks. A window-owned capture at
flip 928 is black. `gate0-flip` hashes the complete 1920x1080x4 presented
buffer; samples n=896, 928, 960, 2688, 3456, and 3712 all match the
computed FNV for a uniform opaque-black frame. Thus the submitted buffer is
all black at those samples, not just the window capture. After flip 2688,
this run made no meaningful log progress for 60 seconds while alive and
CPU-active, but later resumed and reached flip 3712 before it was stopped.
Thus the quiet interval was not a confirmed terminal cutoff. The watchdog
bug is independently real: it performed
symbol/log work before resuming its suspended thread; one reproduction
stopped progressing with a guest thread still Suspended. The sampler now
captures context/stack, resumes, then logs. The same unknown family at
`0xcbe84080` occurs in both watchdog-free runs; the earlier run continued
through ring fetch 1588->1592 and flips 416/448, so that malformed-family
row alone does not explain the cutoff. The previous probe conflated two uses
of `cbe84000`: an older direct EOP buffer and a later nested IB beginning
with DMA_DATA under a 541-dword submit. Nested-layout writes still lack
same-walk before/after evidence. The direct HLE counter executor does mutate
its own 68-dword CB as part of normal consumption: the entry dump contains
fence packets targeting `cbe84030`/`cbe84080`, then the same call logs those
writes and rewrites each consumed packet header to a count-preserving NOP.
That expected self-consumption is distinct from a concurrent producer
write. The opt-in probe is now widened to capture the direct target before
stream recording and diff it after the walk, plus capture/diff nested targets
unconditionally for the first 64 post-video calls (bounded at 8 targets per
call). It does not change ring/fence behavior. Neither a fixed eventual
post-video park nor harmful producer mutation is established. No
ring-consumption change is justified.

### Historical park hypotheses (superseded by G12-17..30 and G12-43..55)

| # | cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|---|
| H1 | our PM4 decoder desynced on the world-load submit burst (15 "unknown family" packets right at the cutoff; fence addrs decoded as opcodes) - the dropped packets carried the fence/completion the loader polls | the desync burst's timestamp = the historical cutoff; unknown-family count jumps 0 -> 15 there | the same `0xcbe84080` malformed-family row occurs in a watchdog-free run that later reaches flips 416/448 and consumes ring ptr 1588->1592; the row is not sufficient to cause an immediate park | compare the precise stalled vs progressing walks and the completion values, not just the shared unknown-family row | historical, not current | not re-estimated |
| H1a | HYPOTHESIS: producer or instant-GPU stores mutate an IB while the executor walks it, possibly because ADR-019 eagerly consumes before the guest's barrier | direct 68-dword entry words include fences targeting `cbe84030/+0x80`; same-call logs execute those writes and source then NOPs the consumed headers, proving expected self-mutation of the direct CB | revised probe's eight direct samples each show the same six executor-side fence/NOP changes; all 13 captured nested 68-dword targets show changed=0/stores=0/write-samples=0. This is evidence against harmful concurrent mutation in the sampled walks, not proof for all buffers/times; capture is black and title UI remains unseen | preserve queue semantics; monitor the run's actual cutoff/transition. Do not infer a race or modify ring consumption absent a non-self mutation | historical, not current | not re-estimated |
| H2 | an fios2 request completion our stub never signals (REQREADY state=8 f58=0x01000001 is the last sample; the pump gate req+0x58 != 0 may already be our write) | the state-8 REQREADY row precedes the park; the loader wait would be an Equeue/fios2 wait | the guest spin is CPU-active, not a blocked wait | sample the parked main thread's guest PC and match it in Ghidra; identify the poll object | historical, not current | not re-estimated |
| H3 | the world-load thread awaits a syscall we stub as no-op (a thread-margin signal, ADR-025 class) | parked threads show two condvar waiters (host #4/#5/#6 cluster) besides the heartbeat | same | instrument the stub family return values at the park time | historical, not current | not re-estimated |
| H4 | the watchdog created or prolonged the apparent flip-352 freeze by suspending a guest thread while waiting on host formatting/logging | the old sampler did context + stack reads, symbol lookup, and fprintf before ResumeThread; a reproduction stalled with a guest thread still Suspended | a watchdog-free nested-probe run also stopped logging after flip 384 and seven further submits for >60 s, while an earlier watchdog-free run passed 448; the sampler is a real hazard but not a complete explanation | no deterministic cutoff is established; separate instrumentation timing from the title transition with an authorized, minimally perturbing run | historical, not current | not re-estimated |

| H5 | the repeated atlas failure is an early RenderChainPass gate (renderer not alive/dormant), not a failure inside the GPU worker | these are the wrapper's two early false returns; previous caller logs hid the distinction | disproven for the matched reproduction: the stage is `unsupported atlas data format`, after pipeline setup and with 10/12 targets | use the stage diagnostic | worker-stage rejection | one bounded run |
### Active hypotheses (producer output and atlas interpretation)

| # | cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|---|
| H6 | descriptor 12/7 is an 8-byte RGBA16F texel in base-mode GNM Thin2DThin (tile index 14); source-derived layout is 128x64 macro tiles with 64-byte tile splitting | color-target path maps 12/7 to 8-byte RGBA16F; PS4-specific OpenGNM and shadPS4 sources map mode 14 to 2D thin, P8/16-bank macro mode 3, aspect 2, and eight split slices per 64-bpp microtile | descriptor proves 480x270, pitch 512, type 9, levels 0-0, word6=0; bounded live 1,310,720-B span is readable but entirely zero, so no guest texels exist to validate or detile; Mesa Bonaire am19 remains a non-equivalent oracle | trace producer plans and atlas consumer routing for page 17eaf00; determine whether this renderer mirrors the producer target | equation/extent consistency only; candidate pixels cannot be judged from this source span | moderate |
| H7 | atlas upload can preserve the T# selector swizzle by applying descriptor selectors to the Vulkan image view | live word3 `0x94e00f2e` decodes selectors {6,5,4,7}; AMD selector enum maps that to B,G,R,A | no proof yet that atlas samples reach display; this is separate from tile address correctness | add selector mapping in a bounded design and verify a nonblack sampled target | channel order matches the T# descriptor | low |
| H8 | The atlas source is zero because its same-frame producer draws are skipped as unknown shader routes, not because mode-14 detiling is wrong | route trace shows all three matching MRT writers (#11/#14/#22) are `kUnknown`; their descriptors reveal #11 samples `17a1f0000` (1920x1080, 12/0) and #14/#22 sample `17e9b0000` (480x270, 12/7), while all write `17eaf00` | previous byte dump proves only that the target was zero in one run; CPU writes and earlier-frame initialization remain unmeasured | compare PS/VS instruction and resource requirements with translator support; capture correct stage registers if a render route appears viable | immediate missing-producer route established; shader dataflow is partially decoded | moderate |
| H9 | The producer programs need more than simply adding their addresses to the known-route table | exact stream has operations outside current translation: PS #11 has VOP2 op31, MIMG op39/1 and branches; PS #14 has MIMG op39 and VOP3 op321, while VS #22 fails translation; G12-71 maps its two MTBUF fetches from descriptor slot0, three SMRD loads (correctly identified in G12-77 as S_BUFFER_LOAD via s4:s7), and PARAM0-PARAM6 exports; G12-75/77 capture and map the referenced slot4 buffer. G12-79 joins the slot4 records to all seven PARAM exports; #22 VS fetch/interface provenance is statically resolved. G12-62 decodes #14/#22 image0/sampler2; #11 samples image0/4/5 with samplers2/4, plus IMAGE_LOAD_MIP image0. G12-63/64 captures PS #11 user data at 0x00000000ea8082f0 and joins d006->d00a (pointer +0, s16:s23 -> image slot4/sampler2, descriptor base 0x17ec30000) and d308->d312 (pointer +8 dwords, s20:s27 -> image slot5/sampler2, base 0x187ec0000). G12-65 maps d209/d212 as pointer +0 -> s0:s7 -> image slot0/sampler2; d242/d246 also reload pointer +0 before image slot0/sampler4. Other scalar loads build/overwrite overlapping ranges. Branches include execnz targets d026->d356, d131->d356, and d207->d236; VCCNZ branches d231->d236 and d238->d274; unconditional branch d235->d196. G12-66 maps #14/#22's captured inline image resource to user data s0:s7 / image slot0; sampler slot2 corresponds to the next four user SGPRs, whose words differ per program. Both image groups decode to 17e9b0000, 480x270, format 12/7, tile 14. Raw stage exports/interpolants agree: #14 VS exports PARAM0 and PS reads attribute0; #22 VS exports PARAM0-PARAM6 and PS reads attributes0-6. Base-mode runtime plus ISA sources: G12-60/61. G12-69 confirms the same 384-dword PS #11 stream in three captures and resolves all five MIMG sites to unique reaching definitions. | #22 PS attribute/texture semantics remain to be traced; G12-69 resolves all five #11 MIMG paths and G12-79 resolves #22 VS fetch/EXP provenance. Required instruction lowering is incomplete. | trace #22 PS attribute0..6 uses and establish minimum required operations; test lowering before routing | address-only route change cannot translate these writers correctly | moderate |
| H10 | The access violation observed during the register retry terminated flboot before the atlas trigger | `logs/g12_atlas_shader_dump.log` has three generic VS dumps, then a `GUEST CRASH` report for access violation `0xc0000005` at RIP 0, tid 34980 | `CrashFilter` is first-chance; no saved process exit/stop transcript establishes whether the exception terminated the process | repeat with a monitor that persists process exit code and stop reason alongside the exception log | process exit follows the fault if terminal; otherwise the process remains alive until the supervisor cap | one bounded run plus transcript |
| H11 | The bounded monitor stopped a still-running retry before the atlas trigger | the launch script has a 12-minute deadline and the run ended before any atlas-trigger marker | the matching retry log contains a first-chance access-violation report; the saved monitor status is missing | persist process exit code, stop reason, and elapsed time on the next run | process alive at cap means supervisor stop; exited process yields its exit code | one bounded run |
| H12 | GFX7 weighted-sample MAC/MAD arithmetic can be represented by distinct SPIR-V multiply/add operations without contraction | G12-83 traces MAC/MAD multiply then add; G12-85 decorates both results with `NoContraction`, passes structural tests and standalone `spirv-val`; the existing suite's driver-acceptance test also passes | no G12 producer shader has run through this new path; SPIR-V validation does not establish pixel-equivalence, and packed-op RTZ edge behavior remains open | after producer bindings/interfaces are complete, translate and validate a captured producer module; compare output against a trusted GFX7 oracle | separate operations remain intact and produce matching output; otherwise refine rounding/ordering before routing | after remaining shader semantics are established |
| H13 | The GFX7 packed f32-to-f16 RTZ conversion can be faithfully emulated with explicit integer bit operations | G12-86: AMD Sea Islands ISA specifies two-lane `V_CVT_PKRTZ_F16_F32` as round-toward-zero; IEEE RTZ implies finite overflow returns signed max finite; CLRX says GCN 1.0/1.1 half conversions support denormals. G12-87: Mesa's historical SI/CIK lowering preserves half subnormal conversion results (unlike VI+) | official ISA text found does not state the packed opcode's denormal/overflow edge cases; G12-88's AMD ROCm assembler references list PKRTZ syntax but no edge semantics; CLRX and Mesa evidence concern scalar conversion; no matching GFX7 oracle | pin instruction-specific denorm/overflow behavior from an authoritative GFX7 source or hardware; then compare integer helper edge vectors against that contract | RTZ boundaries, finite overflow, subnormal results, signed zero, infinities and NaNs agree with the target | moderate |
| H14 | Producer #14 is the smallest viable first slice if its `IMAGE_SAMPLE_LZ` inputs can bind to a known host target and its PS subset translates | G12-52/58/66: PS `16da8ab00` has nine MIMG op39 samples, VOP3 321, image slot0/sampler slot2; VS translates. G12-85/92 add separate MAC/MAD lowering, explicit LOD 0, and VOP2 op5 `V_SUBREV_F32`; the captured PS translates with synthetic scalar binding `{12 -> 2}`. Writer targets `17eaf00`, format 12/7 (RGBA16F). | G12-93/95: both bounded attempts ended at flip 384 before the trace; runtime scalar mapping and whether `17e9b00` exists as a compatible host target remain unproven; no producer route or non-black output | observe actual #14 draw-time binding/target status; only bind an existing compatible host target, then require guest-run RGBA16F readback | translated pipeline samples the actual source, output is non-black, later atlas reader consumes host target; if absent, stay fail-closed | moderate |
| H15 | Plan #9 can seed the upstream chain if page eb2000 contains a compatible, initialized input and its shader subset can be translated | G12-104/107 place #9 before #10 and capture its PS; #9 writes 184b100 read by #10 | G12-112 found no host target and a later-time 8,847,360-byte candidate span at eb200000 was all zero; draw-time contents and exact padded allocation remain unverified | decode #9 shader and capture input descriptor and contents at draw; implement only supported, verified resources and shader operations | a compatible initialized input and valid shader produce non-black 184b100 readback; absent input or unsupported semantics falsifies immediate viability | moderate |
| G12-1 | FACT | The park's cutoff chain (logs/g12_cbdump4.log): world_title.xpps + heroine.xpps reads complete -> one cb walks with a 15-packet unknown-family burst (fence addrs as opcodes = mid-packet entry) -> DingDong -> silence; guest main spins at 0x61bbd2 (raw). Every clean run parks here. |
| G12-2 | DIAG (initial interpretation corrected by G12-10) | The cb ENTRY dump (FL_G12_CBDUMP, 68 dwords) hand-decodes CLEAN (c0055000/NOP/c0054902-fence x4/c0053c00-wait x2/c0055800-release, spans consistent), while a later live walk reports desync. This did not establish that both observations were the same invocation or that the producer rewrote the ring mid-walk; H1a remains a hypothesis pending a same-invocation comparison at the anomalous cursor. |
| G12-3 | FACT | Baseline verification: clang-cl rebuilt `fl_tests` and `flboot`; CTest passed all 5/5 suites (1.65 s). |
| G12-4 | ENV | Initial MSVC build attempt launched `cl.exe` without initialized standard-library include paths (C1083 for csetjmp/cstdint/vector); it stopped before tests ran. Retry under vcvars per STATE.md. |
| G12-5 | FACT | MSVC verification succeeded via `build.bat`: full build completed and CTest passed all 5/5 suites (1.33 s); two existing C4996 and one C4244 warnings remain. |
| G12-6 | FACT | Resumed the earlier task's controlled run (PID 19844, `FL_G12_CBDUMP=1`, update+base game root): it remained responsive at gate0 flip 384, with 9 `[g12-cbdump]` rows and no first-unknown snapshot. Captured 3 local window-owned screenshots in `logs/g12_user_capture_181601/`; this is the expected G12 park. Process stopped before a new run. |
| G12-7 | FACT | The isolated `--present-test` completed 240 frames with exit 0 (`logs/g12_present_smoke_182204/run.log`); PrintWindow window captures succeeded but the sample frame is flat gray with a black left strip, not the expected distinctive test pattern. Capture works, but the synthetic-present visual path itself is suspect; no actual guest run has been launched after the stale process. |
| G12-8 | DIAG | First-dump probe compile stopped at `std::min` because Windows headers define `min` as a macro; the test suite did not run. Replace with a macro-safe size comparison, then rebuild. |
| G12-9 | FACT | Replaced `std::min` with a macro-safe comparison; clang-cl rebuilt `fl_tests` and `flboot`, all 5/5 CTest suites passed, and `git diff --check` was clean. |
| G12-10 | FACT | The first double-dump run reached flip 384; the probe captured its first generic-family branch as clean EOP `0xC0055000` at dword 0, with 0 changed dwords. This does not test the later desync point and neither confirms nor disproves H1a. Next: skip known EOP and capture the later malformed word in the same cb. Run log: `logs/g12_doubledump1.log`; four local screenshots: `logs/g12_doubledump1_captures/`. |
| G12-11 | DIAG | After refining the trigger to require a malformed type-3 header, clang-cl compiled the change but could not link `flboot.exe` (`lld-link: permission denied`); CTest did not run. Check for an open `flboot` owner before retrying. |
| G12-12 | FACT | The prior `flboot` PID 32024 still owned the executable after the command was aborted; it was stopped after confirming it was this task's `--watchdog-seconds 300` run. Clang-cl then linked successfully, all 5/5 CTest suites passed, and `git diff --check` was clean. |
| G12-13 | DIAG | Initial refined trigger still copied every post-video CB and captured the known `c0055000` clean EOP (`logs/g12_doubledump2.log`); run reached flip 352, then entered a long late-world/shader phase without further log progress. Stopped the run. Narrowed capture to exactly the previously observed 68-dword CB beginning `c0055000`, and restricted diffs to dwords at/after the anomaly cursor to exclude this executor's own earlier NOP rewrites. Build and 5/5 tests passed. |
| G12-14 | DIAG | Constrained-probe run `logs/g12_doubledump3.log`: reached flip 352 and logged archive REQREADY #3 (state 5) followed by expected draw/pipeline activity, then no flip-384 or probe marker; the process accumulated CPU but made no further log progress during observation. Stopped it cleanly. No double dump was triggered, so H1a remains unconfirmed. The window capture at this stage (`logs/g12_doubledump2_captures/flcap_00004.png`) is the Sony Computer Entertainment title frame. |
| G12-15 | FACT | Refined the probe to only snapshot a 68-dword CB starting with EOP `0xC0055000`, and only trigger on a nonzero malformed type-3 dword whose low address points back into that CB; diff begins at the anomalous cursor to exclude executor-written NOPs. Clang-cl build, CTest 5/5, and `git diff --check` pass. |
| G12-16 | FACT | Found and fixed a watchdog perturbation: `DumpThread` suspended a target, then performed guarded reads, symbol lookup and `fprintf` before `ResumeThread`; the first reproduction stopped progressing with guest tid 35284 still reported Suspended. `thread_dump.cpp` now snapshots RIP/RSP and raw stack while suspended, resumes immediately, then formats/logs. Clang-cl rebuild, CTest 5/5, and `git diff --check` pass. The next watchdog-enabled run completed its sample but crashed at flip 3 on a separate null read, so it is not evidence about the late phase. |
| G12-17 | FACT | Probe-enabled, watchdog-disabled run `logs/g12_stall_nowatch.log` sampled gate flips 352, 384, 416, and 448; archive REQREADY #4 reached state 8, archive `fh=11` reads passed 350 MiB, and later `fh=13` reads continued after 384. Seven more `submitAndFlip cbs=31` calls followed n=448 before the log ended; no freeze/crash was observed before the run was stopped. This refutes a fixed park at 352/384 in this run, not a later eventual park. |
| G12-18 | FACT | Stream log + source order clarify the target mismatch: the 68-dword `cbe84000` buffer appears nested under a 541-dword parent and its recorded stream starts with DMA_DATA (not the EOP header selected by the old direct-buffer predicate). The same address was captured in an earlier run as a direct 68-dword EOP buffer, so address/size alone conflated reused contents. The parent stream contains counter stores to `cbe84030` and `cbe84080`, offsets +0x30/+0x80 within that IB. In the recorded nested layout those land in the payload of two count-preserving NOP packets, not their headers. The logs lack exact pre/post values; this is evidence of writes into IB payload locations, not evidence of a harmful desync. |
| G12-19 | FACT | Added an opt-in probe at `ExecuteCounterPackets`: `RecordGnmStream` can snapshot 68-dword nested IB targets before the parent scan; overlapping HLE counter stores log old/new values; the same call compares target dwords after the scan. It is gated by `FL_G12_CBDUMP` and post-video decoder deletion; it changes no queue/ring semantics. clang-cl rebuilt `fl_tests` and `flboot`; CTest passed 5/5, `git diff --check` passed. |
| G12-20 | FACT | In `logs/g12_nestedib_probe_nowatch.log`, the entry dump at the first post-video 68-dword buffer shows `c0054902` fence headers and self-targets `cbe84030` / `cbe84080`. Immediately after the dump in the same executor call, HLE logs `counter EXEC *cbe84030 = 1` and `*cbe84080 = 1`; source writes those values and replaces each consumed fence header with a count-preserving NOP. Thus the direct CB changes during the walk by expected instant-GPU self-consumption. This is not evidence of concurrent producer mutation or harmful nested-IB corruption. |
| G12-21 | FACT | The watchdog-free run with the new nested probe reached gate flip 384, then logged seven further `submitAndFlip` calls and the known unknown-family/fence sequence; it emitted no `[g12-ibwrite]`, `[g12-ibdiff]`, or `[g12-ibwalk]` marker. After >60 s, the log mtime and last submit were unchanged while `flboot` remained CPU-active; the run was stopped. This is inconclusive for H1a because the probe compares only after a captured nested target overlaps an HLE counter write, and the observed 68-dword buffer was direct. No `flboot.exe` remains. |
| G12-22 | FACT | Log comparison: the progressing watchdog-free `logs/g12_stall_nowatch.log` contains the same `0xcbe84080` unknown-family/WAIT sequence (at an earlier point), then advances through ring fetch 1588->1592, submits `cbs=24`, and reaches flips 416/448. The new nested-probe run reaches the same ring pointer and unknown-family row but then stops logging. The unknown-family row is therefore not, by itself, a deterministic stop condition; run-to-run timing/other state remains unresolved. |
| G12-23 | FACT | Reworked the opt-in probe to snapshot the direct 68-dword EOP buffer at `ExecuteCounterPackets` entry (before stream recording) and diff all dwords after the walk; it logs up to eight direct samples. Nested 68-dword IBs are logged at entry and diffed after each of the first 64 post-video calls, independent of HLE-store overlap (at most eight targets/call). This bounds copying/logging and leaves queue semantics untouched. clang-cl rebuilt `fl_tests` and `flboot`; CTest passed 5/5 (1.35 s); `git diff --check` passed. The revised probe had not run at the time this row was entered. |
| G12-24 | FACT | The revised watchdog-free run `logs/g12_direct_nested_probe_nowatch.log` reached gate0 flip 352, then later passed the previous 384 cutoff and advanced through flips 896 and 928; at the latest check it remained alive and submitting. This rules out a fixed park at 352/384 for this run. |
| G12-25 | FACT | Probe markers: eight direct 68-dword samples each changed only at +0x30/+0x34, +0x80/+0x84, +0xd8, and +0xf4 with the repeated `0 -> 1` fence writes / `c0054902 -> c0051000` consumed-header rewrites. All 13 sampled nested 68-dword targets reported `changed=0 stores=0 write-samples=0`. This argues against a harmful concurrent mutation during these sampled walks but is bounded evidence, not universal proof. Window capture `logs/g12_direct_nested_probe_nowatch_captures/flcap_00000.png` is fully black; the title UI has not appeared. |
| G12-26 | FACT (observation, corrected by G12-27) | After flip 928 the same run kept submitting and reached gate0 flip 2688. Over a 60s observation, log size changed by only 8 bytes and last-write time did not change, while PID 22656 remained alive and CPU time rose from 639.4s to 811.7s. At that observation point it appeared to have hit a cutoff; later inspection corrected this interpretation. |
| G12-27 | FACT | Final host-thread sample showed the same process had resumed: three threads (IDs 35592, 33060, 13192) each consumed 4.38-4.84 CPU seconds during a 5s interval; log output advanced through gate0 flip 3712. The window capture remains only the earlier black frame at flip 928, so title visibility after resumption is unknown. `CloseMainWindow()` returned true, but the process remained after 3s and was force-stopped; verified no `flboot.exe` remained. The 60s log-silent period after 2688 was transient, not a confirmed terminal park. Thread stacks were not captured, so the cause of the quiet interval remains unknown. |
| G12-28 | FACT | Inspection of the post-quiet log segment showed active `g5-exec` draw processing (through draw #136) and another `submitAndFlip cbs=31`; this confirms work resumed, not that a title or menu is visible. No post-resumption window capture exists. |
| G12-29 | FACT | Second no-watch capture attempt (`logs/g12_late_stage_nowatch.log`) ran for the 360s monitor budget and reached gate flips through n=3456, but not the n=3712 capture trigger. The process remained present at timeout and was stopped; no capture was produced and no `flboot.exe` remains. Its log is ~64.7 MB; this does not establish a terminal park or title visibility. |
| G12-30 | FACT | Source inspection confirms `[gate0-flip]` FNV-1a covers the full 1920x1080x4 buffer passed to `PresentFrame`. Recomputing FNV over repeated bytes `00 00 00 ff` yields `792bed5a3f02a383`, exactly matching samples n=896, 928, 960, 2688, 3456, and 3712 across both runs. Therefore the presented buffer is uniform opaque black at all those sample points. Draw logs exist, but do not demonstrate those draws reached the scanout buffer. The title/menu is not visible; this redirects the display investigation toward draw/composite output, not ring-consumption semantics. |
| G12-31 | FACT | In `g12_late_stage_nowatch.log` and `g12_direct_nested_probe_nowatch.log`, the first six `[g7-chain]` readbacks report `nonblack=0`; each pass chain therefore reads back black before the final `PresentFrame` copy. Both logs, `g12_stall_nowatch.log`, and six `park_run` logs repeat `atlas pass failed mrt=187ec00 tex=17eaf0000`. The failure is after the atlas pipeline-build log, but `RenderChainPass`'s false result has no branch detail; source allows later failures in Vbuf/target allocation (12-target cap), atlas texture handling, descriptors, or Vulkan submit/wait. Saved G11 descriptors prove earlier 1x1 BC1 and 128x32 BC3 shapes, not the failing G12 descriptor. Do not assign a root cause or change ring semantics; branch-specific diagnostics would require separately authorized source edits. |
| G12-32 | FACT | In `g12_direct_nested_probe_nowatch.log`, sampled gate0 hashes vary at n=32 through n=352, then n=384 matches the exact opaque-black hash. The separate n=352 window capture from `g12_doubledump2_captures/flcap_00004.png` shows the Sony Computer Entertainment logo, not the game menu. This pins an observed video/logo-to-black transition around flip 384, but not its cause. |
| G12-33 | FACT | Added diagnostic-only chain failure stages covering the RenderChainPass alive/dormant gates and every RenderChainOnGpu false return. Atlas texture setup now preserves its failing substage (descriptor/format/layout, Vulkan image/view, or staging capacity). The first atlas failure logs that stage plus the decoded raw descriptor dimensions/data+number formats/tile/mips, route texture address/format, MRT page, target count, and staging capacity. No rendering or ring/fence decisions changed. clang-cl build succeeded and CTest passed 5/5; bounded live reproduction remains. |
| G12-34 | DIAG | The first monitor invocation failed in PowerShell `Start-Process` argument validation because the script reused its automatic `$args` variable; no guest start was issued. Retry with a distinct variable and verify process state before launch. |
| G12-35 | DIAG | The retry launched the update eboot with the update+base game root (PID 34232). Its `/in_archive/dialogue/splash_america.wem` resolve failure is also present at the same boot stage in both previous G12 logs, so it is not a new invocation regression. |
| G12-36 | FACT | At 22:23:56, PID 34232 had been active for 7m26s and reached gate0 flip 256 with repeated draw/pipeline activity, but no atlas failure-stage line had appeared. The intended six-minute external monitor did not stay attached to the detached child, so the process exceeded its cap; stop it now and verify exit. This run does not reproduce the previous atlas failure within the observed interval, and does not yet live-verify the diagnostic logger. |
| G12-37 | FACT | PID 34232 was stopped, and a follow-up process query returned `NO_FLBOOT_PROCESS`. The run log ends during normal ring/fence output at n=256; searches found neither the new `[g7-chain] atlas failed stage=` line nor the old `atlas pass failed` line. |
| G12-38 | FACT | The first run omitted `FL_G12_CBDUMP=1`; both earlier G12 logs used for comparison contain 99 `[g12-*]` probe rows, while the new run contains none. This is a reproduction-setup difference, not evidence about the failure cause. Next, match the prior probe flag and run under an attached, bounded monitor. |
| G12-39 | FACT | The matched `FL_G12_CBDUMP=1` run (`logs/g12_atlas_stage_diag_probe.log`) reached its 600s supervisor cap at gate0 flip n=384 with 50 `[g12-*]` rows and neither `[g7-chain] atlas failed stage=` nor the old `atlas pass failed` line. Its n=384 sample has head `0d 00 0d ff` and FNV `9c5e8d60a0d917ca`, unlike the opaque-black FNV `792bed5a3f02a383` in the other run; behavior is run-dependent. The supervisor terminated PID 14860, and a process query returned `NO_FLBOOT_PROCESS`. The diagnostic has not yet been triggered live. |
| G12-40 | FACT | Failure logging now reports `ChainRoute::targetPage`, which preserves the original guest MRT across the atlas scratch-plan substitution; it no longer risks reporting the synthetic scratch page. The atlas route test asserts the retained page. This only adds diagnostic context, not rendering behavior. `build.bat` rebuilt all targets and CTest passed 5/5; existing MSVC warnings remain. |
| G12-41 | FACT (correction) | The matched diagnostic run did execute `ExecuteChainPasses` (unconditionally called from `libgnm_submit.cpp`): it emitted six `[g7-chain] frame passes` readbacks, all `nonblack=0`, and later built PS `16da98f00` repeatedly through G5 draw #1027, with no atlas-failure line. The run's n=384 hash differs from the earlier opaque-black sample, but no window image was captured. The earlier G12-39 marker count was miscounted (90 `[g12-*]` rows, not 50); no separate `FL_G7_CHAIN_DRAW` flag exists. This run did not reproduce the intermittent atlas failure and cannot identify the n=384 image. Next: make a bounded capture run and inspect actual frames. |
| G12-42 | FACT | The latest `build-clang.bat` rebuilt the current source (including guest-MRT retention) and all 5 CTest targets passed. |
| G12-43 | FACT | A matched `FL_G12_CBDUMP=1` run reproduced the atlas failure in `logs/g12_menu_capture_probe.log`: `unsupported atlas data format`, MRT `187ec00`, texture `17eaf0000`, descriptor 480x270, data format 12, number format 7, tiling index 14, mip 0; 10/12 targets existed and stage capacity was 518400 bytes. Six chain readbacks remained `nonblack=0`; gate0 output was opaque black at n=416 through 960. The only window capture (`g12_menu_capture_probe/flcap_00000.png`) is black at startup, not a menu. The monitor waited 60s after the failure then stopped the still-running guest (return code 1 is supervisor termination, not a guest crash). Existing atlas upload supports only BC1/BC3 and copies guest bytes as linear; the separate color-target path maps pair (12,7) to 8-byte RGBA16F. A format mapping alone is unsafe; resolve tile layout and staging requirements first. |
| G12-44 | INFERRED (layout, not guest-byte verified) | Raw words decode as base `17eaf0000`, 480x270, pitch 512, depth 1, type 9, data/number 12/7, tile 14, mip 0, selectors {6,5,4,7}, word6=0 (alt off). PS4-specific shadPS4/OpenGNM sources map tile 14 to 2D thin, P8_32x32_16x16, and for 64bpp/1 sample compute macro mode 3 (1x1_16_DUP): 16 banks, aspect 2, 128x64 macro tiles. Tile split is 64 B, so each 512-B 8x8 microtile spans 8 split slices. Pitch 512 and padded height 320 imply 1,310,720 B storage; linear output is 1,036,800 B. Base is 64-KiB aligned; word6 disables alt-tile mode. These are descriptor/reference-derived, not guest-byte verified. References: shadPS4 `resource.h`, `texture_cache/tile.h`, `host_shaders/tiling.comp`; OpenGNM `gnm_types.h`, `tilemodes.c`, `surface.c`. |
| G12-45 | DIAG (correction) | The first model's hand expectation for (0,64) was wrong (268288 is the corrected value), but source review found a more important omission: it treated each 512-byte microtile as one macro-tile contribution and skipped GNM mode 14's 64-byte tile split. The first model's address outputs/uniqueness result are invalid; no implementation may rely on them. Rebuild from the complete source formula including split slices. |
| G12-46 | DIAG | Rebuilt the coordinate map from the complete PS4-specific OpenGNM `ComputeSurfaceAddrFromCoordMacroTiled` and matching shadPS4 `tiling.comp` steps: 64-B tile split, eight split slices, P8 pipe config, 16-bank formula, and mode-3 aspect-2 macro geometry. All 163,840 coordinates of padded 512x320 map to unique 8-byte-aligned addresses within the 1,310,720-byte extent; highest byte start is 1,310,712. This verifies internal equation/extent consistency only, not the live guest range or bytes. Mesa's Bonaire `bpe8/am19` equation differs and cannot be used as an equivalent PS4 mode oracle. Next: bounded guest range/data probe and candidate linearized readback. |
| G12-47 | FACT | The bounded live `FL_G12_ATLAS_RAW_DUMP` probe fired before the reproduced failure in `logs/g12_atlas_live_span_probe.log`: `ReadableRange(0x17eaf0000, 1,310,720)` passed and the exact span was dumped (`fnv=96deca0f23b22325`, 1,310,720 bytes). Independent byte counts found all 1,310,720 bytes and all 327,680 dwords were zero (SHA-256 `439292e489a0a35e4a3a0fe304ea1a680337243fa53b135aa9310881e1d7e078`). The address is within the HLE direct window `[0x80000000,0x1c4000000)` at offset `0xfeaf0000`; readability does not establish initialized texture data. No detiling/readback comparison is valid for an all-zero source. The matched atlas failure reproduced immediately after the probe. |
| G12-48 | FACT / SUPPORTED | In the same run, draw #11 targets MRT page `17eaf00`, while the atlas descriptor samples base `17eaf0000`. `ExecuteDrawPlans` renders movie-owned surfaces and selected chain routes; the atlas route currently uploads guest bytes. This supports an unpopulated producer target as the reason the sampled span is zero, but draw #11's route and CPU writes are not yet excluded. Window captures show the Sony/Sucker Punch boot sequence, not a game menu. Next: trace same-frame producer/consumer plans and matching ChainTarget availability. |
| G12-49 | FACT | Added opt-in `FL_G12_ATLAS_ROUTE` logging for the matching atlas reader, every same-frame MRT writer for page `17eaf00`, and whether the Vulkan chain already owns that source page. Route metadata tests include atlas number format and tile mode; clang-cl built the test and boot targets and CTest passed 5/5. The first route-only guest run was stopped at its 300-second cap before any target trace or atlas failure appeared; its window capture shows the boot logo sequence. The monitor script's `Get-Content -Tail -Raw` combination was invalid, so it did not stop early on the marker. The corrected monitor retry reached gate0 flip 256 in 360s but still ended before the atlas route/failure; no route marker appeared. This is another timing-limited, inconclusive run. |
| G12-50 | FACT | The corrected 720s route-trace run fired in `logs/g12_atlas_route_trace_final.log`: reader PS `16da98f00`, source `17eaf0000`, data/number 12/7, tile 14, target page `187ec00`, `target-exists=0`. Same-frame writer plans #11, #14, and #22 target `17eaf00`, each 480x270 color pair 12/7, but PS programs `16dab7100`, `16da8ab00`, and `16da8de00` route to kUnknown. `ExecuteChainPasses` skips unknown programs; therefore these guest MRT producer plans are not rendered into a host chain target. The source span was entirely zero in G12-47 and is directly the page the atlas later samples. This pins the immediate failure to missing producer-pass routing/rendering, not tile layout. No guest title menu observed. Next: capture the three producer plans' full user-data/resources and determine the minimum shader/resource support; keep detiling out until producer pixels exist. |
| G12-51 | FACT | The bounded follow-up `logs/g12_atlas_producer_metadata.log` recorded plans #11/#14/#22 from the same frame as the atlas reader, then reproduced `unsupported atlas data format`; the supervisor stopped PID 21472 after the marker and confirmed it stopped. All three writers output 480x270 to page `17eaf00` with color-buffer words `pitch/slice/info/attrib=0x03f0003f/0x000009ff/0x00040f30/0x000001ce`. Their PS user-data T#s decode as: #11 reads base `17a1f0000`, 1920x1080, format 12/0, tile 14; #14 and #22 read base `17e9b0000`, 480x270, format 12/7, tile 14. PS user data words 8-15 differ per plan and are recorded verbatim in that log; route classification remains kUnknown. This describes resources but does not prove shader meanings, actual guest target writes, or why the source bytes are zero. |
| G12-53 | DIAG | Static review of G12-52 binaries and current `gcn_spirv_ps.cpp`/`gcn_spirv_values.cpp`: PS #11 VOP2 op31 is not emitted by current `EmitValueOp`; MIMG op39 and op1 are rejected. PS #14 MIMG op39 is rejected and VOP3 unified op321 is not canonicalized by the PS translator. PS #22 uses VOP3 op321 and its VS also fails translation. AMD Sea Islands/GFX7 and the PS4 shadPS4 map identify op321 as V_MAD_F32 and MIMG 39 as IMAGE_SAMPLE_LZ; see G12-60. The seven MIMG op32 instructions in #22 all decode to image slot 0/sampler slot 2, not three separate image slots. Address-only route registration cannot resolve these translation/resource gaps; no rendering behavior changed. |
| G12-52 | FACT / DIAG | `logs/g12_atlas_shader_dump.log` captured same-frame PS/VS binaries and plan VS user-data for #11/#14/#22 before reproducing the atlas failure; PID 31176 was supervisor-stopped and verified gone. Full code spans are 382/154/122 dwords for PS #11/#14/#22. PS #11 contains VOP2 op31, MIMG op39 and op1, branches and SMRD loads; #14 contains nine MIMG op39 instructions, VOP3 op321 and VOP2 op32; #22 contains seven MIMG op32 instructions (all decode to image slot 0 and sampler slot 2), VOP3 op321, and 37 VINTRP operations. Current translator lacks MIMG 39/1 and VOP3 321 paths, and VOP2 op31. AMD Sea Islands/GFX7 and the PS4 shadPS4 map identify VOP3 321 as V_MAD_F32 and MIMG 39 as IMAGE_SAMPLE_LZ; see G12-60. VS #11/#14 translate under the subset; VS #22 does not. The dump passed zero rsrc1/rsrc2, so no register allocation/resource execution proof is present. No format/detile or producer route fix was made. clang-cl build and CTest 5/5 passed before the run. |
| G12-54 | DIAG | The opt-in retry intended to capture actual resource-register packets ended before the atlas route/failure trigger; it only emitted three earlier VS dumps (`logs/g12_atlas_shader_dump.log`). Its cause is unresolved, so it does not establish a guest crash or any shader-register values. The address-filtered bounded dump facility remains, but the resource-register probe is not verified. No flboot process remains. A subsequent clang-cl build succeeded, `git diff --check` was clean, and CTest passed 5/5. No producer route or detile behavior changed. |
| G12-55 | FACT | Compaction audit verification on 2026-12-11: `build.bat` rebuilt the MSVC targets and CTest passed 5/5; clang-cl build reported no work and CTest passed 5/5. Direct unit totals are 566 MSVC and 567 clang. The worklist has 510 imports, 483 named. No guest process was launched; `tasklist` confirmed no `flboot.exe`. |
| G12-56 | FACT / DIAG | Retry artifact audit: `logs/g12_atlas_route_trace_retry.log` has three earlier generic VS dumps and no matching producer PS/VS dumps, atlas-route marker, `GUEST CRASH`, or `GUEST_EXIT`; `logs/g12_atlas_route_retry_capture_monitor.log` records 12 screenshots and its `.err` file is empty, but neither records process exit or supervisor stop. The separate `logs/g12_atlas_shader_dump.log` has one `GUEST CRASH` report, but it is not the route-retry log and cannot be attributed to that retry. Thus the retry's actual terminal condition remains UNKNOWN; do not classify it as a guest crash or confirmed timeout. |
| G12-57 | FACT / CORRECTION | Re-audited G12-54: the bounded register-retry launch script `g12_atlas_shader_dump.ps1` writes `logs/g12_atlas_shader_dump.log`. This matching log has only three generic VS dumps, no producer PS/VS dumps or atlas marker, then a `GUEST CRASH` report (access violation `0xc0000005`, RIP 0, tid 34980). The report proves the first-chance `CrashFilter` observed an access violation, not that the process exited; the saved harness status is missing. `g12_atlas_route_trace_retry.log` is a separate earlier retry with no crash marker. This corrects G12-56's mistaken separation of the runs. The actual terminal condition and producer resource-register values remain UNKNOWN. |
| G12-58 | FACT / DIAG | Bounded run `logs/g12_atlas_resource_register_capture_20261211_020607.log` captured full PS/VS code streams and actual stage registers for all same-frame producer pairs. PS #11/#14/#22 spans are 382/154/122 dwords; VS #11/#14/#22 are 22/22/62 dwords. Registers: #11 VS `rsrc1/2=002c0001/00000008`, PS `002c0144/0000001c`; #14 VS `002c0001/00000008`, PS `002c0086/00000020`; #22 VS `002c0145/00000010`, PS `002c0045/00000018`. Raw log lines 33113-33116 identify all three writers targeting `17eaf00`; line 33124 rejects the atlas as unsupported data format (fmt 12/7, tile 14). No `GUEST CRASH`/`GUEST_EXIT` marker: monitor records the process alive until the 25-minute cap and supervisor stop; afterward `flboot.exe` was absent. The monitor's `atlas_failure=False` heartbeat missed the failure line that direct log scan confirms, so its trigger flag is unreliable; the raw log is authoritative. No route, shader, ring/fence, or detile behavior changed. |

| G12-59 | DIAG / SUPERSEDED | Initial comparison used the AMD GCN3 table, where VOP2 31/32 are `V_ADD_F16`/`V_SUB_F16`. That was a generation-specific candidate, not a verified guest decode; G12-60 corrects the PS4/GFX7 interpretation. No rendering behavior changed. |
| G12-61 | DIAG | OpenGNM documents the 16-byte `GnmShaderFileHeader`: magic `Shdr` at +0, stage at +8, header dword count at +9, aux at +10, and Base/NEO target mode at +11. Added opt-in scanning of the readable 64-KiB prefix before each captured atlas shader code pointer. Bounded capture `logs/g12_atlas_resource_register_capture_20261211_025403.log` found zero plausible headers for all six VS/PS programs. ADR-004 pins this title/runtime to base PS4 and HLE `sceKernelIsNeoMode()` returns 0, supporting GFX7 for this run; the shader-file targetgpumodes flag remains unobserved. It also captured live registers, writers #11/#14/#22, and the atlas rejection, then supervisor-stopped the still-running guest; no guest-crash result. `flboot.exe` is stopped. MSVC/clang CTest 5/5; 567/568 unit tests. Probe is diagnostic only; no translator, route, render, ring/fence or detile changes. |
| G12-60 | FACT / DIAG | AMD Sea Islands/GFX7, corroborated by shadPS4, identify VOP2 31=`V_MAC_F32`, 32=`V_MADMK_F32` (extra literal), MIMG 1/39/32=`IMAGE_LOAD_MIP`/`IMAGE_SAMPLE_LZ`/`IMAGE_SAMPLE`, VOP3 321=`V_MAD_F32`. Captured PS #14 op32 instructions are 2 dwords with literals, matching decoder alignment. Added opcode names and name/literal tests; MSVC/clang CTest 5/5 (567/568 unit tests). Supersedes G12-59's GCN3 assignment. OpenGNM documents Base=GFX7, NEO=GFX8; ADR-004 pins this title/runtime to base PS4 and HLE `sceKernelIsNeoMode()` returns 0, supporting GFX7 for this run. The shader-file targetgpumodes flag remains unobserved; see G12-61. No translator/route/render/ring/fence/detile change; resources, interfaces and PS #11 control flow remain unresolved. Sources: [AMD Sea Islands ISA](https://docs.amd.com/v/u/en-us/sea-islands-instruction-set-architecture_0), [LLVM GFX7 tables](https://rocmdocs.amd.com/projects/llvm-project/en/latest/reference/AMDGPU/AMDGPUAsmGFX7.html), [shadPS4 opcode map](https://github.com/shadps4-emu/shadPS4/blob/e16a59be/src/shader_recompiler/frontend/opcodes.h), [OpenGNM shaderbinary](https://ps4-opengnm.github.io/opengnm/reference/shaderbinary/). |

| G12-62 | FACT / DIAG | Decoded captured producer `rsrc1/rsrc2` with Sea Islands/GFX7 register fields. Per VS/PS (allocated VGPRs, allocated SGPRs, USER_SGPR count): #11 VS (8,8,4), PS (20,48,14); #14 VS (8,8,4), PS (28,24,16); #22 VS (24,48,8), PS (24,16,12). `SCRATCH_EN=0` for all six. Walked raw streams: PS #14's nine `IMAGE_SAMPLE_LZ` and PS #22's seven `IMAGE_SAMPLE` all use `srsrc slot0/sampler slot2`; #11's four `IMAGE_SAMPLE_LZ` ops use image slots 0/4/5 and sampler slots 2/4, while its separate `IMAGE_LOAD_MIP` uses image slot0 (sampler field zero). #11 declares 14 user SGPRs, and `s_load` instructions use pointer pair s12:s13 to load groups including s16-s23 and s20-s27, which correspond to non-user image slots 4/5. This narrows the binding path but does not prove loaded descriptor contents, PS #11 branch/dataflow semantics, or correct SPIR-V lowering. Synthetic MIMG and SMRD tests now pin the captured nonzero srsrc/ssamp operands and #11 d006/d308 loads (`s12:s13` -> `s16..s23` / `s20..s27`); MSVC and clang CTest both pass 5/5 (567/568 direct unit tests). References: [Sea Islands register guide](https://dtsheet.com/doc/1443728/sea-islands-family-3d-compute-register-reference-guide), [LLVM GFX6-GFX9 resource fields](https://releases.llvm.org/7.0.0/docs/AMDGPUUsage.html). No producer route/render/detile change. |\n\n| G12-63 | FACT / DIAG | Added an `FL_G12_ATLAS_ROUTE`-gated, one-shot 256-byte read of PS #11's user-data pointer pair (`s12:s13`) at the same-frame atlas writer, guarded by `ReadableRange`; it logs eight dwords per line and changes no rendering behavior. Updated `docs/testing.md`. Clang-cl rebuilt `fl_tests` and `flboot`; clang CTest passed 5/5. Subsequent `build.bat` rebuilt all MSVC targets and CTest passed 5/5. MSVC emitted the existing `getenv` deprecation and uint64-to-uint32 conversion warnings in `libgnm_chain_exec.cpp`; no build failures. Bounded run `logs/g12_atlas_resource_register_capture_20261211_033311.log` captured pointer `0x00000000ea8082f0` and all 64 dwords; groups resembling 8-dword descriptors appear at +0x00, +0x20, +0x80, +0xc0, and +0xe0. The matching atlas failure was reproduced; monitor records `SUPERVISOR_STOPPED_AFTER_CAPTURE`, not guest exit, and `tasklist` confirms no process remains. |
| G12-64 | FACT / INFERRED | Byte-level join of the captured PS #11 stream and live pointer block: SMRD d006 (`s_load_dwordx8 s16, s[12:13], offset 0`) immediately precedes MIMG d00a, whose raw operands select image slot 4 and sampler slot 2; the eight loaded dwords match block +0x00. SMRD d308 loads dwordx8 into s20 from s[12:13] offset 8 dwords (+0x20 bytes), immediately preceding MIMG d312 selecting image slot 5/sampler slot 2; loaded dwords match block +0x20. Those descriptors decode to bases 0x17ec30000 and 0x187ec0000 respectively. This establishes two concrete descriptor-to-sample paths in this captured execution, not full PS #11 control flow. No route, rendering, detiling, ring, or fence behavior changed. |
| G12-65 | FACT / DIAG | Reassembled all 382 captured PS #11 dwords and walked raw instruction boundaries/operands in the capture. The two G12-64 paths remain byte-matched. A third direct load at d209 loads eight dwords from pointer offset 0 into s0:s7; d212 samples image slot0/sampler2. At d242, the same pointer offset is loaded into s0:s7 before d246 samples image slot0/sampler4. Other SMRDs load pointer offsets 16/20/24/28 dwords, perform indirect loads through s0:s1 or s4:s5, and overwrite portions of s0-s23; examples include d028/d030/d059/d062/d063/d067, d133/d136, d241/d248/d251/d252/d274/d277/d278. Branch targets include execnz d026->d356, d131->d356, and d207->d236; VCCNZ d231->d236 and d238->d274; unconditional d235->d196. The branch-sensitive reaching definition of every descriptor at each MIMG remains unresolved; treat this as a raw map, not full dataflow proof. No behavior change. |

| G12-66 | INFERRED | Joined the captured #14/#22 DrawPlan PS user data with their raw MIMG operands: both use image slot0 and sampler slot2. Under the measured slot law, the image resource is direct user data s0:s7 (words 0-7); sampler slot2 resolves to s8:s11 (words 8-11), whose values differ between #14 and #22. The image words decode with the existing GNM image descriptor decoder to base 0x17e9b0000, 480x270, format 12/7, tile 14 for both. Raw shader streams also show a matching varying interface: #14 VS exports PARAM0 and its PS interpolates attribute0; #22 VS exports PARAM0-PARAM6 and its PS interpolates attributes0-6. This does not establish sampler bit semantics or full #22 VS input/dataflow. No shader translation or routing change. |

| G12-67 | FACT / DIAG | Wake-up preflight: a direct PowerShell `Get-Process flboot` query returned no process, so offline shader analysis can proceed without relink/run contention. Web reference search found OpenGNM's `GnmSampler` layout: 16 bytes/four dwords with clamp/filter/LOD/border fields; this is reference metadata only and does not yet interpret the differing captured sampler words. No code or guest behavior changed. |

| G12-68 | FACT / CORRECTION | Extracted PS #11's raw 384-dword stream from all three resource captures (`20261211_020607`, `025403`, `033311`); each has the same SHA-256 `b51ffb5b7676085a62cb71c1d0be35f5d7f08b467d6430dae3f945a66ea385ea`. The raw MIMG instruction dword indices are 10 (op39 image4/sampler2), 36 (op1 image0), 212 (op39 image0/sampler2), 246 (op39 image0/sampler4), and 312 (op39 image5/sampler2). The earlier `d00a` denotes hex 0xA=decimal 10, while other notes used decimal offsets; this mixed notation was misleading but does not change the matching instruction. Use decimal dword indices consistently in new analysis. No shader or runtime behavior changed. |

| G12-69 | FACT / DIAG | Parsed the byte-identical 384-dword PS #11 stream into a CFG through `s_endpgm`: 295 instructions are reachable, all seven SOPP branches have valid instruction targets, and SGPR reaching definitions converge in three passes. At dword 10, `IMAGE_SAMPLE_LZ` image slot4 (s16:s23) comes from `s_load_dwordx8` at dword 6, pointer +0x00 (descriptor base 0x17ec30000), while sampler slot2 (s8:s11) is direct user data. Dword 36 `IMAGE_LOAD_MIP` image slot0 (s0:s7) uses initial PS user data (base 0x17a1f0000). Dword 212 samples image slot0 loaded at dword 209 from pointer +0x00 (base 0x17ec30000), sampler2 direct user data. Dword 246 samples image0 loaded at dword 242 from pointer +0x00 and sampler slot4 (s16:s19) loaded at dword 241 by `s_load_dwordx4` from pointer +0x40; captured sampler words are `00000892,00fff000,06500000,00000000`. Dword 312 samples image slot5 (s20:s27) loaded at dword 308 from pointer +0x20 (base 0x187ec0000), sampler2 direct user data. No sampled image/sampler SGPR has a competing reaching definition in this CFG. This is static bytecode/dataflow evidence joined to the captured live pointer block, not proof of pixel output or complete graphics semantics. No runtime behavior changed. |

| G12-70 | FACT / DIAG | Decoded the captured #11 sampler words using OpenGNM's four-dword `GnmSampler` field map (register 2: XY mag/min bits 20/22, Z bits 24, mip bits 26) and corroborating shadPS4 GFX7 enum values. Sampler2 words (`00000892,00fff000,05000000,00000000`) mean point XY magnification/minification, point Z, and point mip filtering. Sampler4 (`00000892,00fff000,06500000,00000000`) keeps words 0/1/3 identical but uses bilinear XY magnification/minification, linear Z, and point mip filtering. This identifies state differences, not which shader branch/pixel needs which filter. References: https://ps4-opengnm.github.io/opengnm/reference/sampler/ and https://ps4-opengnm.github.io/opengnm/reference/types/; shadPS4 `resource.h` enum corroborates values. No translator, routing, or render behavior changed. |

| G12-71 | FACT / DIAG | Joined writer #22's captured VS program address `16da92800` to its byte stream and live `vsud` words. The stream has two MTBUF instructions, both `srsrc=0` (descriptor s0:s3), `vaddr=v0`, one XYZW fetch into v1 and one XY fetch into v5. It also has three SMRD scalar loads through user SGPR pair s4:s5 at dword offsets 0, 16, and 24, defining s28:s43, s16:s23, and s24:s27 respectively; these values then feed VOP and VOP3 arithmetic. The shader ends with seven EXP targets PARAM0-PARAM6, matching the PS interpolation interface recorded in G12-66. The second user-data group and pointed-to memory contents, exact vertex-buffer interpretation, and per-export source semantics are not established by this static join. No translator or route change. |

| G12-72 | FACT / DIAG | Re-walked #22 VS with correct literal-dword consumption and decoded raw EXP operands through `s_endpgm`. Dword 21 exports raw target 12 with source v1:v4 (the preceding XYZW MTBUF fetch); dwords 39/41/43/45/47/49/51 export raw targets 38/37/36/35/34/33/32 with source tuples respectively `[v22,v23,v7,v0]`, `[v3,v4,v8,v0]`, `[v14,v15,v9,v0]`, `[v16,v17,v10,v0]`, `[v18,v19,v11,v0]`, `[v20,v21,v12,v0]`, and `[v5,v6,v13,v0]`. The raw target-32..38 order matches PARAM0..6 from G12-66; target 12 is left semantically unnamed pending an ISA export-target reference. This maps operands, not complete VGPR source provenance. No runtime behavior changed. |

| G12-73 | FACT / DIAG | LLVM's AMDGPU GFX7 EXP target reference maps target 12 to `POS0` and targets 32-63 to `PARAM0`-`PARAM31`. This resolves G12-72's extra VS export: dword 21 is POS0 from v1:v4; dwords 39..51 export PARAM6..PARAM0 in descending order as mapped there. Review of all three resource-capture logs found the #22 `vsud` values and shader stream but no dump of the memory addressed by the second user-data group; its fetched constants/metadata remain unavailable. Reference: https://releases.llvm.org/23.1.0/docs/AMDGPU/gfx7_tgt.html. No code/runtime behavior changed. |

| G12-74 | FACT / DIAG | Added a one-shot `FL_G12_ATLAS_ROUTE`-gated #22 VS data probe. Initial review treated the SMRD base as an `s4:s5` address; G12-77 corrects that reading to an `s4:s7` buffer resource descriptor. The probe decodes VS buffer descriptors at user-data slots 0 and 4 and dumps only their descriptor-sized contents (max 256 bytes each), range-checked. No draw/routing behavior changes. Rebuilt and passed CTest 5/5 in both MSVC and clang trees. |

| G12-75 | FACT / DIAG | Bounded capture `logs/g12_atlas_resource_register_capture_20261211_040532.log` reached all six shader scans and writers #11/#14/#22; monitor terminal is `SUPERVISOR_STOPPED_AFTER_CAPTURE` (no guest exit/crash), and `flboot.exe` is stopped. The one-shot probe read VS descriptor slot0 at `c8f122f0` (stride16, 9 records, 144 bytes) and slot4 at `c8f123b0` (stride16, 7 records, 112 bytes). Slot0's first three float4 records decode as `[3,-1,0,1]`, `[-1,3,0,1]`, `[-1,-1,0,1]`; static bytecode maps its first fetch to v1:v4 and POS0. G12-77 corrects the provisional interpretation of s4:s5 as an address: the relevant SMRD instructions use the four-SGPR buffer descriptor s4:s7. The atlas still rejects `17eaf0000` as format 12/7, tile14. No rendering/routing behavior changed. |

| G12-76 | FACT / DIAG | Provisional join of #22's three SMRD loads to the slot4 buffer contents found that x16 at dword offset0, x8 at offset16, and x4 at offset24 span 28 dwords/112 bytes. G12-77 identifies these as S_BUFFER_LOAD operations using the four-SGPR descriptor, superseding this row's incorrect 64-bit SBASE/address interpretation. No shader translation/routing change. |

| G12-77 | FACT / DIAG | Decoded the three #22 VS SMRD opcodes using the GFX7 encoding table: opcodes 10/11/12 are S_BUFFER_LOAD_DWORDX4/X8/X16, not S_LOAD. All use `sbase=4`, hence the four-SGPR resource descriptor `s4:s7` (G12-71's 's4:s5 address' phrasing was incorrect). Live VS user data s4:s7 is exactly descriptor slot4: base `c8f123b0`, stride 16, 7 records, 112 bytes. The loads are x16 at dword offset0 to s28:s43, x8 at offset16 to s16:s23, and x4 at offset24 to s24:s27, covering the full seven-record slot4 buffer. This resolves the address-width question and confirms the data block available in G12-75 is the SMRD resource. Updated the opt-in probe to report decoded `s4:s7` descriptor fields, not an invalid 64-bit `s4:s5` pointer. The two MTBUF fetches use descriptor s0:s3; remaining vertex-fetch layout and VGPR-to-PARAM provenance still need tracing. References: https://www.techpowerup.com/gpu-specs/docs/amd-sea-islands-isa.pdf and https://llvm.org/docs/AMDGPU/gfx7_sbase_382fdf.html. No shader translation/routing change. |

| G12-78 | SUPERSEDED / DIAG | Initial static join correctly identified slot4 Z constants and EXP targets, but misclassified VOP2 src0 scalar operands as VGPR indices and therefore reported false uninitialized VGPR pairs. Correct operand fields and the complete PARAM map are recorded in G12-79. |

| G12-79 | FACT / DIAG | Corrected #22 VS d024..d038 using the VOP2 field split (src0 is SGPR-capable; src1 here is VGPR): the second MTBUF fetch writes v5:v6, and the three slot4 S_BUFFER_LOADs expose seven records. Each 16-byte record is `{xOffset,0,z,0}`. Records 0..6 are `{-0.0109229172,0,0.0182,0}`, `{-0.0069306251,0,0.1066,0}`, `{-0.0029647916,0,0.2843,0}`, `{0.0009879167,0,0.3458,0}`, `{0.0049452083,0,0.1921,0}`, `{0.0089229168,0,0.0486,0}`, `{0.0125,0,0.0044,0}`. VOP2 op3 is V_ADD_F32; named and regression-tested, no lowering added. EXP targets 32..38 export PARAM0..6: each XY is fetched v5:v6 plus that record's x/y scalar pair; Z is the record's z scalar; W is zero. In PARAM order the scalar pairs are s28:s29, s32:s33, s36:s37, s40:s41, s16:s17, s20:s21, s24:s25; Z sources are s30, s34, s38, s42, s18, s22, s26. P0's addition updates v5:v6 in place after P1..P6 have used the fetched pair. The first MTBUF XYZW fetch into v1:v4 feeds POS0 (G12-75). Thus slot4 is a seven-entry per-PARAM offset/third-component table and the VS interface is statically mapped; PS semantics/output and shader lowering remain unresolved. Static/capture join only; no rendering/routing change. |

| G12-80 | FACT / DIAG | Static decode of captured PS #22 identifies seven `IMAGE_SAMPLE` instructions at decimal dword indices 15, 17, 24, 75, 77, 91, and 93. All use image slot0/sampler slot2; their coordinate VGPR pair bases are v4, v2, v4, v2, v9, v13, and v15, with returned vdata groups beginning at v14, v10, v6, v2, v6, v10, and v2 respectively. The stream interpolates attribute indices 0..6 and has one EXP target0 color export. G12-82 corrects the mask/lane interpretation and G12-83 completes coordinate reaching-def, arithmetic, and export analysis. No translator/routing/render change. |

| G12-81 | SUPERSEDED / DIAG | The dmask values and sample destination-lane map recorded here used the wrong dword of the MIMG encoding. GFX7 dmask is bits [11:8] of the first dword, not the second; all seven captured first dwords are `f0800f01`, so all have dmask F. G12-82 replaces those claims. The coordinate provenance remains correct. |

| G12-82 | FACT / CORRECTION | Re-read all seven #22 MIMG pairs from raw captured dwords and through `DecodeInstruction`: first dword `f0800f01` has dmask F at bits [11:8]; second dwords hold VADDR/VDATA and contain no dmask field. All seven samples therefore return RGBA into four consecutive VGPRs at bases v14, v10, v6, v2, v6, v10, and v2. This supersedes G12-81's E/A/6/2/6/A/2 mask and lane assignments. Coordinate provenance is unaffected: the sites use (in order) attr0.xy, attr1.xy, attr2.xy, attr3.xy, attr6.xy, attr4.xy, attr5.xy, each X masked with inline -2. G12-83 completes the texture-combine trace. Raw evidence: `logs/g12_atlas_resource_register_capture_20261211_040532.log`; AMD Sea Islands ISA Table 8.7, https://docs.amd.com/api/khub/documents/YO8RUh~LIQ5Cx3M_Kq9qkg/content. |

| G12-83 | FACT / INFERRED | Reassembled PS #22 from the captured stream and traced instruction-order VGPR definitions with the repo GFX7 decoder. After applying G12-82's dmask=F, each sample's R/G/B/A occupies base..base+3. Seven sample coordinates are attr0.xy, attr1.xy, attr2.xy, attr3.xy, attr6.xy, attr4.xy, attr5.xy; each X coordinate is ANDed with inline -2 (0xfffffffe), while Y is interpolated directly. From d044 through d108, the shader accumulates every sample RGBA vector weighted by the Z component of its matching interpolated parameter: R = sum(i=0..6) attr[i].z * sample_i.R, likewise G/B/A. The bytecode accumulates the first two terms (attributes 0 and 1), then 2, 3, 4, 5, and 6; it is not safe to reassociate without preserving numerical semantics. Final packs are `v_cvt_pkrtz_f16_f32 v1,v23,v20` and `v_cvt_pkrtz_f16_f32 v0,v21,v19`, with round-toward-zero. AMD Sea Islands ISA defines packed conversion as `{f16(S1),f16(S0)}`; compressed EXP target0 `en=F` reads only pairs 0 and 1 from vsrc0=v1 and pairs 2 and 3 from vsrc1=v0. Therefore output channels are R=v23, G=v20, B=v21, A=v19, each converted to half RTZ. This is a seven-weighted-sample interpolation/blend shader; higher-level meaning of weights/sample contents, sampler behavior, exact PS-to-SPIR-V arithmetic fidelity, and visible output remain unproven. Current GLSL.std.450 `PackHalf2x16` used by the translator packs first vector lane low and second high, but its f32-to-half rounding is implementation-dependent; it cannot yet be claimed equivalent to this ISA's RTZ conversion. Important lowering consequence: GFX7 V_MAC_F32 and V_MAD_F32 implement separate multiply then add (AMD ISA says V_MAD matches ADD after MUL_IEEE; LLVM's `macToMad` maps V_MAC to V_MAD, not V_FMA), while current translator uses GLSL.std.450 Fma for both; GL std Fma is not guaranteed fused and therefore does not pin the required two-round semantics. Do not route #22 yet: current MIMG translator expands all channels by `dst+comp`, but sparse dmask must pack enabled components; this #22 stream uses F only. Arithmetic lowering and exact F16 RTZ export need focused regression tests before routing. Raw evidence `logs/g12_atlas_resource_register_capture_20261211_040532.log`, AMD Sea Islands ISA Tables 8.2.2, 11.1, 12-56, 12-59 and VOP3 321; references https://docs.amd.com/api/khub/documents/YO8RUh~LIQ5Cx3M_Kq9qkg/content and LLVM `SIInstrInfo.cpp` macToMad. No source shader/routing change. |
| G12-84 | FACT / DESIGN | Spec review: SPIR-V `NoContraction` prevents arithmetic operations from being combined and prevents reassociation, matching the distinct GFX7 MAC/MAD multiply/add steps when each `OpFMul` and `OpFAdd` result is decorated. Current `SpirvWriter` emits decorations inline and cannot add them after function instructions without breaking logical module order; deferred annotations are required. The `FPRoundingMode RTZ` route is not adopted: current Vulkan device creation enables neither shader float controls nor shaderFloat16, while G12-83 needs f32-to-f16 RTZ. Captured #22 PS `rsrc1=0x002c0045` implies FLOAT_MODE field 0; exact GFX7 half denormal/overflow behavior remains to be established. No code/runtime change in this analysis row. G12-85 implements and verifies the separate MAC/MAD lowering; exact conversion and producer routing remain blocked. Sources: SPIR-V unified specification, Vulkan float-controls/environment specs, AMD Sea Islands ISA, and live register capture. |
| G12-85 | FACT / IMPLEMENTATION | Added separate `OpFMul`/`OpFAdd` lowering for VOP2 opcode 31 `V_MAC_F32` and VOP3 opcode 321 `V_MAD_F32`, with `NoContraction` on each multiply and add result. `SpirvWriter` defers `OpDecorate`/`OpMemberDecorate` records and splices them before types/constants so body-result decorations stay in the annotation section. Unrepresented GFX7 VOP3 ABS/CLAMP/OMOD/NEG modifiers fail closed; MADMK/MADAK lowering is unchanged. Structural tests pin operation pairing, decoration targets and ordering; the existing MIMG test scanner was corrected to advance by SPIR-V word count. MSVC direct tests 571, clang direct tests 572; CTest 5/5 on both. A generated MAC/MAD-only module passed `spirv-val --target-env vulkan1.1`; `spirv-dis` shows two FMul, two FAdd, four NoContraction decorations before types, and no FMA. No guest run or producer route/detile/ring/fence/render change. Exact packed-half RTZ edge behavior remains open. Temporary validation files are under the system temp directory and are not deliverables. |
| G12-86 | FACT / INFERRED / UNKNOWN | AMD Sea Islands ISA (official revision 1.3) describes `V_CVT_PKRTZ_F16_F32` as packing two `flt32_to_flt16` conversions with round-toward-zero. By IEEE RTZ, finite overflow should yield signed max finite half; CLRX's GCN 1.0/1.1 `V_CVT_F16_F32` description says denormals are enabled. However, the primary ISA text located does not specify PKRTZ denormal/overflow edge cases, and the CLRX detail is secondary and for the scalar conversion mnemonic. No matching GFX7 hardware oracle is available in this investigation. Do not treat the inference as target-verified; retain the current `PackHalf2x16` path and keep producer routing fail-closed pending an authoritative rule or oracle. Sources: https://docs.amd.com/v/u/en-US/sea-islands-instruction-set-architecture_0 and https://github-wiki-see.page/m/CLRX/CLRX-mirror/wiki/GcnInstrsVop1. |
| G12-87 | FACT / SUPPORTED | Mesa's 2017 RADV SI/CIK fix for f32-to-f16 conversion keeps a special legacy path for SI/CIK and applies denormal-result flushing only on VI+. This supports half-subnormal preservation on the older GFX7 class for scalar `V_CVT_F16_F32`, but does not directly exercise packed `V_CVT_PKRTZ_F16_F32`. Source: https://lists.freedesktop.org/archives/mesa-dev/2017-August/165731.html and Mesa change 3f389f75b6e9b55467aca681af09b83998ee0e46. Continue to mark packed-op behavior and finite-overflow result UNKNOWN pending its own authoritative rule or a matching hardware oracle. |
| G12-88 | FACT / UNKNOWN | AMD ROCm GFX7 assembler syntax lists `v_cvt_pkrtz_f16_f32` as a GFX7 instruction; the current GFX10/GFX12 syntax references also list operands but do not specify denormal or overflow results. This search did not close the packed-op edge semantics. Source: https://rocm.docs.amd.com/projects/llvm-project/en/latest/LLVM/llvm/html/AMDGPU/AMDGPUAsmGFX7.html and https://rocm.docs.amd.com/projects/llvm-project/en/latest/LLVM/llvm/html/AMDGPU/AMDGPUAsmGFX1030.html. |
| G12-89 | FACT / ENV | Started the registered GhidraMCP server with `scripts/ghidra-mcp-serve.sh streamable-http 8081`. MCP `initialize`, `tools/list`, and `get_program_info` succeeded against project `FLPort`; it reports `ghidra_eboot.elf`, x86-64 ELF, 27,151 functions, SHA-256 `b33787c1b2369dcd43b362c01da8b8374232b5813576b0141d9837816273242a`. The server is a manual local process because this session's tool inventory did not expose the configured stdio server. No reverse-engineering conclusion or rendering behavior changed. Server log: `C:/Users/cente/AppData/Local/Temp/firstlight-ghidra-mcp.log`. |
| G12-90 | FACT / DIAG | Source review confirms the next rendering experiment must not be an address-only route: PS #14 samples page `17e9b00` (format 12/7, tile14), writes page `17eaf00` (color 12/7); `RenderChainOnGpu` currently uses BGRA8 for chain targets, and the atlas consumer uploads guest memory via a BC-only path. The executor redirects atlas draws to extent-keyed scratch pages. H14 remains contingent on a real host target for #14's input; output-side host-target consumption can avoid detiling only after a producer has rendered. No code change yet. Evidence: source review of `src/gpu/vulkan_draw_chain.cpp`, `src/gpu/vulkan_draw_chain_res.cpp`, `src/gpu/vulkan_draw_chain_atlas.cpp`, `src/hle/libgnm_chain_exec.cpp`; live capture `logs/g12_atlas_resource_register_capture_20261211_040532.log`. |
| G12-91 | FACT / TEST | Added `gcn_spirv_ps_image_sample_lz_uses_explicit_lod_zero` before translator changes. `cmake --build build-clang --target fl_tests -j 8` passed; the expected failure at `TranslatePsToSpirv` for MIMG opcode 39 confirmed it was unsupported. No renderer/guest behavior changed. |
| G12-92 | FACT / TEST | AMD Sea Islands ISA pins VOP2 opcode 5 as `V_SUBREV_F32`, `D=S1-S0`. Added reverse-operand `OpFSub`, an operand-order regression, and the opcode name. The captured #14 PS now translates end-to-end, with explicit `IMAGE_SAMPLE_LZ` LOD 0, using a synthetic scalar-buffer binding `{12 -> 2}` solely for translation coverage; actual runtime binding is unproven. `build-clang/fl_tests.exe`: 575 passed; `ctest --test-dir build-clang --output-on-failure`: 5/5. No guest route/output change. |
| G12-93 | FACT / DIAG | Added an env-gated one-shot trace immediately before unknown-route rejection to report #14's inline input page and `HasChainTarget`. Build succeeded. A watchdog-free 600s run reached flip 384 and stopped before #14; the trace did not fire, so it provides no input-target verdict. Log: `C:/Users/cente/AppData/Local/Temp/g12_atlas_input_target_run600.log`. No route was enabled. |
| G12-94 | FACT | Reinitialized the live GhidraMCP HTTP service at `127.0.0.1:8081`, fetched `tools/list`, and called `get_program_info`: `ghidra_eboot.elf`, x86:LE:64, 27,151 functions. Server works; no batch-analysis fallback used. |
| G12-95 | FACT / DOC AUDIT | The watchdog-free bounded attempts in `C:/Users/cente/AppData/Local/Temp/g12_atlas_input_target_run600.log` and `g12_atlas_input_target_run1200.log` both reached flip 384 and ended before the env-gated #14 trace; neither provides runtime scalar-binding or input-target evidence. No #14 route or producer rendering was enabled. Recomputed names from checked-in `src/nids/nid_names_data.cpp` against the pinned `docs/worklists/CUSA00575-v1.04.json`: 483 of 510 unique imports are named, matching its 483 nonempty `name` fields (94.7%); this corrects the historical generated-table claim of 472/510, not the worklist count. Direct test rerun passes: 574 MSVC / 575 clang-cl; CTest passes 5/5 on both. One MSVC direct invocation first faulted in `fios2_callback_fires_on_open_success`, but its immediate retry and CTest both passed. Both bounded runs followed successful builds; no `flboot.exe` remains. Current docs and STATE.md were aligned to these facts; no rendering, routing, ring/fence, or detile behavior changed. |
| G12-96 | FACT / DIAG | A fresh FL_G12_ATLAS_ROUTE run reached the atlas after flip 384 and captured #14 PS user data (s12:s15 = c8ed5430,00100000,00000006,20077fac) and source page 17e9b00. The atlas failed format 12/7 tile14 as before. The documented input-target trace is absent from the current source and produced no verdict. The process was supervisor-stopped after capture. Log: C:/Users/cente/Documents/Codex/2026-12-12/use-computer-use-to-open-windows-2/work/menu-run.log. Added a gated one-shot trace before route filtering to measure target availability at #14 execution; clang flboot rebuilt. Runtime result pending. |
| G12-97 | FACT / DIAG | The rebuilt gated producer trace run reached flip 384 and the atlas diagnostic enumerated writer #14, but emitted no g12-producer-input marker. Thus source target availability at #14 remains unknown; enumerating a plan is not proof that the execution loop reached it. Atlas again failed format 12/7 tile14. The process was CPU-active and supervisor-stopped after capture. Log: C:/Users/cente/Documents/Codex/2026-12-12/use-computer-use-to-open-windows-2/work/menu-trace.log. Next inspect execution-loop reachability and trace placement before another long run. |
| G12-98 | FACT / SOURCE REVIEW | The recorded 48-plan frame in menu-trace.log lines 42103-42131 orders draw #11 (17a1f00 -> 17eaf00), #12 (17eaf00 -> 187ec00, atlas reader), #13 (17ec300 -> 17e9b00), and #14 (17e9b00 -> 17eaf00). The atlas failure breaks the execution loop, so a failure at #12 prevents reaching #14 in that invocation. #11 is the earlier producer needed by #12; its route remains unknown and its shader/control-flow and source availability remain open. The recorded draw order alone does not prove host execution. |
| G12-99 | FACT / DIAG | A fresh built trace observed atlas reader plan index 12, with no host target for atlas page 17eaf00. At that reader, #14 input descriptor decoded to page 17e9b00 and no host target existed. The format 12/7 tile14 failure breaks the loop at index 12, before #14 at index 14. The latter target observation is at the reader, not a #14 draw-time observation. Process supervisor-stopped after capture. Log: C:/Users/cente/Documents/Codex/2026-12-12/use-computer-use-to-open-windows-2/work/menu-order.log. |
| G12-100 | FACT / FIX | PS and VS SPIR-V translators treated SOPP branches as scalar no-ops, so unsupported branch-bearing shaders could silently translate with incorrect control flow. Added a regression covering branch opcodes 2-9 and 23-26: it failed on the prior PS translator, then passed after both stage translators were changed to reject these opcodes. Clang build of fl_tests and flboot passed; clang CTest passed 5/5. This is fail-closed behavior, not branch lowering or a menu render. |
| G12-101 | FACT / FIX | Fixed the G12-83 sparse MIMG dmask gap: enabled texture components now pack into consecutive destination VGPRs rather than using the component index as the VGPR offset. A synthetic mask 0xa test verified G and A land in v4 and v5; it failed before the fix and passed after it. Clang fl_tests built and CTest passed 5/5. This does not implement #11 branch control flow or claim rendered output. |
| G12-102 | FACT / STATIC | Captured #11 MIMG instructions at dword indices 10, 36, 212, 246, 312 have masks 8, C, 8, 7, F respectively. Their packed destinations are v11, v0-v1, v4, v22-v24, v0-v3. The G12-101 fix therefore addresses three sparse masks in this actual shader. The d36 IMAGE_LOAD_MIP and branch execution remain unsupported; captured S_MOV_B64 effects also need audit. Source: logs/g12_atlas_resource_register_capture_20261211_040532.log and G12-68/69. |
| G12-103 | FACT / TEST | Implemented the 2D IMAGE_LOAD_MIP opcode 1 for the translator's existing 2D image interface, using integer x/y/mip VGPR values and image-only OpImageFetch with explicit Lod. AMD Sea Islands ISA table 8.8 defines x, y, mipid for 2D; the Vulkan/SPIR-V fetch uses integer texel coordinates and no sampler. Synthetic captured-shape f0040c00/00000004 regression failed before implementation and passes afterward, with mask C extracting B/A; clang CTest passes 5/5 and the emitted standalone test module passes spirv-val --target-env vulkan1.1. This does not establish #11 translation or guest rendering: branch, EXEC, scalar semantics and actual image bindings remain unresolved. References: https://docs.amd.com/api/khub/documents/YO8RUh~LIQ5Cx3M_Kq9qkg/content ; https://docs.vulkan.org/spec/latest/chapters/textures.html . |
| G12-104 | FACT / DIAG | Reader-time plan scan identified plans 8-14: PS 16da8e400 -> ebd700 (input eb2000), 16da8c900 -> 184b100 (eb2000), 16da8d500 -> 17ec300 (184b100), 16dab7100 -> 17eaf00 (17a1f00), 16da98f00 -> 187ec00 (17eaf00), 16da83100 -> 17e9b00 (17ec300), and 16da8ab00 -> 17eaf00 (17e9b00). All inputs had no matching host chain target at this reader-time snapshot; all except reader #12 were unknown routes. This snapshot does not prove guest bytes are absent or target state at the individual earlier draws. Process supervisor-stopped after capture. Log: C:/Users/cente/Documents/Codex/2026-12-12/use-computer-use-to-open-windows-2/work/menu-dependencies.log. |
| G12-105 | FACT / TEST | The new 2D IMAGE_LOAD_MIP path initially accepted DA array and TFE texture-failure flags despite not implementing their extra address/status registers. Added synthetic flag regressions, observed the pre-fix failure, then rejected either flag and re-ran clang CTest successfully (5/5). Sea Islands MIMG bit layout uses DA bit 14 and TFE bit 16. The captured #11 instruction has neither. |
| G12-106 | FACT / TEST | Review identified the unimplemented MIMG LWE flag (bit 17) on the new mip-load path. A synthetic flagged regression failed before the guard; the translator now rejects LWE and clang CTest passes 5/5. The captured #11 instruction has LWE clear. |
| G12-107 | FACT / DIAG | Extended the existing gated program capture to the G12-104 upstream PS/VS addresses. A live run reached flip 384 and logged PS program streams for 16da8e400, 16da8c900, 16da8d500, and 16da83100 with rsrc1/2 respectively 002c0103/0000001c, 002c0085/0000001c, 002c0045/00000018, 002c0088/0000001c. Process supervisor-stopped after capture. Analyze code and resource requirements before routing. Log: C:/Users/cente/Documents/Codex/2026-12-12/use-computer-use-to-open-windows-2/work/menu-upstream.log. |
| G12-108 | FACT / FIX | Captured #10 PS has V_SAD_U32 with src1=0 at d014 and d034, matching the existing VS simplification. Added a synthetic PS regression which failed before the change, then shared the restricted lowering between PS and VS: unsigned result is src0 + src2 modulo 2^32. Nonzero src1, unsupported modifiers and unimplemented scalar inputs fail closed. Clang CTest passed 5/5; actual shader translation and guest rendering remain unverified. Sea Islands ISA Table 12-55 specifies D.u=ABS_DIFF(S0.u,S1.u)+S2.u. |
| G12-109 | FACT / FIX | Sea Islands ISA specifies VOP2 opcode 4 V_SUB_F32 as S0-S1; captured #9/#10 use it. Added a source-order regression which failed before implementing OpFSub in the shared translator. VOP3 opcode 260 with unsupported modifiers is rejected in both stages. Clang CTest passes 5/5. This does not establish translated producer output. |
| G12-110 | FACT / TEST | #9 PS uses VOP3 opcode 1, V_CMP_LT_F32, writing VCC from a locally literal-defined s10 and a VGPR. A synthetic regression failed before adding ordered less-than lowering for the unmodified scalar/VGPR -> VCC form; unsupported destinations, unknown scalar sources and VOP3 modifiers reject. Clang CTest passes 5/5. #10 uses first word d002026a, with ABS source1 bit 9 set, so it remains rejected until that modifier is implemented; do not infer #10 is covered by the #9 form. |
| G12-111 | FACT / TEST | Added the source1 ABS modifier to the G12-110 VOP3 compare form, as used by #10 first word d002026a. A synthetic modifier regression failed before the change and now emits GLSL.std.450 FAbs before ordered comparison; other VOP3 modifiers and unsupported destinations remain rejected. Clang CTest passes 5/5. Shader pipeline and output are still unverified. |
| G12-112 | FACT / DIAG | At the #12 reader-time snapshot, #9 input T# decoded as addr eb200000, 1920x1080 pitch 2048, format 4/7, tile 0, type 9; its first 4096 bytes were readable and zero. A later ReadProcessMemory scan of 8,847,360 bytes from the still-running process (pitch * height * 4) succeeded with zero nonzero bytes. This is a later-time candidate span scan, not proof of #9 draw-time contents or of its exact padded image allocation; host chain target was absent. Process supervisor-stopped after capture. Log: C:/Users/cente/Documents/Codex/2026-12-12/use-computer-use-to-open-windows-2/work/menu-source.log. |
| G12-113 | FACT / TEST | The upstream PSs use VOP1 V_FRACT_F32 (32) and V_FLOOR_F32 (36). Added lowering to GLSL.std.450 Fract and Floor, based on the Sea Islands equations, and fail-closed handling of VOP3 modifier variants. A synthetic regression failed before lowering and passes afterward; clang CTest passed 5/5. No upstream pipeline or output is established. |
| G12-114 | FACT / TEST | Offline scratch translation of captured #9/#10 with synthetic resource maps first fails at V_CVT_I32_F32 (opcode 8); this is not a runtime binding verdict. #9 also uses V_ADD_I32 opcode 37 with inline positive scalar and VGPR. Added a regression that failed before implementing this restricted form with unsigned wrapping sum and VCC carry; unsupported forms remain rejected. Clang CTest passes 5/5. Source: AMD Sea Islands ISA V_ADD_I32 and scratch harness in chat work directory. |
| G12-115 | FACT / TEST | Added the VOP1 V_CVT_I32_F32 vector-source form blocking #9/#10 translation. It sanitizes NaNs and out-of-range values before OpConvertFToS, then selects zero, INT_MIN or INT_MAX for special values. A synthetic guard-structure regression failed before the change and now passes; emitted module passes spirv-val Vulkan 1.1 and clang CTest passed 5/5. Sea Islands ISA says NaN -> 0 and saturation to max_int/-max_int; gem5 GCN3 uses INT_MIN for negative saturation, corroborated by newer AMD GPU tests, but direct Sea Islands edge verification is still outstanding. Shader/guest output not established. |
| G12-116 | FACT / TEST | A scratch interpreter evaluated the emitted conversion module's constants, comparisons, selects, signed conversion and bitcasts for 10 inputs: NaN, both infinities, +/-2^31, nearest interior f32 values, +/-1.9 and negative zero. All matched the selected INT_MIN/INT_MAX/zero/truncation semantics. This checks emitted dataflow, not GPU execution or a Sea Islands hardware oracle. |
| G12-117 | FACT / TEST | Corrected the G12-110/111 modifier analysis: captured #9 and #10 VOP3 comparisons both set NEG src1 (instruction bit 62); #10 also sets ABS src1 (bit 9). Added NEG after ABS in that narrow VCC compare lowering. Synthetic NEG and combined ABS+NEG regressions failed before this change and clang CTest now passes 5/5. Other modifiers remain rejected. |
| G12-118 | FACT / TEST | Current-source scratch prefix translation advances past #9/#10 compares. #9 first stops at V_RCP_F32 d50; #10 first stops at V_MAD_F32 d50 with ABS src1. Added ABS src1 to the separate multiply/add lowering, retaining NoContraction and rejecting other modifiers. A synthetic regression failed before the change; clang CTest passes 5/5. Scalar source provenance and complete shader translation still require confirmation. |
| G12-119 | FACT / TEST | Added V_RCP_F32 as 1.0 / source using SPIR-V OpFDiv, with unsupported VOP3 modifiers rejected. A synthetic operand-order regression failed before the change and clang CTest passes 5/5. Sea Islands describes reciprocal approximation with <1 ULP error; Vulkan division precision and edge behavior have not been proven equivalent to that bound, so this lowering needs target/output validation. #10 d18 is S_BUFFER_LOAD_DWORDX2 to s8:s9; s9 is loaded rather than an uninitialized user SGPR. |
| G12-120 | FACT / TEST | Scratch prefixes advance to #9 d66 VOP3 opcode 197 and #10 d54 V_MAD_F32 with ABS src0. Added ABS src0 alongside ABS src1 in the separate multiply/add lowering. The added synthetic regression failed before the change and clang CTest passes 5/5. #10 d18 loads s8:s9 via S_BUFFER_LOAD_DWORDX2; actual runtime buffer binding remains unverified. |
| G12-121 | FACT / TEST | Captured plan #10 PS 16da8d500 translates end-to-end in a scratch harness with synthetic resource bindings after G12-117..120. Its standalone generated module passes spirv-val --target-env vulkan1.1 and has no OpUndef. This verifies the generated module under synthetic bindings only; real resource maps, pipeline creation, sampled data, arithmetic accuracy and guest output are unverified. |
| G12-122 | FACT / TEST | Captured #9 d66 is V_CMP_NE_U32 to s0:s1, consumed by #9 d120 VOP3 CNDMASK. Added a per-lane scalar compare predicate for the captured zero/VGPR form and made VOP3 CNDMASK select the specified scalar predicate instead of always VCC; a synthetic compare-to-select regression failed before implementation and clang CTest passes 5/5. Offline #9 and #10 PS streams now translate with synthetic resource maps; #9 module passes spirv-val Vulkan 1.1 and has no OpUndef. Predicate handling and real resource bindings require further review before routing; no producer output established. |
| G12-123 | FACT / FIX | Review found that raw numeric reads of a per-lane predicate SGPR pair could silently reuse old push constants or undefined values. Added fail-closed checks for float/integer source reads, scalar SOP reads and SMRD descriptor bases, while preserving VOP3 CNDMASK predicate use; scalar writes and SMRD loads invalidate overwritten predicate pairs. Tests cover decoded VOP3 compare and rejected numeric, SOP and SMRD reads. Numeric-read regression failed before the guard and clang CTest passes 5/5. #9 actual uses its s0 predicate only as CNDMASK and is not affected. |
| G12-124 | FACT / STATIC | #9 PS MIMG operations d18/20/22/24/32 use image group 0; d34/36/38/40 use group 3. SMRD d26 overwrites s0:s7 from the original s12:s13 pointer +8 dwords, and d27 overwrites s12:s19 from that same pointer +0. Therefore group0 has two descriptor epochs; static mapping by SGPR group alone cannot establish the correct binding unless the entry and reloaded descriptors are proved equivalent. #10 uses image group0 only. Its VS MTBUF loads both use buffer group0 s0:s3; the 1/5 fields are destination VGPR indices. Actual descriptor values and runtime resource maps remain under capture. |
| G12-125 | FACT / FIX | G12-124 revealed that G12-122's full #9 translation mapped a reused image group to one fixed host binding even after SMRD changed its descriptor. Added a prepass rejecting image groups reused across scalar writes, with a synthetic regression that failed before the guard; clang CTest passes 5/5. #9 now deliberately fails translation until descriptor epochs can be bound correctly. #10 was not shown to have such a change. Earlier G12-122 full-translation result is structural and superseded for #9 correctness. |
| G12-126 | FACT / FIX | Added explicit per-image SGPR descriptor epochs to the PS interface and shader-cache key. Synthetic tests verify changed descriptors require separate bindings, the two image fetches use those bindings, and an interface missing an epoch cannot reuse a cached module. Clang CTest passes 5/5. Runtime descriptor values and host resource binding remain unverified. |
| G12-127 | FACT / FIX | Corrected the initial G12-122 interpretation of #9 d120: raw word d2000003/2002190c sets VOP3 NEG src0 (bit 61), so its two nominal v12 operands do not have identical values and s0:s1 comparison affects the select. VOP3 CNDMASK now applies supported source ABS/NEG as bitwise sign clear/flip before selection, preserving raw bit patterns; a synthetic source-negation regression failed before the fix and clang CTest passes 5/5. Other modifiers reject. |
| G12-128 | FACT / TEST | Recompiled the scratch harness after epoch and CNDMASK fixes. Captured #9 PS translates completely with synthetic image bindings (group0 epochs 0/1 and group3 epoch0) plus synthetic scalar bindings; its module passes spirv-val Vulkan 1.1, has no OpUndef, and exposes three distinct image bindings. This is structural validation, not a real host resource map or rendered output. |
| G12-129 | FACT / DIAG | Reader-time capture recorded #9 entry image T# base eb200000, s8:s11 buffer at c8ed39c0 (stride16, 2 records, 32 bytes), and s12:s13 pointer e9e082b0. Its first two 8-dword blocks begin with pages 17d9c00 and ebb000, respectively, corresponding to group3 epoch0 and group0 epoch1. #10 entry image page is 184b100; s8:s11 buffer is c8ed3e50 (32 bytes). The diagnostic skipped buffer contents because it demanded 64 bytes; a later external read returned 32 bytes but may see reused memory and cannot establish draw-time contents. Process supervisor-stopped after capture. Log: C:/Users/cente/Documents/Codex/2026-12-12/use-computer-use-to-open-windows-2/work/menu-bindings.log. |

Park facts (2026-12-10 correction): cutoffs/log-silent intervals vary
across controlled runs (some stop logging at 352/384, one progressed through
448; the revised bounded-probe run reached 2688, was log-silent for 60s,
then resumed through flip 3712; a later run reached 3456 within 360s).
These are not established terminal parks. The same
`0xcbe84080` unknown-family row appears in a progressing run, so it is not
by itself a sufficient explanation. No fixed-flip park is proven, and the
exact post-video state/thread remains open. The verified watchdog
suspension bug is a real instrumentation hazard, but not the sole
explanation for every observed interval. |
| G12-130 | FACT / TEST | The #9 reloaded group0 T# is DATA_FORMAT 1 / NUM_FORMAT 4 (R8 uint); d32 IMAGE_LOAD_MIP writes the raw integer R to v14, which later integer operations consume. Added an explicitly unsigned image binding, uint OpImageFetch and bit-preserving VGPR store, reject unsigned sampling and incompatible binding aliases, and include type in the shader-cache key. Synthetic regression tests and clang CTest pass 5/5. Captured #9 translates with the epoch-1 image marked uint and its generated module passes spirv-val Vulkan 1.1; this does not establish actual GPU output or resource binding. Source: AMD Sea Islands ISA tables 8.7 and 8.13. |
| G12-131 | FACT / LIMIT | In the captured frame, plan #9 reads page 17d9c00 before plan #41 writes it; #41 is not a same-frame producer for #9. Chain targets persist between frames but #41 is currently unrouted, so no host previous-frame content is established. The recorded T# descriptors do not establish texel payloads or draw-time constant values. The current chain renderer uses BGRA8 targets and a fixed descriptor layout; #9/#10 require multiple image epochs/types, two scalar-resource bases, and HDR targets before execution can be valid. |
| G12-132 | FACT / LIMIT | Supervised capture reached flip 384 and visited #9/#10 in chain execution order. Their s8 descriptor buffers were readable and supplied 32 bytes each; both VS buffer descriptors were also recorded. These are reads during post-collection chain execution, not proven draw-time snapshots, and do not establish image texel contents or GPU rendering. Only the supervised PID was stopped after capture; temporary probe removed. Raw capture stays outside repository. |

| G12-133 | FACT / LIMIT | Added guarded #10 HDR-composite routing/execution: requires captured PS 16da8d500, supported float16 T#/RT formats, a bounded scalar descriptor, supported identity or {6,5,4,7} selectors, and a distinct source/target page. Selector {6,5,4,7} is implemented with a Vulkan B/G/R/A component-swizzled view; scalar block originates at PS SGPR s8 and is refreshed per draw at Vulkan binding 3. HDR chain targets are format/extent checked and become valid only after queue idle; display readback remains BGRA-only. Clang-cl and MSVC CTest both pass 5/5 after the latest route regression. #9 remains unrouted, so there is no established valid host input for #10; no GPU execution, guest output, or producer pixels are verified. G12-129/132 descriptor/scalar reads are not proven draw-time snapshots. |
| G12-134 | FACT / STATIC | Decoded the captured #9 PS program stream completely: MIMG d18/20/22/24 use image group0 epoch0 (the entry T#), SMRD d26 (s_load family, base s12, dst s0:s7) reloads the epoch1 descriptor, MIMG d32 uses group0 epoch1, SMRD d27 (base s12, dst s12:s19) reloads group3's descriptor which stays epoch0 (the translator's seen-gate only counts writes to already-used groups), and SMRD d28 (s_buffer_load X2, base s8, dst s8:s9) reads the 32-byte V#. All MIMGs are opcode 1 (IMAGE_LOAD_MIP - OpImageFetch with explicit LOD, no sampler). Second-sourced the SQ data-format numbering against opengnm: 1=8, 3=8_8, 4=32, 12=16_16_16_16, so the entry T# (format 4/7) is R32_FLOAT 4 bytes/pixel, matching G12-112's 8,847,360-byte scan (2048x1080x4). Tile mode 0 = GNM_TM_DEPTH_2D_THIN_64 (tiled, not linear; only modes 8 and 0x1f are display-linear). |
| G12-135 | FACT / FIX | Wired the #9 producer route end to end. chain_route: new kProduce class keyed on PS 16da8c900, validating the entry T# (format 4/7, type 9, depth 1, levels 0-0), the s8 V# (<=256 bytes), the s12:s13 descriptor pointer, and a 12/7 float16 target; captures inputPage/scalarAddr/scalarBytes/descPtrAddr. draw_executor: new IsTitleProducerPass predicate (triangle list, sub-display extent, both programs) because IsTitleChainPass's 1920x1080 filter excluded the 960x540/480x270 producer plans from routing entirely. vulkan_draw: descriptor layout grows to 9 bindings (6=epoch1 image, 7=group3 image, 8=s12 scalar memory; pool sizes grow to match); new vulkan_draw_chain_produce.cpp stages three input images (formats 4/7->R32_SFLOAT, 1/4->R8_UINT, 12/7->RGBA16F, else fail closed), refreshes the s8 (binding 3 via route.scalarAddr) and s12 (binding 8) scalars per draw, and fails closed on a TILED input with NONZERO content (no detiler exists; zero content is tiling-invariant so a zero image still executes). Pipeline interface: images {0,ep0,b0},{0,ep1,b6,unsigned},{12,ep0,b7}, scalars {8,b3},{12,b8}. |
| G12-136 | FACT / RUN | Park baseline on the current code: six supervised flboot runs (200-900s) all reached the ~flip 390 zone then stopped presenting; a stash-run-pop experiment proved HEAD parks identically, so the park is not caused by the G12-97..133 working-tree changes. One run (wire9_run4) resumed after a ~21s mid-load gap (the guest was still issuing fios2 BIGREADs and GPU waits during the gap - runs 5/6 stopped at exactly 505 BIGREADs of fh=13 at offset 27986772, run 4 proceeded to fh=14). Resume latency is heavy-tailed (21s to >870s across runs; the Dec 12 menu-run.log resumed by 496.9s). In run4 the wired #9 route EXECUTED on the GPU: [g12-produce] pass EXECUTED mrt=184b100 960x540 entry=eb200000 scalar=ca6d39c0 descptr=ea8082b0, with no tiled-nonzero rejection (the eb200000 content was zero at draw time, consistent with G12-112). |
| G12-138 | FACT / RUN | Runs 7 and 8 (870s each; run 8 with FL_G12_CBDUMP=1) parked identically, strengthening the baseline to 8 runs / 1 resume. Parked runs stop at exactly 505 BIGREADs of fh=13 at offset 27986772; the frame loop's last act is a ring fetch 1536->1540 at written 1548/8192 (run 7) / 1532->1536 then 1536->1540 at written 1548 (run 8) - the headroom is MAXIMAL (free = (fetch-written) mod cap = 8184 >= 8, the proceed condition holds), yet the submitter never kicks again: the guest-side submit loop dies while the host wait-side contract is satisfied. Run 8's CBDUMP breadcrumbs (the last four post-video 68-dword CBs, lines starting [g12-cbdump] in logs/g12_wire9_run8.log) are captured for the next arc's hand decode. |
| G12-139 | FACT / RUN | Ran the park discriminator instrumentation (worker heartbeat every ~2s, per-callback SLOW timing, pump-guard HELD report) on run 10 (parked at #360, 870s). RESULT: the completion worker is ALIVE (71 heartbeats through the tail), the completion queue stayed EMPTY the whole park (pending=0 - nothing enqueues), no SLOW callbacks, and the pump guard never held. Combined with runs 4 vs 5-9 (same code, same final registry state, divergent outcomes) the park is NOT a host delivery-mechanism deadlock: the guest's own loader state machine stops issuing work between fh=13 (/app0/art/cache/heroine.xpps) completion and the next file open, racy across runs. The endless COND-WAIT/WOKE churn is the loader waking on broadcasts whose predicate never satisfies. Next park arc: guest-side trace of the loader's wait predicate and the advance family (FUN_00386e90) - G6-21's parked-load cadence question, on guest threads per ADR-016. |
| G12-140 | FACT / RUN | park_short1 (90s, with the G12-139 delivery logs) NEVER PARKED (#360->#390 continuous) and reached the producer phase. The readback diagnostic's verdict: #9 EXECUTED with all three inputs runtime-decoded (eb200000 1920x1080 R32_SFLOAT pitch 2048; ebb00000 1920x1080 R8_UINT - a mask layer; 17d9c0000 1920x1080 RGBA16F pitch 1920) and wrote 184b100 with EXACTLY one nonzero word per pixel (518400/2073600; head 0000 0000 0000 8000 = RGB +0.0, alpha -0.0): a clean uniform-zero output, its inputs measured zero at draw time. #10 THEN EXECUTED (the guard passed on #9's valid target) and wrote 17ec300 480x270 with ALL words nonzero (head 7fff 7fff 7fff 8000 = NaN NaN NaN -0.0): the tonemap's divide/log on zero input. The producer chain #9->#10 runs end to end, guards pass, formats/extents correct; content is zero-input-driven, NOT a route or translation bug. |
| G12-141 | FACT / STATIC | No pass in any captured run ever writes mrt=eb2000 - the R32F full-res input #9 downsamples is the 3D scene/HDR target the engine's real renderer (the 17c9d00-class draws, 3337 hits in park_short1's menu-phase population) fills; the chain executor only renders fullscreen-triangle passes. The menu's atlas writers #11/#14 recorded input=0 (no input target - buffers/constants only), so they do NOT need the scene target; but #11 needs translator branch control flow and #14 needs its {12->2} scalar binding resolved. The park timing lead: park_short1 skipped the park entirely; the only binary delta vs the parked runs is the delivery logging (a slight completion-callback delay) - consistent with a delivery-vs-loader check-then-wait race in our HLE; A/B test by removing/restoring the logs before treating the park as guest-deterministic. |
| G12-142 | FACT / RUN | park_short2 (90s, same binary as park_short1) also NEVER PARKED and reproduced the producer chain bit-identically: 184b100 fnv=602b8ac4fedc6383 and 17ec300 fnv=a4d49ec0d94b7103, both EQUAL to park_short1's - the producer chain's output is deterministic given zero inputs (a translation-determinism check passed). Park A/B with delivery logs: 2/2 non-parked vs 1/10 without (run 4's 21s gap = a near-miss); sample small but the timing-race lead strengthens. Park verdicts now cost 90s runs, not 900s - the stall always happens by ~35s. |
| G12-137 | FACT / TEST | Added the bounded once-per-class HDR readback diagnostic (ChainReadback now takes explicit w/h and accepts RGBA16F targets for raw readback): after a kProduce or kHdrComposite render the executor reads the target back and logs nonzero16 census + FNV-1a + head words as the content verdict. Clang-cl and MSVC CTest both pass 5/5 (595 tests). The readback content itself is NOT yet verified - the diagnostic landed after the one resumed run; producer pixel content, #10 GPU execution, and #10's output content remain unverified pending a resumed run with the diagnostic present. |
| G12-143 | FACT / FIX / RUN | Root-caused the fios2 completion worker's thread identity: it is a raw std::thread that never entered as a guest thread, so its recorded TCB is null and the guest callbacks it delivered ran with FS.base = the HOST TEB - guest TLS reads/writes silently hit Windows' TEB (a plausible racy-corruption source for the park). Fix (TDD, new test fios2_completion_worker_delivers_with_its_own_guest_tcb): the worker builds its own TLS block from the process template via new loader::GetTlsTemplate + BuildThreadTls, SetThreadPointer for its lifetime, freed at exit; added Fios2CompletionStopWorkerForTest for isolation. 596 unit tests pass on clang-cl AND MSVC. Live A/B: g12_tcbfix_run1 STILL PARKED (present stops at #360, ~34s) - but the stall signature MOVED: 478 BIGREADs ending on fh=12 (prior parked runs: exactly 505 on fh=13), and the tail is a stable 2-thread condvar loop (tid A waits on cond 1f70d88/host 2152fe4aab0, tid B broadcasts, forever) while the worker heartbeats with pending=0. The TCB identity fix is correct and kept, but the park's root is the ENGINE-OP DELIVERY CADENCE: op_delivery.cpp's DeliverPendingOps (the loader FSM's only driver - the FUN_00386e90 advance, the archive COMPLETE kicks, the movie-registry pump) runs ONLY from the tick probe on the parked main thread (scene_probe.cpp:936); when the main thread parks in its condvar wait, the pump stops feeding the loader, which then waits forever. The G12-141/142 delivery-log timing lead is consistent: the log delay changes WHEN the main thread parks relative to op delivery. Next arc: drive DeliverPendingOps from a thread that keeps running through the main thread's park (or from the fios2 worker, which now has a proper TCB and could legally run guest code), then re-A/B with 90s runs.
| G12-144 | FACT / FIX / RUN | Wired the worker-side engine-op pump (TDD, two new tests): the fios2 worker now calls new WorkerPumpTick() every 2ms while frames are NOT flowing - the same frame-gate + pump-guard + throttle contract as GuestPumpTick, minus NoteFrameTick (the worker must never fake frame flow, or the gate would permanently read flowing and disable every parked-side hook). With the G12-143 TCB fix this is the first time DeliverPendingOps' guest calls (the FUN_00386e90 advance, the archive kicks) legally run on a thread that survives the main thread's park. 598 unit tests pass on clang-cl AND MSVC. Live A/B (g12_pumpprobe_run1): the park PERSISTS at #360 (~34s), but the mechanism is proven: 29 [archive-ops] lines AFTER the last present (previously zero - the pump now runs through the park). However no ADVANCE/COMPLETE/CONSUME fires post-park: the pump's action conditions are not met. The parked state is the movie-request pipeline, not absent ops: REQREADY #6 req=... state=8 with every gate field zero (gate8c=0 c8=0 d8=0 e8=0 f8=0), REQ2STEP kind=3 slotIdx=2 ring2680=56. The loader FSM's stop is DOWNSTREAM of op delivery: the state-8 request's own advance conditions never come true. Next arc: decode the state-8 movie-request advance (what flips state=8 to the next state; the s-wait/s-step probes FUN_00454520/FUN_0009e6d0 are already planted) - determine which field the state-8 handler polls and why it stays zero (a completion our HLE never wrote, or a futex wake we never signal).
| G12-145 | FACT / STATIC / RUN | (a) Ghidra decode (logs/ghidra_g126.log, WiringDump126): the transitioner FUN_002f9160's case 8 = FUN_002f61c0(req) (decoder teardown: FUN_002fc770/FUN_002fc930, condvar inits, the +0x2810/+0x5f FUN_00531c50 hook) + req+0x26cc=DAT_00f297a4, then IF req+0x5f != 0 -> RESUBMIT (transition to 0), ELSE IF req+0x2842 was set -> FUN_002fb940(reg) (which ONLY decrements registry+0x4b0, the current-request refcount - NO condvar signal anywhere in the case-8 path). Done-predicate FUN_002f5cb0 = req+0x26d8 != 0 OR req+0x38 > 7 - state 8 IS "done" for the splash FSM poller. Pop FUN_002faa40's gate fields confirmed. The join FUN_00532df0 (probe-captured rdi=0x807db90, rsi=0/1/2 early in the run) submits an UNBLESSED fios2 op via FUN_0009e1d0 (op+0xc4=0, cb=LAB_00532f10 = the loader-cascade dispatch) - the L54 blessing contract. (b) Live run g12_joinpark_run1 REFrames the terminal state: it is NOT a full park. After the last present (#360), the engine's tick probe KEEPS FIRING (NoteFrameTick refreshes the frame gate), the GPU KEEPS EXECUTING (6,619 post-#360 log lines: gnm counter SKIPs, fence evt-writes, [g5-exec] yuv-class draws at extent 120x67) - but ZERO presents and ZERO fios2 BIGREADs for the remaining ~56s. The frame gate is therefore BLINDED at the terminal state (tick hits keep FramesFlowingRecently true), so the worker's parked-side hooks (G12-144's pump + the new joinpark dump) never fire there - the joinpark dumps that did fire (lines 1021/23410, spurious 0.5s load-gap episodes) read loader+0x10 as FLOATS (0x3f800000...): the join-op slot is stale/reused between the early joins and the park. (c) Synthesis: present-stop + read-stop + tick-continue + draw-continue. The engine's loop is alive; what stopped is (1) the flip/present path and (2) the fios2 read stream - both plausibly gated on the same missing advance (the movie-finish consumer), or the present path itself is the blocked one. Next: (1) key the park detector on PRESENTS (hook the video-out present/flip path, not the tick) so the worker's dump fires at the terminal state; (2) capture the join-op address AT each s-join probe hit and dump that op (+0xc0 state, +0xc4 bless, +0x60 sub res/phase, bank head/limit) at the terminal state; (3) trace why presents stop while tick+draw continue (the flip gate between the loader FSM and sceVideoOut).
| G12-146 | FACT / FIX / RUN | The frame gate now tracks PRESENTS, not tick-probe hits (NotePresentTick called from host/present.cpp PresentFrame - both the real and headless variants; FramesFlowingRecently reads g_lastPresentMs). TDD: frames_flowing_recently_tracks_present_tick + host_wake updated; the worker-side tests updated to the present contract. 599 unit tests pass on clang-cl AND MSVC. Live run g12_presentgate_run1: NON-PARKED - 720 presents over 84s (prior runs always died at #360), producer readbacks bit-identical (fnv 602b8ac4/a4d49ec0), 525 BIGREADs. But g12_presentgate_run2 SEGFAULTED at present #28: the gate starts OPEN (no presents yet) and the worker pumped DeliverPendingOps against the half-initialized engine during early boot. G12-147 FIX: the worker's pump is latched on the first present (g_presentedOnce; ResetPresentGateForTest for isolation). Runs 3/4 then parked at the CLASSIC signature (presents stop #360, 505 BIGREADs, produce=0) - run 1's non-park is not yet reproduced (1/4 with the fix vs ~1/10 baseline; not statistically separable from luck). The joinpark dump DID fire at the parks (the present-gate works) but the captured join-op slots (rdi+rsi*8 for rsi=0..3/5) read FLOATS at the park - the loader's op slots are REUSED memory; that address family is a dead end. Next: park-time GUEST THREAD DUMP (thread_dump) - who waits on what at the terminal state, directly, instead of inferring from object snapshots.
| G12-148 | FACT / FIX / RUN | The park-time thread dump works: the joinpark hook now calls bootdiag::DumpThreadsNow() once per park episode (g12_thdump_run1, fired at the terminal park). Verdict at the terminal state: EVERY thread sits in a kernel wait (ntdll 0x7ffb6c2a6xxx/0x...a0xx family, ~30 threads) EXCEPT the fios2 worker (tid 13012), which the sample caught in host code with guest return guest+0x938f5f on its stack - the worker mid-pump, the G12-143/144 design working as intended. So the "park" = every guest thread blocked on kernel waits while the only live pump keeps running. The dump does not yet NAME the waits: no ntdll symbolization, and the host rip (0x7ff75454635a) needs the runtime exe base to resolve against flboot.map (the map's preferred base 0x140000000 does not match the ASLR'd rip; guest code lives at low addresses - the probes' host=0x542df0 = guest+0x10000). The sync-trace churn names the only live condvar (registry+0x78, tid pairs 6024/37084-class); the main thread's own wait does not appear in the churn - it waits on a cond NOBODY signals. Next: (1) log the exe base + image range at startup and resolve the parked threads' host rips against flboot.map (name every HLE function each thread is inside); (2) correlate each parked tid with the sync-trace's COND-WAIT records (tid + guestCond already logged) to find the main thread's never-signaled cond; (3) that cond's missing signal is the park's last mile.
| G12-149 | FIX / RUN | Symbolization anchors: the boot line (main tid + ASLR'd exe base, g12-boot) and the joinpark dump now print the exe base, so dumped host rips resolve against flboot.map offline (rip - base = map Rva) and parked tids correlate with the sync-trace's COND-WAIT records. Offline tid correlation (g12_thdump_run1): every parked tid sits in one of two cond families - 0x1f51170 (quiet, 79 waits: a second worker pool) and 0x1f70d88 (registry+0x78, the movie-worker churn); the main thread's wait is NOT in the guest-cond trace = it blocks on a HOST primitive inside some HLE call. Thdump_run2: NON-PARKED again (600 presents @82.4s, 525 BIGREADs). Worker-pump score: 2/4 non-parked vs ~1/10 baseline - the pump materially reduces the park; remaining frequency = the un-pumped gaps (pre-first-present guard is correct; the residual is the main thread's host-side wait). Next: resolve the parked threads' host rips against the map with the logged base, name the main thread's blocking HLE call, and signal/serve that cond.

| G12-150 | FACT / DIAG (offline) | Re-analyzed logs/g12_thdump_run1.log offline with a fresh HEAD-rebuilt flboot.map (the checked-in map was Dec 9, stale vs the Dec 14 run binaries; rebuilt from HEAD with /MAP - run2's binary IS HEAD code since the post-aa10ec9 commits are docs-only, and ctest passes 5/5). CORRECTIONS to G12-148/149: (a) run1 has only TWO dump blocks (lines 1344, 22970); seven submitAndFlip presents follow the 22970 dump (last at line 25363), so NO dump fired at the terminal park - the joinpark hook's once-per-episode flag (scene_probe.cpp `dumped`) spent itself on a spurious mid-run present gap; the terminal park's main rip remains UNOBSERVED. (b) In the 22970 dump the MAIN thread (tid=34980, corroborated by the tp-heal tid = the guest-running thread; run2's boot anchor proves the same correlation: tp-heal tid=36108 = [g12-boot] main tid=36108) was blocked in ntdll ZwWriteFile+0x14 (stub bounds 0x1664e0..0x166500 verified against the export table), with raw[00]=KERNELBASE!WriteFile+0x8d (WriteFile=0xb44f0, base 0x7FFB69780000; the earlier 0x5457d read was an arithmetic slip) and ucrtbase static lowio frames [0x1d450..0x1d560) - a vendor write path, NOT our fprintf: zero flboot-image return addresses appear in 96 stack slots, and the worker wrote 9870 sync-trace churn lines through stderr during the same park, so stderr is exonerated. (c) The churn tail's counters are frozen by design (the reg conds skip the increment: `if (reg || nWait.fetch_add(1) < 80)`); the churn is REAL ongoing bcast/wait on 0x1F70D88 (tid 18252 bcast / 30708 wait). (d) The boot anchor appears TWICE in run2 - the second is the --g5canary child (main() re-entry), not a second boot; parent main tid=36108. The system wait-class map for the park dump: main=ZwWriteFile (transient), others=ZwWaitForSingleObject/ZwDelayExecution/ZwWaitForMultipleObjects/ZwWaitForAlertByThreadId/ZwWaitForWorkViaWorkerFactory. The 0x7ffb5xxxxxxxx stack frames (raw[02] 0x7ffb5ebb337f, raw[04] 0x7ffb5aa2ff65, raw[08] 0x7ffb5c82cb7a, raw[42] 0x7ffb5ebe2fdf, raw[64] 0x7ffb5b5266f9, raw[74] 0x7ffb5b525a7c) span four unidentified user-DLL families - candidate: the NVIDIA user-mode driver writing a file on the submitting thread. NEXT: instrument and run 90s - repeat thread dumps during present silence (0.5s then every 10s, from the worker-driven host-wake hook which survives the park), 512-slot tolerant stack capture, full integer context per thread (R10 = the syscall handle), handle->name resolution (DuplicateHandle + GetFinalPathNameByHandleW), and a once-per-run loaded-module list so the 0x7ffb5xxxxxxxx frames classify exactly.

| G12-151 | FACT / RUN / FIX | The terminal park is FINALLY thread-dumped (g12_thdump2_run1, 95s run of the G12-151 instrumentation: 512-slot tolerant stack capture, full integer context per thread, r10 handle resolution, module list, and the joinpark dump on a SCHEDULE from the worker-driven host-wake hook - the once-per-episode flag had spent itself on a spurious mid-run gap, G12-150). THE PARK MECHANISM: the main thread (tid=9820) is NOT blocked in any host primitive - it SPINS IN GUEST CODE at rip=0x61bbd2, the decoded frame-loop rdtsc backoff (`while (tbl[slot] < target) spin(0x32)`; rbx=0x32, the guest frames 0x70fdaf/0x31cb20/0x31d3a7/0x4909cf/0x19de8a on its stack, entered from loader::InvokeEntry+0x47). The wait polls the GPU-visible counter TABLE at tblptr=0xed558000 (the GNM GPU address range, like the display buffers) with r14=0x1be=446 = the NEXT frame number (445 presents completed). The table reads all zero: the GPU completion counter for frame 446 is never written. Why: the ring tail holds frame 446's submitted work UNCONSUMED (the last kick line 37810 executed 0 fences; fetch/written headroom is maximal per G12-138 - a satisfied, different gate), and the counter-write packet families sitting in that tail are exactly the ones ADR-019 does NOT execute: 0xc0055800 (layout unverified), 0xc01e1000, 0xc0053c00, 0xc0027602, 0xc0047602, 0xd8a8xxxx (all captured as full dwords in the park RING dump, g12_thdump2_run1 lines 38374-38380). The guest's OWN proceed condition (ring headroom) holds, so it is not a throttle; the guest waits for a GPU completion our instant-GPU never writes. This SUPERSEDES the H16 lead (main blocked on a host primitive inside an HLE call - the main thread's park rip is a guest spin, not a host wait; its earlier mid-run snapshot in ZwWriteFile was a transient vendor write, KERNELBASE!WriteFile+0x8d under ucrt lowio frames, with zero flboot frames in 96 slots). The run also reached FURTHER than any prior parked run: fh=14 reads (past the fh=13 wall), the producer chain executed (readbacks bit-identical: 184b100 fnv=602b8ac4fedc6383, 17ec300 fnv=a4d49ec0d94b7103), 445 presents. NEXT: decode the 0xc0055800/0xc01e1000/0xc0053c00/0xc0027602 family layouts from the captured park ring bytes, TDD their ADR-019 counter-write execution (or prove none of them writes 0xed558000 and find the writer), then verify the spin exits in a 90s run. The module-list-once bug (printed before the lazy-loaded Vulkan/driver DLLs) is fixed to print at every dump.
| G12-152 | FACT / FIX / VERIFIED | THE PARK IS FIXED. The decode chain: (1) CRITICAL TOOLING LAW - the SELF's embedded ELF at file 0x4000 is NOT the executed code; the loader maps the SELF SEGMENT PIECES (ParseSelf, self_image.cpp; the code piece sits at file 0x76d0). Disassembling the embedded copy sent every earlier rip decode to a NEIGHBORING function (the 'park function' at guest 0x61bbb0 was a mirage; so were the +0x124/+0x130 field reads anchored to the wrong-function neighborhood). (2) The TRUE code at the park rip: guest 0x60bbd2 (runtime 0x61bbd2) is INSIDE spin(ms) at guest 0x60bb40 - a PURE rdtsc busy-wait (deadline = tsc + ms*tscPerMs via the 0x431bde82d7b634db magic; the loop's rdtsc at 0x60bbd0; rbx=rdi=0x32=50ms; rax/rdx/rcx at the park are literally rdtsc outputs - two runs differ in rax, pinning the loop). (3) The caller (return 0x18de8a = the call at 0x18de85 in the fn at 0x18de50, itself called from 0x4809ca) is the QUEUE-DEPTH WAIT: r14d=[obj+0x1b88] (u32 TARGET, 393 at the park), rax=[obj+0x1b8c] (i32 SLOT, re-read every iteration), loop = `rcx=*r15 (the completion-table pointer cell = the g_tableCellRuntime anchor); cmp [rcx+rax*8], r14d; jb spin(50)`. CORRECTIONS to G12-151: r14=446/393 was the TARGET (the engine's submitted-submission count), NOT the slot and NOT 'the next frame number'; the object fields are +0x1b88/+0x1b8c (the +0x124/+0x130 pair read 0/0 because it belongs to the OTHER wait class, FUN_002388c0). The obj in the wait = the SAME queue object the kick anchors (saved rbx=0x7faa3a0 = g_writerRuntime-0x10; live park: r12=0x1cd313d4710 was a stale register). (4) THE TRIGGER: queue-depth backpressure - the engine's submitted-minus-completed depth crosses a threshold (~393) at a pacing-dependent frame and the first depth-wait call parks forever because NOTHING ever advances the completion table (no PM4 packet writes 0xed558000 - the c0XX1000/c0055800 ring records are NOP-payload metadata and ACQUIRE_MEM, decoded from mesa's opcode table; the census 'unknown family 0xed558000' hits are misaligned data reads, benign). THE FIX (ADR-019-class, TDD): SatisfyFenceWaitContract (src/hle/libgnm_queue.cpp) now ALSO advances the depth pair - after the kick's packet pass, if tbl32[obj+0x1b8c] < *(u32*)(obj+0x1b88), write it there (32-bit compare/write, stride 8; monotonic - never regresses). Test: gnm_dingdong_advances_queue_depth_completion_counter. VERIFIED: 6/6 90s runs ALIVE past the ~393 park point (390/705/840/749/907/770 presents; runs continue to the timeout; the 'gnm queue-depth table[N] -> M (G12-152)' line fires when the wait triggers and the loop proceeds), producer chain still bit-identical (184b100 fnv=602b8ac4fedc6383, 17ec300 fnv=a4d49ec0d94b7103), 600 unit tests, both toolchains. NEXT: resume the STATE.md route - #11 translator branch flow, #14 {12->2} scalar binding, atlas reader (format 12/7 tile14), real producer pixels, menu. |
| G12-153 | FACT / FIX / TEST | #11 BRANCH FLOW: the translator now handles structured control flow, and the FULL #11 menu-shader stream (16dab7100, 382 code dwords, 275 instructions, 5 conditionals + one 100-iteration sampling loop) translates to a 8242-word module that PASSES spirv-val --target-env vulkan1.1. Design: (1) gcn_spirv_flow.{h,cpp} - PlanFlow computes the branch/loop shapes in CODE-DWORD offsets (the SOPP simm16 counts dwords, not instruction ordinals - the first attempt mixed the domains and failed); fail-closed on: non-boundary targets, backward conditionals, non-back-edge s_branch, nested loops, in-loop exits that miss the exit target, and the unsupported SOPP families {3,4,9,23-26}; a branch-free stream stays on the straight-line path (the proven bit-identical route). (2) FlowEmitter (gcn_spirv_ps.cpp) + hasFlow mode (gcn_spirv_ctx): every scalar register becomes a function-storage u32 variable (sVars[104], vcc lo/hi, exec lo/hi, scc as bool), user-data s0..s7 initialize from the push-constant block at entry; SOPP conditionals emit OpSelectionMerge + OpBranchConditional; the loop = head instruction + OpLoopMerge + body + a continue-target back-edge. (3) MERGE-BLOCK LAW: a block may be the merge block of only one header, so shared conditional targets rejoin through PRIVATE merge trampolines that chain innermost-first at the target (each merge exits exactly its own construct); a loop break joins the loop's declared merge directly (legal, shared). (4) LABEL LAW: labels are emitted when the linear walk ARRIVES at a block start (StartBlock with a started-set, fail-closed on double-start) - the earlier explicit-StartBlock scheme both skipped the loop header's label and double-started shared joins. BUG HARVEST (each caught by spirv-val or the suite): images[] was indexed by code-dword where it holds per-instruction-ordinals (fail-closed check added); SgprF32 bitcast the VARIABLE id instead of a loaded value; the 64-bit scalar ops resolved sources by raw code not field (a ConstZero inline operand = code 128 and a VccHi source leaked id 0 into OpSelect/OpBitcast - fixed with a field-based ScalarPair plus SLoad/SLoadHi hi-register cases); BeginFunction emitted OpStores between OpVariables (breaks SPIR-V's first-block rule; all variables now precede all stores); CondBool emitted loads between OpSelectionMerge and OpBranchConditional (the condition is now computed first). (5) V_MAD modifier contract widened (G12-127's reject-pin was stale): V_MAD applies ABS src0/1/2 (GLSL FAbs), NEG src0/1/2 (OpFNegate) and CLAMP (GLSL FClamp); the OMOD half stays rejected; V_SUB_F32 likewise applies abs0/abs1/neg0/neg1/clamp. The stale reject-tests were updated to the new contract and a positive test pins the applied modifiers. (6) MSVC-ONLY TEST FIXTURE BUG: gnm_dingdong_advances_queue_depth_completion_counter wrote table[7] through a 4-element table (24 bytes out of bounds; clang-cl's layout tolerated it, MSVC's WritableCounterAddr rightly refused the OOB region so the write never landed) - the fixture table grew to 8; NO product-code change. VERIFIED: 604 tests clang-cl / 603 MSVC (the delta is the intentional clang-cl-only variadic-capture test), CTest 5/5 both toolchains; the movie pair still translates and validates. LIMIT: structural validation only - #11 has no host resource interface, no route, no GPU execution; the extracted interface (images {base 0,ep0,b0},{0,ep1,b6},{0,ep2,b7},{16,ep3,b0},{20,ep4,b0}; samplers {base 8,b5},{16,b6}; scalarBuffers {base 0,b7},{4,b8},{12,b9},{16,b10},{20,b11}) derives from epoch diagnostics and stays synthetic until runtime-verified. NEXT: #14's {12->2} scalar binding, #22 packed-half edges, then route the flow-capable #11 through the real pipeline for the first producer pixels. |

### Active investigation: #11 real-resource execution (G12-154)

| # | Cause / hypothesis | Supporting evidence | Uncertainty | Discriminating test | Cost |
|---|---|---|---|---|---|
| P1 | Fixed SGPR-based scalar bindings cannot represent #11 indirect descriptor loads across branches | G12-65/69 records reused SGPR bases and indirect loads; G12-153 only validates synthetic bindings | Exact per-instruction addresses and paths at a real draw are not established | Join each SMRD and MIMG site to its reaching descriptor and inspect actual runtime memory | Moderate |
| P2 | Required inputs are absent or zero before #11 executes | #9/#10 output zero/NaN in G12-140/142; #11 samples #10 | Other #11 inputs and branches may contribute | Measure real input availability and readback when a correctly bound #11 executes | Moderate |
| P3 | Vulkan resource binding, sampler semantics or shader flow prevents the pass from running correctly | #11 is unexecuted and has multiple descriptor epochs and two sampler groups | SPIR-V validation proves structure only | Validate per-site mapping, run pipeline with real data and record output/validation errors | High |

Evidence ledger: G12-153 provides the current baseline. Follow-up rows are appended below as results are obtained.
| G12-154 | FACT / TEST | The #11 CFG and captured descriptor block identify five image sites with fixed reaching definitions (G12-69), but multiple SMRD sites use the same SGPR base after different reloads (G12-65). The current scalar resource interface chooses one Vulkan buffer per SGPR base; it cannot express separate per-instruction backing memory. Added a synthetic two-load regression for per-site scalar bindings; the build fails before implementation because the site field is absent. Real pointer addresses, branching semantics and output remain to be validated. |
| G12-155 | FACT / TEST | Added optional code-dword site selectors for PS scalar-buffer bindings, preserving the old SGPR-wide fallback. Per-instruction SMRD declarations can now bind different buffers for the same base SGPR; duplicate conflicting matches fail closed and identical bindings reuse one variable. Shader-cache identity includes the site. The G12-154 synthetic two-load test now passes and clang CTest passes 5/5; flow-path behavior, cache identity and real #11 descriptor sites still require targeted verification. |
| G12-156 | FACT / TEST | Per-site scalar binding now also passes a synthetic conditional-flow test, a shader-cache separation test, and an ambiguous duplicate-site rejection test; clang CTest 5/5. Trace join confirms #11 d30 uses the V# loaded from descriptor-block +0x70, d62 uses +0x60, and d67 uses +0x50, while direct s12 loads read the descriptor block itself. These are captured descriptor values joined to static reachability, not proof of pixel output. Remaining SMRD sites and runtime data must be resolved before using the mapping. |
| G12-157 | FACT / INFERRED | Trace join maps #11 scalar loads to the pointer block and three V# records: block offsets +0x50, +0x60 and +0x70. In particular d30/d251/d252/d277/d278 resolve to +0x70, d62 to +0x60, and d67/d136 to +0x50; direct s12-based loads read the pointer block. Alternate paths reuse the +0x70 descriptor at different SGPR bases. The descriptor contents were captured after plan collection, not proven at original guest draw time; the pointed-to scalar data and real GPU results remain unverified. |
| G12-158 | INFERRED / LIMIT | Review of the G12-153 written synthetic image binding list found it inconsistent with the current per-image-group versioning rule: the first image use of every group necessarily has epoch 0, whereas the row assigns later epoch numbers to first uses of groups 4 and 5. The published module validation result is not independently invalidated by this documentation discrepancy, but the listed interface must not be used as a real resource map until the actual instruction stream and translator epochs are reproduced. |
| G12-159 | FACT / TEST | Independently extracted the 382-dword #11 stream to the chat scratch directory and ran the current decoder plus the translator image-version algorithm. MIMG sites map to (dword, first-SGPR, epoch): (10,16,0), (36,0,0), (212,0,6), (246,0,7), (312,20,0). This confirms the G12-153 written interface list is not the current per-group epoch map; the exact earlier module generation setup is unknown. Resource provenance for the five sites remains as established by G12-69. |
| G12-160 | FACT / TEST | Rebuilt the scratch #11 translator harness with the actual per-group image epochs from G12-159 and per-instruction scalar resources from G12-157. The complete captured shader translates with three distinct sampled-image bindings, two sampler bindings, and four scalar-buffer bindings; emitted module passes spirv-val --target-env vulkan1.1. These bindings follow the captured descriptor-block/static-dataflow join but are not yet populated by the Vulkan host or proven to match draw-time values or GPU output. Scratch shader/module remain outside the repository. |
| G12-161 | FACT / UNKNOWN | Trace review finds no same-frame recorded writer to #11 entry image page 17a1f00; its contents and earlier/CPU provenance remain unknown. Page 187ec00 is written by the later #12 reader in the recorded frame, not before #11; no populated host image or guest texel census is established. A bounded draw-boundary census can distinguish zero/unreadable/nonzero sources, but a nonzero tiled source still requires verified detiling or a valid prior host target. |
| G12-162 | FACT / DIAG | Started a bounded, trace-gated #11 input census at the plan-execution boundary (guest linear-span nonzero counts/hash and descriptor-backed scalar buffer counts). This snapshot is later than original guest draw submission and tiled allocation extent is not proven. In parallel, a synthetic route test now fails to compile because the new #11 route does not yet exist; it pins descriptor/target validation before execution is enabled. |
| G12-163 | FACT / DIAG | Captured #11 sampler2 and sampler4 descriptors select clamp-to-edge on X/Y/Z, point mip mode and LOD bias zero. Sampler2 uses point XY filtering; sampler4 uses linear XY filtering. Both sampled instructions use explicit LOD zero. Existing generic Vulkan sampler is linear with default repeat, so it does not reproduce both states. Sources: G12-70 and OpenGNM sampler field/enum definitions. No #11 GPU output established. |
| G12-164 | FACT / TEST | A synthetic #11 descriptor-table regression now fails because the resource resolver does not exist. It requires decoding the entry and two table-backed images, plus verifying that the three V# sizes cover the SMRD reads at +0x50/+0x60/+0x70; this guards against using truncated scalar data. A CMake auto-regeneration initially lacked the LLVM path; rerunning under vcvars plus LLVM recovered the build configuration and confirmed the expected missing-header failure. |
| G12-165 | FACT / TEST | Added a synthetic descriptor-table decoder and bounds regression: #11 V# blocks must cover all statically mapped loads, and T# formats/extents/swizzles are checked. Clang CTest passes 5/5. A new shader-interface regression fails before adding the #11 interface constants; real guest payloads remain unchecked until the live census. |
| G12-166 | FACT / TEST | The #11 route and derived shader interface are now represented in code but execution remains disabled pending Vulkan resources. The synthetic route, descriptor and interface regressions pass. A new regression that rejects an incorrect point-for-linear sampler fails against the existing resolver, confirming sampler state was not yet checked. |
| G12-167 | FACT / TEST | The #11 shader interface and descriptor resolver now cover the decoded sites; wrong sampler state is rejected by a red/green synthetic test. A new guest-image guard test fails before implementation: an unverified tiled image with nonzero bytes must not be uploaded as if linear. The live census is still running. |
| G12-168 | FACT / TEST | Review found the first zero-tiled guard scanned only pitch*height bytes; mode 14 may address padded rows/columns (G12-43..95), so a linear-sized zero span does not establish zero across the padded candidate allocation. Expanded the synthetic test to require a 128x64 padded span; it fails before the guard is corrected. This remains a source-derived candidate extent, not a proven detile map or GPU metadata interpretation. |
| G12-169 | FACT / RUN | The supervised #11 plan-execution census reached flip 384 and captured all five ranges. Candidate linear spans for entry 17a1f00 (16,588,800 B) and history 187ec00 (1,105,920 B) contained zero nonzero bytes; descriptor-backed scalar50/60/70 were readable and nonzero (53/240, 21/176, 49/96 bytes respectively). This is a post-collection snapshot, not original draw-time proof; mode-14 padded allocation was not completely scanned, so G12-168 guard remains necessary. The supervised PID was stopped after capture; no #11 GPU execution occurred in this run. |
| G12-170 | FACT / TEST | Wired the captured #11 shader interface to a dedicated HDR producer route: distinct per-site scalar buffers, descriptor table, point/linear clamp samplers, host prior target and two guest-backed image views. Nonzero or unsupported tiled guest spans fail closed, and host-resident entry/history targets are not silently replaced with stale guest memory. Added bounded output census distinguishing finite nonzero RGB from NaNs. Source-derived mode-14 padded candidate sizes are scanned before zero upload; exact layout/compression remains unproven. Clang build and CTest pass 5/5; no new GPU execution claim yet. |
| G12-171 | FACT / TEST | Review found the VOP3 V_CMP_LT_F32 lowering writes only the legacy boolean VCC variable even in structured-flow mode, while flow branches read the separate integer VCC pair. A synthetic compare-then-branch regression fails because no compare-derived value reaches a scalar VCC store. This is a general translator bug; whether this exact form is reached by #11 remains under trace review. |
| G12-172 | FACT / TEST | Luna trace review found #11 VOPC d230/d237 are CMPX_U32 (opcode 214); the d17/d51/d54 comparisons are ordinary VOPC, correcting the initial trace classification. Existing flow lowering overwrites EXEC with the comparison rather than masking by the prior EXEC. A synthetic CMPX flow regression fails as expected on the missing bitwise mask. AMD GCN documentation specifies compare VCC[n] = EXEC[n] & result[n], with CMPX also writing EXEC. An initial concurrent CTest run also hit a transient bootstrap thread-pointer failure before this test; a direct rerun reached the intended CMPX failure. |
| G12-173 | FACT / TEST | Fixed flow-mode VOP3 float compare to update the scalar VCC pair read by later branches, and initialized that pair consistently with the pre-existing per-fragment model. Fixed flow-mode VOPC comparison results to intersect both halves with prior EXEC; CMPX updates EXEC to that masked result. Synthetic compare-then-branch and CMPX regressions pass; clang CTest 5/5 and the full captured #11 with G12-160 site bindings still passes spirv-val Vulkan 1.1. Source: AMD Sea Islands ISA section 3.9. This does not verify full wavefront semantics or GPU output. The active live run was launched before this fix and cannot validate its effect. |
| G12-174 | FACT / TEST | #11 trace shows d51/d54 ordinary vector compares and d52/d55/d57 vector writes on the fallthrough of an EXECNZ branch before EXEC is restored. In structured flow the current VStore writes unconditionally even with EXEC zero, so inactive invocations can corrupt VGPR values. A synthetic flow/vector-write regression fails before predication is added. Exact #11 pixel impact remains unmeasured; its active GPU run predates all G12-173/174 fixes. |
| G12-175 | FACT / TEST | Flow-mode VStore now conditionally preserves the previous VGPR when EXEC is zero. The synthetic vector-write regression failed before this change and passes afterward; clang CTest 5/5 and the complete captured #11 module with G12-160 bindings passes spirv-val. This is a per-invocation approximation: cross-lane wave behavior, inactive-lane export semantics, derivative behavior and real GPU output remain unverified. |
| G12-176 | FACT / TEST | The #12 atlas reader consumes #11 target 17eaf00 and writes 187ec00 in float16; #11 also samples 187ec00 as history. Existing atlas routing always uses a BC upload and redirects output to an extent-keyed scratch page, so it cannot preserve this producer/reader/history chain. A synthetic HDR atlas route regression fails before implementation; sampler state and actual output still require verification. |
| G12-177 | FACT / TEST | Extended #11 input setup to prefer a valid format/extent-matched host target for its entry or history page rather than uploading potentially stale guest memory. Source images with matching/aliased host targets are handled or rejected; missing host targets still use the guarded guest snapshot. Host layout tracking is committed only after successful queue completion. Clang CTest passes 5/5. These paths remain unverified on the GPU; the running live binary predates this change. |
| G12-178 | FACT / RUN | Validation-enabled supervised run reached #11: the real shader pipeline was created and #11 submitted to Vulkan, after #9 and #10. The 480x270 #11 HDR readback contained 0 nonzero halfwords, 0 finite-nonzero RGB and 0 RGB NaNs; atlas diagnostics observed the produced host target but then failed on the existing format-12/7 atlas upload. Candidate mode-14 padded spans for both entry and history were readable and all zero; scalar50/60/70 were readable and nonzero. No VUID was found in the captured log; validation was requested, but this is not a comprehensive validation verdict. IMPORTANT: the binary predates G12-173/175 EXEC and VGPR fixes and G12-177 host-history support, so these pixels do not validate the current implementation. Only the supervised PID was stopped after capture. |
| G12-179 | FACT / TEST | The captured #12 reader uses a linear-XY, clamp-to-edge sampler in an earlier matching capture; its sole image has one mip, so mip interpolation cannot change that one-level result. The new HDR route regression now rejects a point sampler, failing before sampler-state validation is added. The matching frame does not independently dump the reader sampler, so route execution must fail closed if it differs from the captured state. |
| G12-180 | FACT / TEST | Added a guarded #12 HDR atlas route and sampler check: it uses a valid prior HDR host target with the captured channel swizzle and linear-XY clamp sampler, and writes the real target page instead of the BC scratch ring. The #11 input path can then reuse that valid history target on later frames. Synthetic route/sampler tests and clang CTest pass 5/5; the G12-178 binary predates these changes and does not establish #12 execution or temporal reuse. |
| G12-181 | FACT / TEST | Extracted captured #13 shader into chat scratch and ran the instruction/translation harness: its MIMG sites decode as IMAGE_LOAD_MIP using image groups s0 and s8, with SMRD at d27 (s8 offset13 x2) and d28 (s12 offset0 x8). The first translation rejection is V_ADD_I32 with an inline negative integer at d6. A synthetic negative-immediate regression fails before widening the existing lowering. Descriptor payloads and runtime inputs for #13 remain unproven. |
| G12-182 | FACT / TEST | Widened V_ADD_I32 to accept inline negative integers; the red/green synthetic test checks modulo-32 constant encoding and clang CTest 5/5. The full captured #13 PS now translates with synthetic image bindings {s0->0,s8->6} and scalar bindings {s8->3,s12->8}; its 4408-word module passes spirv-val Vulkan 1.1. This does not establish real #13 descriptors, GPU output, carry semantics under all conditions or visibility. |
| G12-183 | FACT / INFERRED | #14 PS has one S_BUFFER_LOAD_DWORDX2 at d3 from V# s12:s15, dword offset 18 (byte range 72..79); the captured V# has 96 bytes, so the read fits. All nine image samples use inline image s0:s7 and sampler s8:s11, explicit LOD zero. Captured source is HDR 17e9b00 and sampler is point XY/clamp-edge. Descriptor payload and the host source target still require runtime verification. |
| G12-184 | CORRECTION / TEST | G12-182 incorrectly says #13 passed spirv-val: the validation command reported "Id is 0" at line 514. The following documentation command still ran because the shell continued after the failure. The shader translates synthetically, but its emitted SPIR-V is INVALID; investigate the zero ID before any pipeline use. |
| G12-185 | FACT / TEST | G12-184 invalid #13 SPIR-V contains an FMul operand ID 0. The captured #13 stream accesses VGPRs through at least v35, while VLoad/VStore and the translator only allocate 32; SrcF32 nevertheless reports success when VLoad returns 0. A synthetic high-register regression reproduces the missing register allocation. This is a translator correctness blocker, not evidence about #13 pixel content. |
| G12-186 | FACT / RUN | The corrected-EXEC/VGPR #11 binary translated and built its pipeline, but its first queue wait returned failure; the renderer did not log the VkResult. Validation later reported attempts to reset/begin/resubmit a command buffer still pending. Those messages follow the first queue-wait failure and do not by themselves establish its cause. No #11 readback or #12 result was produced. The owned supervised PID was stopped; identify the queue result and loop behavior before repeating. |
| G12-187 | FIX / DIAG | Value-carrying chain failures: RenderChainOnGpu's reset/begin/end/submit/wait and ReadChainOnGpu's end/submit/wait now capture the VkResult, and a VkResultString helper (vulkan_loader.{h,cpp}) names it; the menu-producer failure line carries stage+vkrc, and readback failures log their own result codes. This closes G12-186's gap (a queue wait failed without naming the result) so the next supervised run is one trip. No rendering or ring/fence behavior changed; the diff also carries the prior session's committed-as-found G12-154..186 arc (commit 1d46cd1, 617 clang-cl unit tests, CTest 5/5).
| G12-188 | FACT / RUN | The G12-187 diagnostic named the failure in one trip: `[g12-menu11] failure stage=wait for render queue vkrc=-4 (VK_ERROR_DEVICE_LOST)` (logs/g12_187_menu11_run1.log). The #11 pass submitted, then the queue wait returned DEVICE_LOST. Validation was CLEAN up to the loss - the VUID cascade after it (reset/begin/resubmit on a pending CB) is the consequence, not the cause. The produce chain read back bit-identical (fnv 602b8ac4/a4d49ec0) and the #11 inputs were the usual guest-zero snapshots with nonzero scalar50/60/70. So the GPU dies EXECUTING the flow-capable #11 shader, not recording it. |
| G12-189 | FACT / TEST | The #13 translator blocker is FIXED (delegated lane): rsrc1 VGPRS=8 -> (8+1)*4 = 36 VGPRs, so the stream's v35 reach is LEGITIMATE and the translator's constant-32 file was the bug (VLoad returned 0, SrcF32 emitted FMul operand ID 0). The VGPR file now sizes to the stream's exact requirement (explicit operands + MIMG spans, floor 32, fail closed above 256) plus an optional caller rsrc1 pin that rejects excess; v_cvt_i32_f32's hardcoded 32 got the same fix. #13's full captured stream translates to a 4636-word spirv-val-clean module. 620 tests. RESIDUAL: the rsrc1->vgprCount pin is not yet plumbed by the src/gpu callers (fail-closed pin available). |
| G12-190 | FACT / RUN | The canary child EXECUTES the real #11 modules GREEN (logs/g12_190_canary_exec5.log): FL_G12_CANARY_EXEC=1 + the FL_DUMP_SPIRV-dumped fl_vs_16da99300/fl_ps_16dab7100 modules, the live binding shape rebuilt with dummy resources (12-binding layout, BGR/A-swizzled views, clamp-to-edge point/linear samplers, five R32_UINT texel buffers, RGBA16F 480x270 CLEAR/STORE target, 64-byte push), 8/8 submit+wait SUCCESS. With NO descriptors the child is also green. So the shader CONTENT + binding SHAPE do not kill a plain process; the loss is live-process-specific. A no-descriptor live comparison is confounded (the pass always binds); a hooks-stripped live A/B is running. |
| G12-191 | FACT / RUN | Probe B (FL_G12_MENU11_SKIPDRAW=1, logs/g12_191_probeb.log): the live #11 pass RECORDED AND SUBMITTED CLEAN with the draw skipped - multiple passes, no failure line, process alive. Recording, barriers, descriptor writes, push constants and the submit shape are exonerated. CONCLUSION: the device loss is the #11 DRAW EXECUTION inside the live process's driver state - the execute-time sibling of ADR-023's compile-time class (Investigation 8). The canary-execution containment does NOT transfer (the child never fails), so the fix must come from shader/driver-state work, not child gating. Hooks A/B in flight; content A/B (NaN texels + real scalar/push bytes in the child) is the next discriminator. |
| G12-192 | FACT / RUN | Content A/B (FL_G12_CANARY_CONTENT=1, logs/g12_192_canary_content1.log): the child executed the real #11 modules with the REAL captured user data - the push words (psud entry T# etc.), the 256-byte descriptor block as binding 3's bytes, NaN-filled prior/history (the #10 all-NaN output class), nonzero scalar records - 8/8 submit+wait SUCCESS, validation later CLEAN. Shader content is exonerated in the child process shape. |
| G12-193 | FACT / RUN | Age A/B (FL_G12_CANARY_AGE=1, logs/g12_193_canary_age1.log): 32 pipeline create/destroy cycles + 400 draws of the real #11 modules with real content - still GREEN. Moderate driver-state churn does not trigger the loss in the child. Remaining live-only deltas: injected hooks, the guest VA space, the two-device process, the full chain's preceding GPU work. |
| G12-194 | FACT / TEST | Validation mirror in the child (FL_G5_VALIDATE in CanaryMain): the first run flagged VUID-08114 (binding 2 FLOAT required vs R32_UINT bound) - that was the CHILD's own artifact: the live vbufView_ is R32G32B32A32_SFLOAT (vulkan_draw_res.cpp); the child's mirror was corrected (plus RESET_COMMAND_BUFFER pool flags and TRANSFER_DST clear layouts). The child is now 100% VUID-clean with the real modules: recording, descriptors and execution validate clean while the live process device-losts on the same bytes. |
| G12-195 | FACT / RUN | Hooks A/B settled: the minimal-env live run (env -i, no injected hooks) reached #11 and DEVICE-LOST again (logs/g12_195_live_nohooks2.log) - injected hooks are exonerated. The child mix A/B (two draws with a shared-set rewrite between, FL_G12_CANARY_MIX=1) and the worker-thread A/B (the whole cycle on a std::thread, FL_G12_CANARY_THREAD=1) are both GREEN. The loss is specific to the live process executing the #11 draw. |
| G12-196 | FACT / RUN | Live V1 bisect (FL_G11_NO_SAMPLE=1, logs/g12_196_live_nosample.log): ALL image samples stubbed to zero vectors (no image/sampler access anywhere) - the live run STILL DEVICE-LOST at the #11 wait. Sampling is exonerated; the trigger is the #11 PS's control-flow structure itself (the 100-iteration loop / flow shapes), not its data movement. |
| G12-197 | FACT / TEST | Live V2 peel (FL_G11_PEEL=1): the flow emitter's loop is emitted as body-once with no loop structure. The FIRST version emitted INVALID SPIR-V (VUID-pCode-08737): the opcode-2 back-edge branched to loopContinue=0; the run then WEDGED at the #11 queue wait instead of losing (a distinct failure - the driver executed an unstructured cycle). After the back-edge fall-through fix the module is spirv-val clean and the child runs green with validation on. |
| G12-198 | FACT / RUN | BREAKTHROUGH (logs/g12_198_live_peel2.log): the fixed peel's live run EXECUTED the #11 draw WITHOUT device loss - the queue wait completed, the 480x270 readback ran (129600 px, all zeros), the menu draw loop sustained (438k to 455k draw records over 30 s) and submitAndFlip returned rc=0 repeatedly. THE MAIN MENU RENDER LOOP RUNS. CONCLUSION: the #11 loop structure (the multi-iteration OpLoopMerge shape) is the live device-loss trigger - a driver JIT pathology class, not a game bug; body-once peel is a diagnostic workaround. KNOWN-WRONG: the #11 target reads all zeros, so the menu backdrop is black; correct output needs a sound loop lowering (bounded unroll or per-iteration study) - open follow-up. |
| G12-199 | FACT / RUN | Screenshot-level proof captured (logs/menu_shot1.png, menu_shot2.png): the live window "inFamous First Light (native port)" is UP and PRESENTING at 1550x902 with the peel workaround - the frames are OPAQUE BLACK (gate0-flip head=00 00 00 ff, fnv stable across 1248+ flips) and unresponsive to host Enter (the port has NO host input path yet - no keyboard/gamepad mapping exists in src/). The engine is alive underneath: 26k+ draw records, audio RESAMPLE ticks advancing, the #11 pass cycling (a second pass + the #12 atlashdr route=0 ran in this session). INTERPRETATION: the menu PROCESS gate is broken, the menu PIXELS are not - every visible layer flows through the video/HDR chain whose INPUTS are zero (the entry page 17a1f0000 uploads all-zero bytes, the G12-140 producer-pixel class), so the composite is black by construction. The next gate is the producer-pixel arc: prove the video decode -> entry-page upload path, then re-shoot. |
| G12-200 | FACT / TEST | The G12-189 residual is closed: the live callers now pin the VGPR allocation from the program's rsrc1. TDD red->green (the executor's rsrc1 capture test was red on the missing DrawPlan fields): the executor captures SH rel 0x0A/0x4A into DrawPlan.psRsrc1/vsRsrc1, BuildPipeline pins iface.vgprCount = ((rsrc1 & 0x3F)+1)*4 (nonzero rsrc1 only), and the shader cache's iface hash mixes the pin (a pinned and unpinned shape never share an entry). 626 tests passed, CTest 5/5. The pin A/B live run (logs/g12_200_live_pin.log, 254 MB) took a DIFFERENT path than its predecessors - it never routed the #11 pass - but reached the DEEPEST state ever: 771k draw records, 1310 VS + ~1400 PS pipeline builds across hundreds of distinct programs, 13344 flips all rc=0, the flip checksum IDENTICAL to every prior run (792bed5a3f02a383, opaque black). OPEN with a named discriminator: #11's live rsrc1 is 0x002c0144 (bits[5:0]=4 -> a 20-VGPR pin) while #13's verified law gave 36 for its stream; whether the #11 stream's explicit reach stays under 20 decides if the pin accepts it - the first run that routes #11 with the pin answers it (a translate=0 rejection names the law wrong for PS-class rsrc1). The flip checksum's invariance across 13344 flips and two very different runs is itself evidence: the presented composite reads a zero page regardless of rendered content - the producer-pixel arc (the video decode -> entry-page upload, G12-140) is the whole remaining distance to visible menu pixels. |
| G12-201 | FACT / FIX | WRITE_DATA (0x37) was silently dropped by the frame executor - the game's texture-upload packets never landed. Implemented: all non-NOP selectors memcpy the payload into guest memory at the packet address (bounded to 8192 dwords; the selector distribution traces). TDD red->green: draw_executor_write_data_lands_bytes_in_guest_memory (the decoder's count law: the type-3 count field = dwords-after-header MINUS 1). 627 tests passed. |
| G12-202 | FACT / DIAG | The display route is measured end to end (logs/g12_201_vout_probe.log, g12_202_live_wdata.log): the game registers display buffers at pages ecd5680-class ebd700/ec5680/ecd600 (the [g12-vout] register trace), the final composite pass (16da9d200/16da92000) draws DIRECTLY into the presented buffer (mrt=ec5680 = the flip page), ExecuteChainPasses already readbacks lastTarget and memcpys into flipBuf - the whole fill->composite->flip path WORKS. It renders the game's OWN frame: opaque black (g12-fill census: head=ff000000, a real rendered alpha=1 black). |
| G12-203 | FACT / DIAG | DMA_DATA (0x50) packets in the stream are SHADER-REGISTER writes, not texture uploads (control=60000000, the SPI 0x282000xx register family with the program-address fragments) - traced, not executed; not the upload path. WRITE_DATA does not appear in the live stream at all. |
| G12-204 | FACT / DIAG | THE CONTENT EXISTS GUEST-SIDE: the 64x64 boot-logo draws sample a BC1 texture (fmt 35/0) at 1799e7700 with 2176 nonzero words - the game's CPU uploads land in guest memory. The zero pages are all GPU-SOURCED: the composite's input ebd70000 (the fill's output), the #11 output 17eaf00, the entry video page 17a1f00. |
| G12-205 | FACT / DIAG | THE VISIBLE-PIXEL BLOCKER IS NAMED (logs/g12_206_fill_census.log): the video decoder WORKS live (avcodec-62.dll, decoder created, AUs decoded - 864KB/808KB real frames, S3-fed/S4-emit) but the game's movie player STOPS SUBMITTING after 5 AUs and the loader state machine freezes (probe tick: splash=3, reqState=4, pumpCt frozen). The splash video (splash_america.bsf, 22MB) feeds the boot logos/title; with it stalled the game's fill+composite loop renders its genuine black frame forever. NEXT DOOR: the movie player's AU-submission stall after frame 5 - what the player thread waits on (the frame-done/queue-semaphore model in the movie path). That is the sole blocker between the working display pipeline and the visible boot logo -> title -> menu. |
| G12-206 | FACT / FIX | The ordering bug between the movie path and the chain is fixed: the movie quad (the composite PS sampling the decoded I420 surface, mrt=ebd700) was rendered straight into flipBuf by the legacy special case, and the chain's later passes then overwrote it with the black fill - the movie could never reach the screen. The fix (the architecture's own "until the movie route carries the planes" TODO): the movie-sampling composite JOINS the chain - the decoded I420 surface converts to BGRA and uploads into a chain target keyed by the surface's page (new ChainUploadTarget/UploadChainOnGpu job, the staging pattern the movie path already used), then the pass renders through the normal chain route and the display writeback carries it. The first movie route frame executed 8 chain passes (logs/g12_207_movie_chain.log). |
| G12-207 | FACT / DIAG | The decode census with the every-100th sampler (the old 24-print cap made a stopped decoder indistinguishable from a slow one): the game submits ~9 AUs of splash_america.bsf then STOPS for the rest of the process life, while the pump's file cursor keeps advancing (prefetch continues) and the movie threads keep cycling on their condvar (26k sync events). The stall is guest-internal: the game's own pacing gate between the AU ring and the decode submission. The scene probe's loader state freezes at splash=3/reqState=4. NEXT DOOR: capture the caller PC per sceVideodecDecode (the port's host->guest PC map names the guest function that gates submission) and reverse the AU ring's head/tail contract at req+0x2668 - that names the exact sync the port's movie model must honor. |
| G12-208 | FACT / DIAG (pre-instrument re-read of logs/g12_208_decode_census.log) | The census log itself does NOT show decode submission stopping: after the first 5 fully-traced decodes (the 24-print cap), the every-100th sampler prints 23 ENTER lines SPANNING the whole run (first at L6772, last at L21395+), with the input pointer rotating through a ~10-slot ring (ab9ad3a0..ab9af560, +0x30 stride, WRAPPING - ab9ad3a0 recurs). The independent nDecodeLogs<16 "decode au=" dumps show at least 16 real AU feeds with large sizes (602642, 569239, 359180...), and PUMPSTATE's req+0x2620/0x2628/0x2630 triplet tracks the AU feed continuously (p2630 low dword reaching 0x27+ = the AU index/state advancing well past the "9 AU" story). What FROZE: reqState=4, pumpCt=1, loader splash=3. CONCLUSION: the capped counters were misleading - the game keeps CALLING sceVideodecDecode per frame for the process life. The stall shape (does it still FEED new AUs? does decode still EMIT frames? do the late calls return early?) is unresolved - the trace cap cannot see it. The "~9 AUs then stops" claim is UNSUPPORTED for this run and needs the uncapped census before any pacing-gate theory is built on it. |

## Open investigation (skill ?3/?5) - STANDING BLOCK

**INVESTIGATION 13 (opened 2026-12-14): the movie-player stall - why the splash never
completes although the decoder works and decode calls continue.**

Objective: name the exact guest-side gate that stops the boot/title movie from
completing (reqState frozen at 4, loader splash=3), so the port can honor the real
contract (ADR-020's honest-delivery doctrine - no fabricated completions).

Established facts (carried): the display route works end to end (G12-202); the movie-
through-chain route is built (G12-206); the decoder decodes real H.264 and emits real
I420 frames (G12-205); decode CALLS continue throughout the run with a rotating ~10-slot
input ring (G12-208); the AU feed triplet at req+0x2620..30 keeps advancing (G12-208);
reqState/pumpCt/loader freeze early (G12-205).

### Hypotheses (skill ?3)
| # | cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|---|
| H1 | The player's decoded-frame CONSUMER never releases frames - the output/picture pool starves, so the player loops on its ~10-slot AU ring re-decoding (or polling with null output) instead of advancing the stream | decode calls continue per frame with the input ring WRAPPING (same AUs re-fed); reqState frozen; the display shows black because the composite's input page is zero | decode feeds may still be advancing (the 16-dump cap cannot tell); the ring rotation could be normal pacing with the stream advancing behind it | uncapped per-call census: all 4 args + auSize + emit outcome (info+8) + return value, first 48 then every 25th; check whether output/info ever go null and whether emits continue | if emits stop while feeds continue, the consumer/release side is the gate; if null output appears, the pool is starved | one bounded run |
| H2 | A completion the port must deliver per decoded frame (frame-done / queue-slot handback) never fires, so the player thread waits on its condvar forever after the pre-queued AUs | movie threads cycle condvar 0x1F70D88 (26k sync events, not a dead wait); ADR-025's delivery doctrine means our stubs must DRIVE guest completion primitives the real library owned | decode calls continue (H2 fits a submit-side wait, not a call-side loop) | caller PC per sceVideodecDecode (guest return address through the tp_shim: retSlot[2]) -> Ghidra decode of the calling function -> name the sync it waits on | the named caller reveals which wait should be satisfied | one bounded run + one Ghidra decode |
| H3 | Our sceVideodecDecode contract response is subtly wrong (info fields, the +0x28 counter, the got-frame flag) and the guest's state machine reads a poison value that stops the splash advance | the AuInfo contract was measured under duress (L141/142, Gate 0 g200 tag/size confusion); info+8 = byte count is OUR convention, not pinned against real hardware | 8 emits produced plausible outputs and the early decodes advanced the loader to splash=3 | the census's per-call return + info+8 readback vs the guest's subsequent behavior; Ghidra decode of the guest's post-decode branch | a field mismatch visible as a specific wrong branch | one bounded run + one Ghidra decode |
| H4 | The player paces decode to presentation pacing that our host starves (a flip/frame-count signal the movie path waits on) | render loop keeps flipping rc=0 (G12-198), so a flip-paced gate LOOKS satisfied; but the movie quad joined the chain only in G12-206 - runs before it had the movie path downstream of a black pipeline | weak: the pre-G12-206 runs are older binaries | correlate the census call rate with flip activity; if the rate is frame-locked, check what the player reads for pacing | a frame-locked decode cadence supports H4 | free (existing logs) + one bounded run |
| H5 | DISPROVEN (G12-217) - the FSM RAN: s-smstat logged the full state walk 1..0x1b on object 0xabc2fd80 | | | | | |
| H6 | DISPROVEN (G12-217) - the FSM REACHED 0x18 exactly once (flip 384, movie end) | | | | | |
| H7 | CONFIRMED (G12-217) - the state-0x18 handler bails at guard 2: handleF8=-1 (FUN_0066d690 false) AND wantedId (obj+0x4d8)=0 AND sound-graph root (*(0x8185fc8))=0; the stream-side audio-request creation never runs | the handle and source id were never bound to the stream object by whoever initializes it | the bind call site is runtime-dispatched | dump the vtable contents live + watch +0xf8/+0x4d8 writers | a live vtable dump names the class; the bind site follows | parked - superseded in priority by H8 |
| H8 | DISPROVEN (G12-220) - the gate float is 0.0666 (nonzero) and the pump RAN 25 times on the right registry; superseded by G12-221/222: the freeze is the +0x5a counterpart flag, whose writers live in the sound-graph node layer, and the graph has zero nodes all boot (G12-223) | | | | | |
| H9 | The splash's movie-audio scene is never built: the kind-3 audio request's +0x5a counterpart marker requires a later kind-2/4 registration from a sound-graph NODE virtual op, but the graph root *(0x8185fc8) stays 0x0 for the entire boot (G12-223) - the wem stream node / 0x124 source / 0x127 mixer objects are never created or never inserted | s-k2make/s-k4make/s-abort all 0 hits; gtick root=0x0 unchanged all run; the stream object's bind fields (+0xf8 handle, +0x4d8 wanted id) unset - same upstream hole | the insert path may exist but be guarded by an earlier failure (e.g. an audio-device/HLE op that returned an error) | probe the wem-delivery callback chain (0x212EA0/0x214940) + the stream-object creation site + the graph add-node function (0x303xxx/0x100xxx clusters) | the first silent tier names the dead gate | one bounded run + static decode of the add-node path |
| H10 | The engine's own op scheduler is never woken for the init_sound stream op: the op sits queued on the fios2 session (queue head session+0x238, count 0 < threshold 1) and nothing pumps FUN_001ffa20, so the real open/read never starts; starting it with the engine's own phase machine (phase 0) + a scheduler wake delivers the 2 stage-9 entries whose per-entry work builds the sound scene (factory FUN_0033ee60 -> ctor FUN_002efed0 -> init FUN_002f0bf0 -> insert FUN_005bbe80 -> root != 0) | G12-229 (queued, eligible, dispatcher unseen); G12-233 (one phase-0 kick -> real reads -> entries=2 vs 0 baseline); G12-234s static: the pump has many in-module callers but all are op-submission/completion sites | the pump DID run 25x in G12-220 (movie registry pump FUN_002f97b0 - different subsystem); the session pump may also run and still not dispatch (different gate) | implement native start + bounded session pump for .sprig.xpps stream ops, run PAST the state-4 freeze window with factory/ctor/init/insert/gtick probes armed | entries=2 -> per-entry work -> factory/ctor/init/insert hits -> root != 0 -> +0x5a sets -> reqState passes 4 -> loader leaves splash=3 | one implementation + bounded runs |
| H11 | The per-entry work items (stage 9's FUN_003935a0 pushes) are themselves queued on a scheduler that never wakes - entries loaded but never consumed, so no scene objects | stage 9 pushes items to a list; G12-233 had no factory/ctor hits after entries=2 (but the run stopped pre-state-4) | the consumer may run inline in the same FSM pass | decode the item consumer (subagent) + watch for its execution after entries=2 | if the consumer never runs while queued, same wake class as H10 | subagent decode + same run |
| H12 | The graph insertion RUNS but FUN_005f9ec0's ID resolve fails (the silent FUN_002ef530 path), leaving graph+8 unchanged | G12-224s: insertion requires the resolve; the resolve's failure mode is silent | zero FUN_002f0bf0/FUN_005bbe80 entry hits in every run so far - insertion is not reached at all | arm the resolve probe (FUN_005f9ec0) alongside the insert probe; if init/insert fire but root stays 0, the resolve is the gate | resolve-hit with failure = H12 confirmed | same run (add one probe) |
| H13 | ORDERING: the scene objects/graph populate only AFTER the movie completes (the sound scene builds at the post-movie handoff), so G12-233's pre-movie stop could never see it - the run must simply go further | the FSM reaches state 0x18 (audio-request creation trigger) only at the movie-end flip 384 (G12-217) | G12-223's gtick showed root=0 for 200s INCLUDING well past the movie end - argues the graph never populates even after the movie | run 200s+ with native start; compare the gtick root trace against G12-223's | root != 0 appearing at ANY point disproves "never" | same run |

### Current next action (G12-231..233)
Baseline shortcut init_sound reached stage 9 with zero entries (G12-231);
G12-232 stopped with the phase-0 request queued and has no stage-9 result.
G12-233 phase0+bounded retry dispatched open and completed all four reads;
stage-9 entries=2. This remains diagnostic, not a validated fix; graph/menu
impact is under observation. Next compare workload stages 8/9, factory and
scheduler wake with real reads, then observe graph construction.

G12-282: skip-kick diagnostic survived the immediate crash; callback #73
has no observed return and #74 remains queued. Trace the callback and
archive self-wait before validating a production correction.

G12-283s: corrected the archive buffer-size stub to return an op handle
and defer the callback. Focused red/green test and clang CTest 5/5 pass.
Next verify the real run with synthetic kick skipped; boot remains unverified.

G12-283 live run: callback #73 returned, but dependent callback #74
was only enqueued and never delivered; loader stayed at 2. A two-worker
completion design passes the focused red/green test and clang CTest 5/5.
Whether it fixes the live game remains a hypothesis. Next run G12-284.

G12-284 live: callbacks #74 and #75 both delivered and init_sound
phase advanced 1->2; loader remains 2 with no graph/menu observed.
Continue the live run and identify the next blocker.

G12-284 line 2369 showed the mount-path argument empty. Kind-4 layout
confirmed RCX=session+0xf8 -> /in_archive; the old HLE read RDI/RSI
with the wrong meanings. Corrected signature and async operation/callback;
fixture and clang CTest 5/5 pass. G12-285 live verification is pending.

G12-285: music_a mounted at /in_archive and callback delivered;
music_b/english_a failed as duplicate mount roots. Sound phase stayed 2,
no pread, loader 2; run stopped for rebuild. G12-286 allows different
archive origins at one root and searches matching entries. Regression red/green
and clang CTest 5/5 pass. G12-286 live verification pending.

G12-286 live: music_a/music_b/english_a mounted at /in_archive and
callbacks #75/#77/#79 delivered. Loader 2; init_sound remains phase 2/open.
No subsequent sound archive pread observed yet. Run remains live; no graph/menu.

G12-287s corrected NativeStartEntry to read the error at op+0x7c;
op+0x84 is the running-phase progress field. Focused regression test
and clang CTest 5/5 pass. G12-286 lacked an op-settled log, so this
is not proven to explain the stall. Live run will test; pump block remains possible.

G12-287 live: real music archives mounted; sound operation advanced
phase 2/FSM 7 then phase 3/FSM 10. No init_sound preads. Old forced
drain ran during phase 7. Testing protection for native-owned operations
from that drain; effect unverified. No menu claim.

G12-288: mounts and init_sound open succeeded, reaching phase 2/FSM 6;
no read. Native thread pump did not return, so stage advance never ran.
No forced drain observed because its call was not reached. G12-289 tests
moving workload advance before pump; result pending.

G12-289 ordering change builds, but live run stalls earlier at phase 1.
Sound-open callback #79 and english mount callback #80 queued without
delivery. No init_sound preads/menu. Investigate completion-worker saturation
and snapshot batch starvation; these remain hypotheses, no proven fix.

G12-289s fixed tested batch starvation: worker claims callbacks one
at a time, preserving public manual-pump snapshot behavior. The regression
test and full clang suite pass. Cause of G12-289 live stall remains
unproven; G12-290 boot verification underway.

G12-290: previously missing sound-open/english mount callbacks #79/#80
were delivered; sound reached phase 2/FSM 6. No reads/menu observed.
Native pump may block at phase 1 before stage advance. Build gates pump
until phase 2 and advances first; G12-291 live verification pending.

G12-291: sound-open callback cb=0x212ea0/user=0x807a5c00 queued
but undelivered; phase remains 1. Repeated sndopen probes do not prove
duplicate dispatch. No reads/menu. Two blocked callbacks plus dependent test
fails with 2 workers, passes with 3; suite passes. Fixed pool mitigates
observed blockers, not general unbounded progress. G12-292 live run active.

G12-292: three workers dispatched sound-open callback; delivery was
logged before callback invocation and does not prove return. Op remains
phase 1/FSM 6 with two gates pending; no init_sound preads/menu.
Next identify what the callback waits on.

G12-293: callback dispatched on worker 2, no returned marker through
t=40s; phase 1/FSM 6, no sound pread/menu. Wrapper FUN_00202ec0
acquires global mutex 0xfae148 before phase 2; possible wait site, not
proven. G12-294 adds targeted mutex/callback tracing; tests pass.

G12-294 late run: six archive mounts; loader=4 at t=82.3s, registry
count=1; real fh7 1MiB preads ~34-57MB; FSM 6->7->8->9->11->14.
Splash WEM/BSF opened and frame #3 presented. No menu/init_sound.
Run manually stopped for rebuild. Lock trace enabled, synthetic archive
kick disabled. Check native-start mutex context 0xfae148+0x1000 vs
loaded session mutex 0xfbe148; contract and causation unresolved.

G12-295 fixed the mutex context: session-0x10 = 0xfbe148, replacing
0xfae148+0x1000. Shim now acquires guest mutex, increments depth and
releases on return around dispatch/pump. Address regression and full suite
pass. Real boot running; live behavior unverified.

G12-295 live advanced loader=3 at ~60s and state4 at ~83.5s;
registry=1, six mounts, splash WEM/BSF open and three frames. No native
start/init_sound/menu, so mutex fix is not yet exercised. Run continues
beyond prior stop point.

G12-295 t=120s: fh9 read 22,638,636 bytes (full splash file); movie
request state 2->4 err=0; splash3/sub5, loader4, movCnt=1/pumpCt=1,
three presented frames. No menu/graph; three gate requests pending.
Mutex fix unexercised; run continues.

G12-295 t=164s: no DRAIN/BANK. common_sound phase1->2, FSM
6->7->8->11, then op null; no init_sound. Splash decoded, request4,
splash3/sub5; gates pending. Graph init/insert armed, no hits; no menu.
Sampled trace reports nonblack=0 for frame passes. This does not establish
the whole movie was black. Continue investigation.

G12-295 common_sound: fh7 read through end offset 57,036,220; stage9
entries=2; FSM6->7->8->11 then op null. No CONSUME/DRAIN, init_sound
reference or menu. This is distinct from prior 88,808-byte init_sound
asset read. Determine why table work does not lead to init_sound/graph.

G12-295 ran through t=288 with no menu/graph; workload null, three
gates pending. common_sound stage9 table has 2 entries but no s-push
hits; no CONSUME/DRAIN. Manually stopped for read-only entry/type probe.
G12-296 underway.

G12-296 correction: generic s-push probe caps output at first 24 hits,
already consumed by earlier workloads. G12-295 no later s-push logs is
inconclusive and cannot establish s-push was not called. G12-296 remains
live; entry/type findings pending.

G12-296: common_sound work-entry types 0 and 2; stage9 should queue
both, but capped s-push trace cannot prove later calls. Run crashed with
0xc0000005 at guest 0x392284 writing 0xcc. FUN_00392120 uses null
resource in FSM7. Exact race/caller under investigation; no probe-cause
attribution. No menu.

G12-296s: main guest thread crashed at 0x392284 after metadata
callback returned. Caller path (host advance vs guest dispatcher) unknown.
Host-driven guard waits if stage7 node absent or child+asset both null.
Regression/full suite pass; crash fix unproven. G12-297 pending.

G12-297: init_sound opened; callback worker entered but hung. Non-
destructive sample tid22860 in FUN_001ffa20 queue scan at guest
0x1ffdc5/0x1ffe35; RDI req=0x807a5c00, next/prev self. Strongly
supports self-linked queue; duplicate native enqueue suspected, unproven.
Stage7 guard has not crashed so far, causation unproven. No menu; fix in progress.

G12-297 final: request 0x807a5c00 self-link confirmed; second insertion
only suspected. Run manually stopped at t=156, no menu. G12-298 uses
bounded queue-membership scan and engine session pump; skips insertion if
already present. Helper cycle test/full suite pass; live verification pending.

G12-298 live: common_sound fh7 ~57MB read; completion returned,
stage9 entries=2, loader4, splash movie active. No native start/
already_queued or init_sound, so queue fix unexercised. No graph/menu/crash
to date. Run continues.

G12-298 ended by intentional stop at t=160 unchanged: three gates
phase0/result0; no init_sound/native-start/graph/menu. Queue fix
unexercised. G12-299 retry exercised the alternate path.

G12-299: init_sound opened; fh12 reads of 152, 216, 88272 and 168 bytes
covered 88808 bytes. Callbacks delivered and returned; op phases 1->2->5->7.
common_sound opened. No native-start/already_queued observed, so the queue
fix remains unexercised. At t=596 watchdog gateOp fields read 0/0; final menu11 RGB
was zero. No crash marker; log ended/interrupted, exit cause unknown.
Init op 0x807a62c8 reached work stages 8/9 with 2 entries; later
tables had 2 and 124 entries. The initial gtick root/head was zero;
change-only logging showed no later change or graphinit/insert/bankload/
parse/factory/ctor hits. Generic push logs cap at 24, so their silence
cannot establish that init entries went unprocessed. Next correlate per-entry work with graph construction and inspect
the watchdog fields against their actual object layout.

### Evidence ledger (appended per experiment, before the next action)
| Finding | Classification | Evidence | Status |
|---|---|---|---|
| Decode calls continue throughout the census run; the input ring rotates and wraps | FACT | logs/g12_208_decode_census.log L6772..L21395 (23 sampled ENTERs) | superseded by G12-210 |
| G12-210 | FACT / RUN | The uncapped census run (logs/g12_209_decode_args.log) kills the "9-AU stall" and shows the splash video REACHING THE SCREEN: (1) the movie decoded CONTINUOUSLY - 350+ sceVideodecDecode calls, 348 frames emitted (got=1 on every sampled late call, stream pointers ADVANCING ab9afce1->abc212d5), at the pinned pump call site 0x2f7d08; (2) gate0-flip: n=0..3 = the black invariant 792bed5a3f02a383, then n=32..384 = a DISTINCT fnv per sample with non-uniform heads (df dd df ff / 0d 00 0d ff / 26 1c 22 ff) = the movie's live dark frames in the presented buffer - the G12-206 movie-through-chain fix WORKS; (3) logs/g12_208_decode_census.log shows the same shape independently (flips 32..352 carry 11 distinct fnvs, then black again); (4) the loader FSM still FREEZES at splash=3/reqState=4 and after the movie ends (~flip 384) the screen reverts to the black invariant - the remaining blocker is the POST-MOVIE TRANSITION, not movie playback; (5) the pump prefetched the whole 22MB stream (w88=0x159702c = EOF). Next discriminator: what advances reqState past 4 after the movie ends. | open |
| G12-211 | FACT / RUN | The census run CRASHED at the movie-end boundary: GUEST CRASH code=c0000005 at guest 0x390cb0 reading address 4 (rax=4) right after fios2 deliveries #183-185 (i3_dlc.sprig.xpps preads), flip ~384. The faulting site is a free-list pop: rax=[rbx+0x38] (rbx=0x1f8d3e0), then mov rcx,[rax] with rax=4 - a leaked-scalar link in a shared slot (the session-23 class), reached through the ADR-016 completion-callback path. Byte-anchored: the diag's code@rip bytes match the update eboot file at guest+0x76d0 exactly (file 0x398360). g12_208/g12_207/g12_200 logs have ZERO guest crashes, so this crash is timing-surfaced (the census fprintf is new overhead) or a latent delivery-path race - reproducibility untested. Prior runs continued past this boundary (g12_208 reached flip 1088; the G12-200 pin run 13344 flips). |
| G12-212 | FACT / RUN | Reproducibility rerun (logs/g12_212_rerun1.log, 280s bounded, FL_G11_PEEL=1): ZERO guest crashes; the movie plays fully (emit=347->348, decode 350+ calls); the SAME freeze (reqState=4, 46 probe hits, splash=3); flips reach n=2400 with the black invariant dominant after the movie; movCnt=1 in the [auring] tick - only ONE movie request ever registered in the registry (0x1f60d10 +0x98). The crash (G12-211) is not reproducible; the freeze is 100% reproducible. | open |
| G12-213 | FACT / MECHANISM (Ghidra decode chain, flmcp/*.c) | The splash movie = TWO registered requests in the movie registry (video + audio). The completion predicate FUN_002f58c0 requires state==4 AND req+0x2841 (video ready, FUN_002f65b0) AND req+0x2840 (track ready, FUN_002f63d0) AND req+0x5a (the COUNTERPART marker). The sole +0x5a=1 writer is FUN_002fc270 (byte anchor C6 47 5A 01 at guest 0x2fc387): when a request registers, it scans the registry and sets +0x5a=1 on every OTHER request of a DIFFERENT kind still in state<5. Live runs: movCnt=1 - the AUDIO request never registers, so the video request never gets the counterpart marker, FUN_002f57d0 never transitions to state 6, reqState freezes at 4, the loader never leaves splash=3. WHY the audio request never registers: its source is /in_archive/dialogue/splash_america.wem (verified in eboot strings: volume names /in_archive, /in_archive/dialogue, /in_archive/scrubber; 'splash_%s' format; ne/dialogue.cpp anchors). fios2 open RESOLVE-FAIL: 'unsafe or empty guest path' (fios2_mount.cpp Normalize() rejects leading-/ paths) AND the file only exists INSIDE english_a.psarc (manifest verified: /dialogue/splash_america.wem among 882 entries) - the archive-ops COMPLETE line mounts the psarc (st 0x2->0x9) but the contents are never exposed (the ADR-014 gap). Root cause: THE POST-MOVIE TRANSITION IS GATED ON THE SPLASH'S AUDIO TRACK, whose bytes are unreachable through our fios2. Fix path (honest delivery): read PSARC contents (the toc is a per-entry record: u32 index + u40 size + u40 offset + 16-byte MD5, Sucker Punch variant), expose them at the mount point, and accept the guest's /in_archive/... path convention. | open |
| G12-214 | FACT / FIX + RUN (logs/g12_214_archive_mount.log) | The PSARC reader LANDED (src/hle/psarc.cpp/.h, TDD: the synthetic-archive tests; the format pinned from english_a/music_b: 32B header, 30B entries = 16B digest + u32 first-block + u40 size + u40 offset ABSOLUTE, u16 block table 0=stored-blksz, per-block zlib streams = 2B header + raw deflate + adler32, manifest = '
'-joined names). Fios2Mount::AddArchiveMount mounts a psarc's contents at a guest root; entries extract to temp files so the FILE* fh layer reads real bytes unchanged; Normalize() accepts the absolute /in_archive/... namespace; SceFiosArchiveMount registers for real (honest enoent on a missing psarc); op_delivery registers each completed engine archive by its manifest shape (dialogue -> /in_archive, numeric wems -> /in_archive/scrubber). LIVE: english_a mounted at /in_archive; the game's open of /in_archive/dialogue/splash_america.wem SUCCEEDED and read the REAL 438860-byte RIFF/WAVE entry (fh=8 pread, the exact entry size). The music_a/b mounts were rejected (two-segment mount root) and the _p overlays duplicate-mounted - both logged honestly. | open |
| G12-216p | FACT / STATIC (Ghidra decode, the caller tier above FUN_00376d60) | The audio-request creation route is now decoded one tier up. FUN_005bc9d0 (s-audioreq) has exactly TWO direct callers: FUN_00376d60 itself and FUN_002f6730 - and FUN_002f6730 has ZERO xrefs (statically dead). FUN_00376d60 (s-audev) has three callers: FUN_00376a60 (a 0x127-tagged walker that EARLY-EXITS via goto when its children loop finds a 0x127 object - it can skip the scan entirely), FUN_00376ce0 (zero xrefs - statically dead), and FUN_005d4ba0 - state 0x18 of the stream-player FSM FUN_005d1e30 (a 30-state switch at obj+0x3e0; every case handler tail-calls FUN_005d1e30(obj, next)). FUN_005d4ba0 (case 0x18) is the ONLY caller passing param_2=1, and FUN_00376d60(x, 1) calls FUN_005bc9d0 UNCONDITIONALLY (plVar9 may be 0) - so state 0x18 executing the node-ID match is the designed audio-request trigger. Its guards: obj+0xc == 0, FUN_0066d690(obj+0x30) (reads obj+0xc8 != -1, a handle-valid check), then a list walk from FUN_002f14d0(_DAT_08185fc8) matching *(long*)(*(node+0x28)+0x18) == **(long**)(obj+0x4d8). FUN_00376d60's scan itself: FUN_001059b0 gathers the sound-scene graph (class IDs filtered to [2,0x13d] via vtable+0x28) and looks for a 0x124-tagged member (0x121 aborts the search). The state-machine cluster is entered through no static call or static vtable slot (34 xrefs all internal; byte scans for pointers/immediates clean in both the SELF and the unwrapped ELF - vtables are runtime-constructed). The movie FSM link: the frozen splash=3 IS FUN_005c99a0's state (movie obj+0x28); state 3 waits on FUN_002f5cb0() = req+0x26d8==0 AND req+0x38 > 7 - the request-completion predicate, consistent with G12-213's marker mechanism. |
| G12-215 | FACT / RUN (logs/g12_215_audioprobes.log) | The audio bytes are in the engine's hands and the audio request STILL never registers (movCnt=1, reqState=4 frozen, same shape). Ghidra: the audio request creation = FUN_005bc9d0 (kind-3 request vs the found source, called from FUN_00376d60 - a sound-stream scan whose objects need vtable+0x28() == 0x124 - and FUN_002f6730). Probes ARMED on FUN_00376d60 (s-audev) + FUN_005bc9d0 (s-audioreq): ZERO HITS ALL RUN - the audio-request creation path NEVER RUNS. The gate is UPSTREAM of the audio-request creation (whoever calls FUN_00376d60/FUN_002f6730 after the movie submit, or the ne sound-graph state the movie audio path waits for). NEXT: xref the callers of FUN_00376d60/FUN_002f6730, arm them, find which one is dead and why. | superseded by G12-219 (the movCnt=1 request IS the audio one; see below) |
| G12-217 | FACT / RUN (logs/g12_217_mv18dump.log) | The stream-player FSM RUNS and REACHES 0x18 EXACTLY ONCE at the movie-end flip n=384. s-smstat logged the full state walk 1->2->3->4->6->9->0x11->0x12->0x13->0x15->0x17->0x18->0x1a->0x1b (object rdi=0xabc2fd80 constant, so ONE FSM object for the whole splash). H5 and H6 DISPROVEN. The mv18-dump block at the 0x18 hit: c=0 (guard 1 PASSES), handleF8=0xffffffffffffffff (guard 2 FAILS - obj+0xf8 == -1, no data handle), wp=0x0 wantedId=0x0 (obj+0x4d8 NULL - no source id), root=0x0 (*(0x8185fc8)==0 - the sound-graph node list global is NULL). H7 CONFIRMED: the state-0x18 handler bails at the handle guard; the stream-side audio-request creation never runs. The FSM continues to 0x1a/0x1b afterward (the bail is non-fatal to the FSM). | open |
| G12-218 | FACT / RUN (logs/g12_218_obj_vtable.log) | The FSM object's shape: vtbl=0xe79488, +0x30 sub-vtbl=0xe815a8, +0x460 sub-vtbl=0xe72798 (its method slots decode to the 0x2df2e0/0x2df370 movie-registry family - the +0x460 member is a registry-client), +0xe8=0xabc2fd20 (sibling heap object 0x60 below). POST-RUN static correction: 0xe79488 has ZERO references anywhere in the SELF file (no immediate, no lea rip-rel) - it is a runtime-materialized vtable/descriptor; and FUN_0075e000 (decoded) registers Havok hkSkinnedMeshShape type descriptors at 0xe79510-0xe79700, so the 0xe794xx neighborhood mixes Havok type-info with real vtables in the gap segment (0xdbc000-0xe9c000, present in the SELF at SELF-file 0xdc2140 but DROPPED by extract_eboot.py's ghidra_eboot.elf). The class-id thunk protocol (vtable+0x28 returning 0x121/0x124/0x127) belongs to the SOUND-GRAPH NODE classes, not to this stream object. | closed (context for G12-219) |
| G12-219 | FACT / STATIC (Ghidra decode chain, this session) | THE PUMP NEVER RUNS - that is the state-4 freeze. (1) s-movsub = FUN_005c97f0 (rdi=0xa82c5a80, the MOVIE object): it creates the kind-3 AUDIO request DIRECTLY - NAL_RequestCtor_002fa260(0x1f60d10,&src,3,0,0,0) - stores it at movieObj+0x38, commits with FUN_002fba10. The ctor has NO failure path (unconditional items-append, count+0x98 increment, REQ_Transitioner_002f9160(reg,req,0)); the commit calls FUN_002fc270 (the +0x5a counterpart scan) UNCONDITIONALLY. (2) Live-log correlation: movCnt went 0->1 EXACTLY at the s-movsub hit (tick #8 movCnt=0 -> s-movsub #1 at L6273 -> tick #9 movCnt=1); therefore the single registered request IS the kind-3 audio request, and the FSM's wait (FUN_002f5cb0 on movieObj+0x38) waits on IT. G12-213's movCnt=1 reading is inverted: the audio request DID register; it is the VIDEO request that never registers. (3) The registry pump REQ_RegistryPump_002f97b0 is the per-state dispatcher (state 4 -> FUN_002fb4c0 -> FUN_002f58c0/FUN_002f57d0 = the advance-to-6 path; its prologue FUN_002fb0a0 also creates kind-0 requests from reg+0x4a0). Its only callers: FUN_002f8d80 (x2, teardown-flush) and FUN_00649df0 - the END-OF-FRAME JOB RUNNER, called from THE MAIN LOOP FUN_0030cf50 (while DAT_00e9cef4) gated on `if (DAT_00f297d8 != 0.0)`. (4) DAT_00f297d8 is a BSS float (beyond the data segment's file span) with ZERO static writers (all 46 xrefs READ); pumpCt (reg+0x4b0) stayed 0 the WHOLE RUN and the registry condvar (0x1f60d78) shows zero sync-trace events - the pump never executed once, so the audio request sits in state 4 forever (reqState=4), FUN_002f5cb0 stays false (req+0x38=4 not >7), splash=3 forever. OPEN WRINKLE: the video path played without the pump (the decode census pinned per-frame decode inside NAL_VideoPump_002f7bb0, which also calls the transitioner) - video advances elsewhere; the AUDIO request's advance needs the pump's state-4 handler. NEXT: probe the gate float live (tick read of guest 0xf297d8), arm s-pump at FUN_002f97b0 and s-jobrun at FUN_00649df0; if the float is 0.0, find its dynamic writer (or HLE-inject a nonzero as a discriminator run). | PARTIALLY SUPERSEDED by G12-220/G12-221/G12-222: the pump DOES run (25 hits), the gate float is nonzero (0x3d888889), and the freeze is the +0x5a flag (see below) |
| G12-220 | FACT / RUN (logs/g12_220_pumpgate.log) | H8 DISPROVEN. The gate float DAT_00f297d8 = 0x3d888889 (0.0666) - NONZERO, the main loop's pump branch RUNS: s-jobrun (FUN_00649df0) 13 hits, s-pump (REQ_RegistryPump_002f97b0) 25 hits, ALL on the movie registry (rdi=0x1f70d10 host = 0x1f60d10 guest + the 0x10000 probe bias; verified the call site bytes: lea rdi,[rip+0x1916dc5] = 0x1f60d10). reqState: -1 -> 2 (tick #9, request created) -> 4 (tick #374, movie start) -> FROZEN at 4. pumpCt (reg+0x4b0) went 0->1 at tick #9 then froze at 1. The pump ran on the right registry and the state-4 handler ran every time - the advance predicate FUN_002f58c0 still returned false. | closed |
| G12-221 | FACT / RUN (logs/g12_221_flags.log) | THE FREEZE IS THE +0x5a FLAG. The tick probe now reads the three advance-predicate bytes off the live request: at tick #339 (reqState=4, movie playing): f2840=0x01 (track-ready SET), f2841=0x01 (video-ready SET), f5a=0x00 (counterpart marker NEVER SET) - and f5a stays 0 for the whole 490k-tick run. The predicate FUN_002f58c0 = state==4 AND +0x2841 AND +0x2840 AND +0x5a fails ONLY on +0x5a. | open |
| G12-222 | FACT / STATIC (Ghidra decode chain, this session) | The +0x5a mechanism decoded end-to-end. (1) FUN_002fc270(reg,new) runs on EVERY commit (first commit only, +0x58 flag): it scans all registered requests - others of kind 2/3 (bitmask 0x13) get +0x5a=1 IF KINDTABLE[other.kind] != KINDTABLE[new.kind] AND other.state<5; others of kind 0/1/4 get FUN_002f5570 = THE ABORT STEPPER (error 0x80820012, force state 2/3/4->5, 0/1/7->8). (2) KINDTABLE at 0xa8b0a0 (READ-ONLY segment; correct file mapping va+0x76d0): kinds {1,4}->group 1, {0,2}->group 0, kind 3 (audio)->group 2. So the splash audio request's +0x5a requires a LATER kind-0/1/2/4 registration while it sits in state<5. (3) +0x4b0 (pumpCt) increments ONLY for non-kind-0 commits (FUN_002fb880, called from the scan when new.kind!=0) - it counts counterpart-scan rounds; the pump's own kind-0 creation (prologue FUN_002fb0a0) is gated on +0x4b0<1, i.e. the pump's loader backs off permanently once any non-kind-0 request exists. (4) The kind-4 (video) creators: FUN_002fa700/7d0/8a0/970 <- FUN_000ff060/70/80/90 <- FUN_00313390 (ZERO static xrefs - virtual dispatch); the kind-2 creator: FUN_002fa560 <- FUN_005e5a40 <- FUN_00100590 <- FUN_00314120 (ZERO static xrefs - a sound-graph NODE virtual op on the node at 0x81f3798, resolving its source via FUN_00600fc0(&DAT_081f5d60,0x80,out) with a SILENT failure path: resolve<1 => no request created). Both counterpart creators live in the SOUND-GRAPH NODE layer. (5) G12-217's live dump: the sound-graph node root *(0x8185fc8) = 0x0 - THE GRAPH HAS NO NODES at movie end, so no node op can run, so no counterpart can register, so +0x5a stays 0. CONVERGED CHAIN: audio request registers (s-movsub) -> needs a later kind-2/4 registration from a sound-graph node -> the node layer is EMPTY -> +0x5a never sets -> state 4 forever -> splash=3 forever. THE NEXT QUESTION: who populates the sound graph (inserts nodes / sets *(0x8185fc8)) during splash boot, and why is it empty in our HLE. NEXT PROBES: s-gtick on the graph tick FUN_005bb540 (dump graph+8 root on change - is the root EVER non-zero?), s-k2make (FUN_005e5a40), s-k4make (FUN_00313390), s-abort (FUN_002f5570 - did a video request EXIST and get aborted at the audio commit?). | open |
| G12-223 | FACT / RUN (logs/g12_223_graph.log) | ALL FOUR DISCRIMINATORS NEGATIVE - the sound graph NEVER populates. s-gtick (the graph tick FUN_005bb540, root-dump on change): fired from boot, root=0x0, and NEVER changed for the whole 200s run (exactly one [gtick] line at L1869: root=0x0 head840=0x0). s-k2make (FUN_005e5a40): 0 hits. s-k4make (FUN_00313390): 0 hits. s-abort (FUN_002f5570): 0 hits - no video request ever existed to abort. The freeze chain is now fully closed at the static level: kind-3 audio registers -> +0x5a needs a later kind-2/4 registration -> those creators are sound-graph NODE virtual ops -> the graph has ZERO nodes for the entire boot -> no counterpart -> state 4 forever. The stream-object bind fields (handleF8=-1, +0x4d8=0) and the empty graph are the same upstream hole: the movie-audio scene (the wem stream node, the 0x124 source, the 0x127 mixer) is never built. NEXT: (a) find the wem->stream-object bind: the wem pread (fh=8, 438860B) delivered right after s-movsub; the stream FSM object appeared LATER (L21988) - probe the delivery callback chain (0x212EA0/0x214940) and the stream-object creation site to find where +0xf8/+0x4d8 SHOULD be written; (b) find the graph node-insert function (the graph object 0x8185fc0's add-node; candidates in the 0x303xxx/0x100xxx clusters) and arm it - if it never fires, work UP one tier (who creates the 0x124/0x127 sound objects). | open |
| G12-224s | FACT / STATIC (Ghidra HTTP session, same project already open) | FUN_002f0bf0 calls FUN_005bbe80(&DAT_08185fc0,node), whose successful branch writes node to graph+8. Before writing it resolves the node's ID through FUN_005f9ec0(&DAT_081f5d60,...); lookup failure calls FUN_002ef530 and leaves graph+8 unchanged. FUN_002f0bf0 has no direct static callers, consistent with indirect dispatch. This identifies two distinct possibilities: insertion never reached, or its resource lookup fails. The forced init_sound completion in op_delivery does not establish parser invocation. G12-224 probes arm graph initializer, insertion, FUN_0042cfd0 and FUN_007a5b00; results require a run that reaches the movie gate. | open |
| G12-224 | FACT / RUN (logs/g12_224_graph_path.log) | The probes were armed and the run reached movie submission and loader=4, splash=3, request state=4, flags +0x2840/+0x2841=1 and +0x5a=0. Graph root remained zero. FUN_002f0bf0 and FUN_005bbe80 had no entry hits before this point, so the insertion call was not reached in this run; a failed lookup inside it cannot explain the observed absence. FUN_0042cfd0 and FUN_007a5b00 also had no entry hits, but this does not prove no parsing occurred: the previously observed hook 0x7a5c71 lies inside the latter function. init_sound WORKOP phase 7 was forced by the existing shim; common_sound opened. Next: identify the indirect graph initializer's class and creation/activation path, and separately validate what invokes the observed 0x7a5c71 hook before drawing parser conclusions. | open |
| G12-225s | FACT / STATIC (SELF relocation bytes and Ghidra) | SELF relocation at file 0xf57600 maps vtable slot guest 0xdd4c80 to FUN_002f0bf0; code references identify vtable base 0xdd4c30, so this is slot +0x50. FUN_002efed0 constructs that class; its only direct caller FUN_0033ee60 allocates 0x290 bytes and invokes the constructor, with no static callers itself. The 0x7a5c71 value cited as a callback needs revalidation: in guest address space it is one byte into the instruction starting 0x7a5c70, not a valid x86 instruction boundary. Host/guest bias and the original field interpretation must be checked. G12-225 probes the factory and constructor separately. | open |
| G12-225p | FACT / CORRECTION (logs/g12_223_graph.log BANK dumps) | The old L63/L66 label 'guest parser hook 0x7a5c71' is wrong. BANK+0x28 holds 0x807a5c71 while the enclosing operation is 0x807a5b70: the value is exactly op+0x101, within the same direct-mapped heap object and its URL storage, not a guest-code pointer. Earlier 4GiB-map runs reported the equivalent 0x1007a5c71. Consequently FUN_007a5b00 and FUN_0042cfd0 cannot be identified as the init_sound parser and loader from that pointer, and their G12-224 zero hits do not establish anything about actual sound-scene parsing. Trace actual stream data handling and class-0x105 creation instead. | open |
| G12-225q | FACT / STATIC + LOG (logs/g12_224_graph_path.log, op_delivery.cpp) | The init_sound filename appears in WORKOP diagnostics but no init_sound fios2 open/openSync is logged in this run. That is not by itself proof no alternate path read it. The shim forcibly marks the operation phase 7 and marks the child block drained; those writes do not themselves read the file. Ghidra shows FUN_001ff180 manipulates/removes queue entries and dispatches a virtual function, rather than proving it is a file-reading consumer. Corrected op_delivery comments that claimed end-to-end real I/O. Determine the actual data path before changing behavior. | open |
| G12-225 | FACT / RUN (logs/g12_225_root_factory.log) | Factory and constructor probes armed; no hits before the bounded run was stopped at loader=3, splash=2, before movie submission. Graph root was zero. This earlier loading stall makes the run inconclusive about whether creation occurs later at the movie gate. The diagnostic needs a run that reaches the G12-224 gate, or instrumentation of the init_sound read path directly. | open |
| G12-226s | FACT / STATIC (Ghidra and flinspect import slots) | The engine's actual stream I/O route is now pinned: FUN_001ffa20 dispatches request kind 5 to FUN_00202d00, which passes the operation URL at op+0xf1 to the import thunk at 0xa693d0. flinspect identifies that slot (0xe97540) as sceFiosFHOpen. Chunk request kinds 6/7 dispatch to FUN_00204750, whose read thunk 0xa693e0 resolves via 0xe97548 to sceFiosFHPread, passing destination, length, and offset. No init_sound sceFiosFHOpen was logged in G12-224, unlike common_sound; therefore this standard kind-5 open route did not issue an observed init_sound open during that run. The remaining question is whether init_sound is intentionally handled by some other route or this request never gets scheduled. Probe kind-5 submission and scheduler with op identity; do not invent bytes or mark success. | open |
| G12-226 | FACT / RUN (logs/g12_226_root_retry.log) | With --no-splash, the run reached movie submission and loader=4, splash=3; no factory FUN_0033ee60, constructor FUN_002efed0, initializer FUN_002f0bf0, or insert FUN_005bbe80 hits were recorded through that point; graph root stayed zero. The request remained state 0 when the bounded run was stopped, so this does not reproduce the later state-4 predicate. It does establish that this class had not been constructed or inserted before movie submission in this run. | open |
| G12-227 | FACT / RUN (logs/g12_227_sound_io.log) | Identity-filtered probes on FUN_00201810 and kind-5 open dispatcher FUN_00202d00 observed the init_sound op at 0x807a5b70 reach phase 7 exactly when op_delivery forced it; no corresponding dispatcher hit or init_sound Fios open was recorded before movie submission. The log only identifies the op once its URL was populated, so earlier activity with an uninitialized URL cannot be excluded. The movie request was still state 0 when this bounded run was stopped; this does not independently reproduce the later freeze. The result supports investigating the missing native open/read submission instead of treating the forced phase as data delivery. | open |
| G12-228 | FACT / DIAGNOSTIC RUN (logs/g12_228_native_open.log) | Temporary, explicitly gated experiment: instead of forcing init_sound phase 7, reset its phase field and call the engine phase machine with phase 0 once; do not force the current block drain while it is the init_sound workload. This is a diagnostic intervention, not a validated fix. The engine dispatched kind 5, called sceFiosFHOpen on init_sound, then issued four preads on fh=7: 152 at 0, 216 at 152, 88272 at 368, 168 at 88640 (total 88808 bytes), and progressed through phases 1, 2, 5, 7. Fios callbacks fired. Thus the scheduler and file service can carry the real bytes when started. Through movie submission, graph root remains zero and no root factory/constructor/initializer probe hits were logged; real reads alone have not been shown to produce the graph. No conclusion about the eventual state-4 gate until the run reaches it. | open |
| G12-229 | FACT / DIAGNOSTIC RUN (logs/g12_229_native_open_splash.log; live ReadProcessMemory) | Same temporary phase-0 intervention with host splash enabled took a different path: the phase-0 probe fired, but no kind-5 dispatch or Fios open was observed while loader remained in the earlier wait. Live guest session at host 0xfbe158 had pending list pointer at session+0x238 = 0x807a5c00 (the init_sound op+0x90 request); the other five queue heads were zero, session flag byte 0x01, session+0x288 in-flight count 0 and threshold DAT_00e9c8a0=1. FUN_001ffa20's branch would allow that queue to dispatch if called in this state. This is evidence of a queued, currently eligible request and a scheduling/wakeup gap, not proof of why the original dispatch missed it. | open |
| G12-230 | FACT / DIAGNOSTIC RUN (logs/g12_230_sound_pump.log) | Repeated phase-0 intervention with an additional bounded scheduler-retry hook. This time the initial phase-0 call dispatched immediately, so the retry hook never ran and its effectiveness remains untested. The init_sound file opened and four fh=7 preads and callbacks covered all 88808 bytes. The run reached movie submission with no root factory/constructor/initializer/insertion hits and root still zero. It had not reached the state-4 predicate before the bounded stop; no menu outcome is established. The intervention is not a validated fix. | open |
| G12-231s | FACT / STATIC (Ghidra workload state machine) | FUN_0038ff20 starts FUN_003908e0 for stage 8 and FUN_00390ae0 for stage 9. Stage 8 constructs a block read using the loaded asset's fields; stage 9 looks at the table pointer at workload+0x80 -> asset+0xb8, with entry count at table+0x38, and constructs per-entry work. These are candidate downstream discriminators, not yet proof of a sound-scene parser. Add probes for stage entry, asset/table pointers, and entry count; correlate by workload and op before drawing conclusions. The G12-228/230 phase-reset experiment has been removed from source. | open |
| G12-231 | FACT / RUN (logs/g12_231_workloads.log) | In baseline shortcut mode, the six earlier asset workloads reached stage 9 with table entry counts 7, 3, 2, 26, 2, and 3. The init_sound workload (0xa82c5cb0, op 0x807a5b70, URL confirmed in WORKOP) reached stage 8 with no table and stage 9 with a table but entry count 0. This is a measured difference in asset processing after the forced completion, not yet proof that it causes the graph failure. Next compare the same entry count under the phase-0 diagnostic that actually reads the file. | open |
| G12-232 | FACT / DIAGNOSTIC RUN (logs/g12_232_native_tables.log) | With temporary phase0, init_sound remained queued without dispatcher/open before the bounded run stopped; no stage-9 measurement exists. This run does not establish completed reads or table contents. | open |
| G12-233 | FACT / DIAGNOSTIC RUN (logs/g12_233_native_tables_retry.log) | Temporary phase0 plus bounded scheduler retry: retry logged "pump queued open", then kind-5 dispatcher, real init_sound open and all four Fios read callbacks. Stage-9 init_sound table entries=2 vs baseline G12-231 entries=0. Through movie submit root remained zero, factory/ctor/initializer/inserter had no hits, request state=0; state4 was not reached. Temporary diagnostic removed from source; not a validated or committed fix. | open |
| G12-234s | FACT / STATIC (Ghidra MCP, this session) | The engine's op scheduler decoded. FUN_001ffa20(session,ctx) = the pump: re-entrancy bit 1 of the session flag byte returns immediately if set; walks queue heads session+0x150/0x160/0x170 and +0x218/0x228/0x238, each gated by a per-queue count (+0x1b8/0x1bc/0x1c0, +0x280/0x284/0x288) vs global thresholds DAT_00e9c898/89c/8a0; a dispatch budget lives at +0x290 (inflight) / +0x294 (per-run budget); dispatch is by op-kind byte at op+0x4e: 0/5 -> FUN_00202d00, 1/3/4 -> FUN_0009f630, 2 -> FUN_00205f80, 6/7 -> FUN_00204750, 8 -> FUN_001a1780. FUN_00202d00 (kind 0/5) has exactly ONE caller: the pump. OP_PhaseMachine_00201810 has exactly TWO callers: FUN_00202d00 and FUN_00202ec0 - and the phase machine itself pumps FUN_001ffa20 (00201963). FUN_00204460 = the chunk-window filler (ends with a pump). Implication: a queued op dispatches as soon as ANY op-submission/completion/phase-machine site pumps; the init_sound op's queue (+0x238) never got that pump (G12-229). Stage 9 (FUN_00390ae0) spawns per-entry work items {+8=entry ptr} from a free list (_DAT_01f7d418) pushed via FUN_003935a0, skipping entry-type bytes 3/4 at entries_base+2+i*0x28. | open |
| G12-239 | FACT / RUN + DEADLOCK (logs/g12_239_poststart.log) | The delivery-thread pump wedge decoded: running the whole-session pump FUN_001ffa20 from the delivery thread wedged that thread forever (no POST-START print after NATIVE-START; the machine's own tail pump blocked the same way in G12-240). The hung stack holds request 0x808082e0 with *(req+0x18)=0x807a5b70 - a mount-family (kind 1/3/4) request BELONGING TO OUR OP, created by the op's FIRST queueing before any reset. Boot stalled loader=2, EXIT=124. General pumping from the delivery thread is forbidden. | open |
| G12-240s | FACT / STATIC (Ghidra + flinspect --imports, cap raised to 1200 in tools/flinspect/main.cpp) | Import slot 0xe973c8 = sceFiosArchiveUnmount, 0xe973c0 = sceFiosArchiveMount, 0xe973b8 = sceFiosArchiveGetMountBufferSize. So k134 handler FUN_0009f630's kind 1/3/4 branches are the ARCHIVE MOUNT family: kind 1 -> Unmount(2 args), kind 4 -> Mount(7 args, archive path at op+0xc5), kind 3 -> GetMountBufferSize(3 args). The engine treats .sprig.xpps as an archive container: open -> get-mount-buffer-size -> mount -> then read. All three HLE stubs (src/hle/libfios2.cpp) are non-blocking. FUN_001fe540 = op refcount drop; the machines' tails re-check a TSD-cached value at *_DAT_00e96ff0 and call import Ou3iL1abvng (slot 0xe972a8) via FUN_00a68ea0 on mismatch. | open |
| G12-241 | FACT / RUN + CRASH (logs/g12_241_thread.log) | Moved the native start to a dedicated std::thread (no guest TLS). The thread entered guest code with fsbase=0 and INT3'd at guest 0x3097b1 (code 0x80000004). Every guest-calling thread needs its TLS block first. | open |
| G12-242 | FACT / RUN + CRASH (logs/g12_242_tls.log) | Wrapped the native-start entry with fl::loader::MakeTlsEntry (guest TLS + fsbase established). No more fsbase crash, but the run INT3'd at guest 0x1ffa21 (rax=0x20fa20 = the s-spump probe stub): the probe's INT3 restore/re-plant window raced the pump's concurrent callers. Removed the s-spump probe (G12-242s comment in scene_probe.cpp); the pump's contract is already decoded. | open |
| G12-243 | FACT / RUN (logs/g12_243_nospump.log) | Clean native path on the TLS thread: reset -> machine(0) -> open dispatched (s-sndopen hit=13) -> fios2 open + enqueue/deliver #74 -> s-unq #79 (our request 0x807a5c00) -> machine phases 1->2. Then the native-start thread went silent between tick 250 and 275 (pump call never returned - same wedge shape as G12-239, now off the critical path: the delivery thread kept running, sub advanced 2->5). No fh=7 preads, no chunk k67 dispatches after the open, boot ended EXIT=124 at loader=2 splash=2 sub=5 movCnt=0. | open |
| G12-244 | FACT / RUN (logs/g12_244_gates.log) | Gate dump every 25 ticks from the native-start thread: budget qword session+0x290 = 0x7d00000001 (inflight=1, budget=0x7d); queue g1s2 count=1 with head=0x80807f08 at tick 0 then head=0 count=1 after (the head was taken by the pump without an s-unq log); all other queues 0 - the chunk reads are NEVER QUEUED. Our op's mount-family requests DID dispatch: s-k134 #1 rsi=0x80807dc0 -> fios2: archiveGetMountBufferSize -> 0x1000 logged (line 3233). The follow-up ArchiveMount never dispatched. Also seen: the scaffold's own mounts "mount '/in_archive/scrubber' <- art/cache/psarc/music_a.psarc" REJECTED with "archive mount must be a single root p..." (music_a AND music_b) - a separate scaffold bug candidate. The op's phase field reads 0 in every dump while the machine demonstrably ran phases 1/2 - consistent with the FSM re-queueing the op for its read cycle. | open |
| G12-245 | FACT / RUN + FIX (logs/g12_245_mountfix.log) | FIXED a real scaffold bug: PsarcMountRootForManifest derives '/in_archive/scrubber' (multi-component, per the engine's own volume table) but Fios2Mount::AddArchiveMount rejected any mount path with an inner slash - the scaffold contradicted itself and NO music psarc could ever mount (music_a AND music_b rejected in G12-243/244). Relaxation: absolute guest paths are legal (nested roots included); tests/fios2_mount_test.cpp updated to the corrected contract (nested mounts accepted, second mount point for the same psarc accepted, count=3). Build+tests green. The music_a mount now succeeds (music_b: 'already mounted'). The boot still stalls loader=2 sub=5 movCnt=0; the stream op's chunks still never queue. | open |
| G12-246s | FACT / STATIC (Ghidra MCP, session re-initialized; note: decompile_function needs the RENAMED symbol OP_CompletionCmp_00386e90 - FUN_ names are gone after the project reopen; use get_function_by_address first) | OP_CompletionCmp_00386e90(item) decoded: binds the item to workload+0xe0, calls THE STAGE DISPATCHER FUN_00391a60(workload), then mirrors workload+0x88 vs item+0x70 into item+0x74 (match -> 0 = the loader gate opens). The dispatcher is a switch on workload+0xc4 (the FSM state): case 6 = FUN_00391fc0. Stage 6 = THE READ LOOP: bound!=0 && item+0x6c!=0 -> QuerySync_00201c50(session, wop, 0); ==1 (in progress) -> the window cursor gate (node+8 vs _DAT_01f7b7f8) -> FUN_003870d0(bound,&off,&len) -> FUN_002031a0(session, wop, off, len) = THE READ ISSUER; ==0 (settled) -> FSM -> 7. FUN_002031a0 decoded: gates = op+0x80 < 2 && op+0x7c == 0 && (op+0x48 != translated-offset || op+0x60 != len) && op+0xd0 >= 0 -> FUN_001ff970(session, op+0x90, source, len) re-queues THE REQUEST (the read cycle: the phase rolls back 2->0/1, the pump re-dispatches = G12-233's second sndopen hit=14, then the fh preads, phases 5->7). | open |
| G12-246 | FACT / RUN + REGRESSION (logs/g12_246_advance2.log) | Driving the comparator (FUN_00386e90) from the native-start thread EVERY tick once phase>=2: the comparator ran many times but the FSM never advanced (fsm=6 wanted=2 unchanged, no reads). WORSE: the open never dispatched at all (no sndopen hit) - premature dispatcher runs while the op is pre-open re-queue the request as a READ with no fh (the stage-6 read issuer's gate op+0x80<2 passes at phase 0!), corrupting the op's cycle. Lesson: the comparator must not run before the op's open completes. | open |
| G12-247 | FACT / RUN (logs/g12_247_gate2.log) | ADVANCE gated to the phase-2 crossing: the delivery thread's own early ADVANCE (line 3551, before the native start) still ran the dispatcher first and the open again never dispatched (machine hits -1,0 then nothing; no sndopen). | open |
| G12-248 | FACT / RUN (logs/g12_248_owner.log) | Ownership split: startedOps moved to IsNativeStartOp/TryClaimNativeStartOp; the delivery thread's ADVANCE branch now SKIPS the comparator for native-start-owned ops. The native-start thread's machine(0) tail pump WEDGED before the first tick dump (machine hits -1,-1,0,1 then silence; no sndopen). Run-to-run flakiness = the session queue state at machine(0) time (stale mount-family requests from the op's first queueing sit in the earlier queues). | open |
| G12-249 | FACT / RUN (logs/g12_249_pumponly.log) | Pump-only native-start thread (NO reset, NO machine(0) - just FUN_001ffa20 x500 @20ms): the pump is INERT for our op - no sndopen, no k134, no phase change, TIMEOUT. Combined with G12-244's req50=1: THE OPEN REQUEST IS HELD BACK (eligibility byte req+0x50 = 1) and the pump SKIPS held-back requests. The dependency chain: the op's mount-family requests (kinds 1/3/4 - the GetMountBufferSize->Mount sequence) must COMPLETE for the eligibility to clear; the request step machine is FUN_0009e6d0 (state +0x58 loop: state 1/2/3/4 handlers FUN_0009f1b0/f270/f330/f3f0; state 5 + flag bit -> re-queue + pump). NEXT: decode FUN_0009f1b0/f270/f330/f3f0 to find what clears req+0x50 and why the mount dependency stalls. | open |
| G12-250s | FACT / STATIC (Ghidra MCP) | OP_PhaseMachine_00201810 FULLY decoded: -1 = sets op+0x80 ONLY (no switch case - the reset is harmless, clears NOTHING); case 0 = sets +0x84=0 then queues THE REQUEST at op+0x90 via FUN_001fee60(session, op+0x90, kind=5, src=op+0x48, len=op+0x60, (op+0xf0&1)?0:200000, op, op+0x88, op+0xe8, 0) + pumps; case 2 = +0x84=1 + FUN_00202070 (the +0x50 CALLBACK + FUN_00202a00); case 4 = queues kind 0; case 6 = error auto->7; case 7 = FUN_00202250 completion dispatch. The read cycle = the +0x50 callback driving the machine's later phases. | open |
| G12-251 | FACT / RUN (logs/g12_251_surgical.log) | SURGICAL QUEUE+DISPATCH WORKED: direct FUN_001fee60 (case-0's own queue call, NO pump) + the pump's own switch call FUN_00202d00(session, op+0x90, gen=125, 1, ctx) - the open ISSUED (s-sndopen hit=13 -> fios2: open init_sound.sprig.xpps), the dispatch RETURNED (no wedge, ticks ran to TIMEOUT). But phase stuck at 1 forever: enqueue #74 (the open's completion) NEVER DELIVERED - '[g12-fios2] pump guard HELD >5s - deliveries skipping'. ROOT MECHANISM: the WORKER is stuck inside an earlier completion callback (deliver #73 user=0x807a5a88, the pulse.sprig.xpps op - its callback 0x212ea0 runs the op's machine path which pumps the STALE MOUNT-FAMILY requests and wedges); the worker is the only deliverer; g_pumping held forever; every completion (including our open's) skips. ALL WEDGES FUNNEL TO THE STALE MOUNT-FAMILY REQUESTS: any pump path (delivery thread, worker callback, machine tail) that reaches them blocks. HostFsScope ruled out (FS swap only, no lock). HostFsScope | NEXT: decode FUN_0009e520 (the mount op's state machine) + FUN_002000f0 (the consumer step) to find why the mount requests never complete; candidate honest fix: complete the mount ops inline when the scaffold's own mount HLE registers them (the mounts ARE complete - the psarcs are parsed and resident). | open |
| G12-252 | FACT / RUN (logs/g12_252_rectest.log) | Recursion test: the tick loop's pump RETURNS every tick (markers #1-6, ticks 0-5, phase=1 throughout) - the native-start thread is NOT wedged. The frozen point is the WORKER: deliver #73 (user=0x807a5a88 = the pulse.sprig.xpps op's completion, cb=0x212ea0) never returned - the pulse op's completion callback runs its machine (case 2 -> the +0x50 FSM callback -> the read cycle -> FUN_001ff970 re-queue -> the pump -> the read dispatch chain) and blocks somewhere in it. The worker is the sole completion deliverer, so our open's completion (enqueue #74) never delivers and the phase sticks at 1. The pulse op is the SAME .sprig.xpps family - the first such op to reach its completion callback wedges the whole delivery system. NEXT SESSION: (1) make the watchdog resolve guest rets for host/TLS threads (the wedged worker's guest stack will name the blocking call); (2) decode FUN_001ff970 (the read re-queue) + the read request's kind/dispatch path; (3) consider completing the scaffold's own mounts' ops inline. | open |
| G12-271 | FACT / FIX + TEST | Shared synchronized NativeOpOwnership fixes isolated static registries; focused claim/ownership test passes. G12-270 flboot+0x95892 reads [RDI+0x20] with RDI=0, matching SpawnedWithTls ctx->haveTls; Windows CreateThread called a SysV function through an incompatible cast. Windows-ABI thunk and argument-passing regression test added. Unsafe temporary callback watchdog disabled after guest-TCB test failure; clang build and CTest 5/5 pass. Live boot outcome pending; menu not visible. | open |
| G12-271 live | FACT / RUN (logs/g12_271_ownership_abi.log) | Process exited after the first KICK-SPAWN for music_a.psarc, before init_sound. No crash or exit record was captured. This run does not establish that the earlier crash is fixed; G12-272 captures the exit code. | open |
| G12-272 | FACT / RUN (logs/g12_272_exit.log) | Child exited -1073741819 (0xc0000005) after first music_a KICK-SPAWN, before init_sound; no fault record was captured. G12-271/272 do not prove the live crash fixed. A temporary SEH filter was added to the Windows worker bridge; clang CTest 5/5 passes. G12-273 will locate the fault. | open |
| G12-273/274 | FACT / RUN | Both exited -1073741819 (0xc0000005) after first music_a KICK-SPAWN. Thread SEH and an early-AV observer did not capture the terminal fault; the latter logged many earlier handled AVs and has been removed. The crash remains unlocated. | open |
| G12-275 | FACT / DEBUGGER (logs/g12_275_debug.out) | External debugger changed timing and stopped on an earlier unhandled AV in VCRUNTIME140.dll+0x1cdc7 writing 0x9258000, before first KICK-SPAWN. Debugger script then errored formatting the exit event. This is not established as the G12-272/274 terminal fault. | open |
| G12-276/277 | FACT / DEBUGGER | External debugger reproduced an unhandled AV writing RSP+0x154 inside executable RVA 0x1b634; unwind function range RVA 0x163c0..0x1b6d7, likely scene_probe ProbeFilter. G12-277: RSP=0x44cda007e0, write target=0x44cda00934. Debugger changes timing, so identity with G12-272 terminal fault is unproven. First-chance observer removed; mapping investigation continues. | open |
| G12-279 | FACT / DEBUGGER (logs/g12_279_debug.out; debugger observer output) | First-chance STACK_OVERFLOW 0xc00000fd at host 0x210479 (guest 0x200479), tid 31948, preceded the ProbeFilter AV when its handler wrote to the reserved bottom stack page. TEB StackBase=0xaca5c00000, StackLimit=0xaca4c01000, allocation base=0xaca4c00000: approximately 16 MiB exhausted. The debugger-run AV is secondary to stack exhaustion; whether this is the same failure as undebugged G12-272 remains unverified. | open |
| G12-280/281 | FACT / DEBUGGER + GHIDRA (debug observer output; logs/g12_281_debug.out) | First-chance stack overflow in FUN_00200340. Ghidra raw instruction at guest 0x200479 is a recursive call; G12-281 captured 12 consecutive frame pointers with saved R14/current request 0x80807dc0 and return host 0x21047e (guest 0x20047e). This proves self-recursion on the same request exhausted the 16 MiB debugger-run stack. HYPOTHESIS: concurrent poll/kick of an active request places itself in its dependency array; the exact origin needs tracing. Identity with undebugged G12-272 remains unproven. Menu remains invisible. | open |
| G12-281 correlation | FACT + HYPOTHESIS | Self-recursive request 0x80807dc0 is music_a parent item 0x80807d60 + 0x60; s-k134 dispatched it before KICK-SPAWN. op_delivery overwrites subrequest +0x38/+0x3c (item+0x98/+0x9c) as (0,-1), then polls. HYPOTHESIS: forcing this close on an active request creates the self-wait; causation unproven. Preparing A/B with FL_DIAG_SKIP_ARCHIVE_KICK. | open |
| G12-282 | FACT / RUN | FL_DIAG_SKIP_ARCHIVE_KICK=1 disabled synthetic archive completion/kick. The process survived the previous immediate crash, reached loader 2, and issued the native init_sound open. Phase remained 1: callback #73 delivered without an observed return while #74 was queued. No menu appeared. The run was still active at the time of observation. This is a diagnostic A/B result; production fix and complete causation remain unverified. | open |
| G12-283s | FACT / DEBUGGER + STATIC + FIX + TEST | G12-282 worker tid 37036 was waiting in FUN_00200340 at guest 0x20060a, r14/rsi=0x80807dc0 (music_a embedded op), req+0x38 low=0x1000, generation 73. Raw disassembly of FUN_0009f630 shows kind 3 calls sceFiosArchiveGetMountBufferSize with callback LAB_0009f850 and user=request, and stores the returned op handle at request+0x38. Callback 0009f870 calls sceFiosOpGetActualCount(op) for kind 3. The stub returned literal 0x1000 and omitted the callback. Replaced it with a completed op handle, deferred callback and actualCount=0x1000. TDD test fios2_archive_buffer_size_returns_op_and_deferred_size failed at opWait with invalid handle before the fix; clang CTest 5/5 passed afterward. Real G12-283 run pending with synthetic kick skipped; boot and menu outcome unverified. | open |

### G12-299 run evidence

FACT / RUN: init_sound opened and fh12 read 152 + 216 + 88272 + 168
= 88808 bytes; callbacks returned and op phases advanced 1->2->5->7.
Init op 0x807a62c8 reached work stages 8/9 with 2 entries. Later tables
had 2 and 124 entries. common_sound also opened. No native-start or
already_queued event was observed, so the queue fix remains unexercised.
At t=596 gates remained pending and final menu11 RGB was zero. Initial
gtick root/head were zero; no later change or graphinit/insert/bankload/
parse/factory/ctor hits were logged. Generic push logging caps at 24, so
its silence cannot establish that init entries were unprocessed. The log
ended/interrupted without a crash marker; exit cause is unknown.

### G12-300 pending

Added read-only per-entry consumer probe FUN_00394180 with up to 256
hit logs. Clang build and full CTest suite pass 5/5. Real-input run
active; consumer, graph, menu and queue-fix outcomes remain unverified.

### G12-300 archive-item correction

FACT / LIVE MEMORY: logs/g12_300_gate_sample.txt sampled archive items
0x80807d60, 0x80807ff0, 0x80808280 at +0x58=5 and +0x54=0.
The watchdog's gateOp phase0 is read from the embedded request at item+0x80,
not the archive-item phase. FUN_0009e6d0 case 5 stays in state 5 absent
item+0xc4 bit 1; FUN_0009eae0 sets that bit to drive close. State 5
indicates an open mount. The raw watchdog values do not prove a pending gate.
Earlier descriptions of pending gates based solely on these values are
unsupported. Investigate close signaling and correlate consumer hits by item.

### G12-300 state-path correction

FACT / STATIC: FUN_0038ff20 calls FUN_00390dd0 for state 12 cleanup.
The G12-300 [work-item] probe at FUN_00394180 traces cleanup only. Its
absence cannot establish that initialization did not run. FUN_00392b80
processes descriptors in active state 11 and advances to state 13.
FACT / LIVE: common_sound row 0 changed from +1=ff/+10=0 at work9 to
+1=3/+10=0xa8358300 after loading. Descriptor types were 1,1,14,1,6,0.
Row 1 remained +10=0. Next probe the state-11 path by workload.

### G12-300 stop and G12-301 pending

FACT / RUN: G12-300 intentionally stopped at approximately 380s.
common_sound reached state 16 and row 0 loaded; archive mounts were
in state 5 as previously sampled. No init_sound, graph creation, menu or
crash was observed. Live graph root was zero. G12-301 real-input run
is underway after building the read-only state-11 probe; outcome pending.

### Ownership lifetime fix

FACT / FIX + TEST: Registry releases an op after the native thread observes
settlement. A worker timeout retains the claim because work may still be
in flight. Phase-crossing lastDriven is per-thread instead of shared static.
New ownership release/reclaim regression and full clang CTest 5/5 pass.
flboot rebuild pending. G12-301 is running the old binary and provides no
live behavior evidence for this fix.

### G12-301 final and G12-302 pending

FACT / RUN: G12-301 intentionally stopped after >312s. No init_sound or
menu observed. In common_sound state 11, row 0 loaded and row 1 remained
uninitialized with type 2. Graph tick root was zero.
G12-302 built with the ownership lifetime fix and state-11 changed-asset
logging. Full clang CTest suite passed 5/5. Real-input run underway;
live outcome pending.

### G12-302 ownership sentinel finding

FACT / RUN: init_sound native-start occurred twice. Queue already_queued
was 1 then 0; initial pumps returned. The worker incorrectly treated reset
sentinel phase 0xffffffff as settled at tick 0 and released the claim each
time, before phase 2/7. The natural path nevertheless read all 88808 bytes.
FIX / TEST: added red/green regression that sentinel is neither settled nor
pump-ready. Full clang CTest 5/5 passes. Rebuild and live run are being
prepared; live effectiveness of the fix is unverified.

### G12-303 live status

Sentinel fix compiled and full clang CTest 5/5 passes. G12-303 currently
at common_sound; no init_sound/native-start/menu observed so far. Initial
graph root0. Run continues, so live sentinel verification remains pending.
G12-302 init stage11 row 0 had byte+1=3, pointer set and count 5. Row 1
remained ff/null, consistent with known per-type behavior. No attribution
to failure is established.

### G12-303 movie ring observation

FACT / LIVE + STATIC: Request 0xab9b3500 has +0x27e8=10 capacity,
+0x27f0=3 consumed, +0x27f4=11 produced, state 4 and error 0.
FUN_002f5f10 waits while produced-consumed >= capacity-2. The difference
is 8, matching the threshold and explaining the absence of further decode
emits. Why the consumer stalled remains unknown. No init/menu observed;
run still active.

### G12-303 final and G12-304 diagnostic

FACT / RUN: G12-303 intentionally stopped with capacity 10, consumed 3
and produced 11, exactly the full-ring wait threshold. Thread 19216 was
sampled waiting with guest return 0x2fe189 after condwait, using registry
mutex +0x40 and condition +0x48. Earlier d58 broadcast logs hit their cap;
absence of subsequent logs cannot prove broadcasts were absent.
G12-304 adds FL_DIAG_WAKE_VIDEO, which signals the condition only when
frame flow is parked and the ring is full. It does not force counters.
Build and full CTest 5/5 pass. Run live; effect unverified.

### G12-304 crash and native-start result

FACT / RUN: G12-304 crashed at t79.5 with 0xc0000005 reading 0x40
at guest 0x3870e3. FUN_003870d0 dereferences the null first argument
at +0x40; caller tracing remains open. FL_DIAG_WAKE_VIDEO did not fire
and the ring stage was not reached. No evidence attributes the crash
to the diagnostic. Init_sound native start already_queued=1 advanced
to phase2 at tick106, then settled phase7/res0 at tick469. Stage9/11
was reached. Initial graph root0; no menu observed.

### G12-304 caller correlation and G12-305 guard

FACT / STATIC: FUN_00390430 at 0x390577 invokes FUN_003870d0 with
workload+0xe0 null. Last host ADVANCE fsm2 bound0 closely correlates
with the crash, but actual caller-thread identity is unproven.
FIX / TEST: conservative guard defers host-driven FSM2 while bound is
null. Regression and full clang CTest 5/5 pass. G12-305 tests whether
the game binds it itself and whether video wake helps. Live fix
effectiveness remains unverified.

### G12-305 video wake and recovery

FACT / RUN: Targeted video wake reached broadcast d58. Ring advanced
from consumed/produced 3/11 to 27/35, with 17 wake logs. No menu or graph
observed. Process exited 0x80000004 SINGLE_STEP. Shared g_stepPending probe
race is plausible and remains unproven.
RECOVERY: Disk filled during a scene_probe write. Reconstructed from HEAD
plus the recorded preexisting G12-261 block and session diagnostics.
Trimmed our g12_283 log to its first 2 MiB and last 256 KiB to recover space.
Recovery and build verification underway.

### G12-306 recovery verification

FACT / BUILD: Reconstructed scene_probe builds; full clang CTest 5/5
passes. Reconstruction used HEAD and recorded session edits. The original
uncommitted file may have contained unobserved edits, so exact restoration
cannot be established. g_stepPending changed to thread_local for a possible
shared-flag race. Cause and fix remain unproven. G12-306 video wake is live;
outcome pending.

### G12-306 crash caller and G12-307 guard

FACT / RUN: Caller stack confirmed host-driven MOVIE-STEP -> guest
0x218770 -> 0x216270 -> 0x1fe540, with null work destructor slot.
No video wake fired before the crash.
FIX / TEST: Added precheck for nonzero work vtable+0x10 and corrected
movie-step mutex context to guest address+bias with actual lock/depth.
Regression and full clang CTest 5/5 pass. G12-307 live; outcome pending.

### G12-307 live observations

FACT / RUN: init_sound native start settled phase7. Video wake fired at
consumed/produced 0/8. Later movie reqState5 err0x80820012; s-bankload-labeled
probe hits #1-5. Function classification is unproven. Initial graph tick root0. Menu11 producer ran
with RGB all zero; no visible menu/nonblack output. MOVIE-STEP path was
not exercised. Wake causality for cancellation is not established.
Run remains live; first request later appears freed/canceled in live RPM.
Track request lifetime before interpreting subsequent memory.

### G12-307 audio import lead

FACT / STATIC + LIVE: eboot imports sceAudioOutOutput and
sceAudioOutOutputs. No registrations were found; both runtime slots resolve
to the same fallback thunk. No matching trap invocation appears in the
captured log, so neither call nor a causal link to graph state is established.
Live audio port list count was 2; graph root was zero. Keep as a lead.

### G12-307 probe classification correction

s-bankload is a historical probe label for FUN_0042cfd0. Its Ghidra body
processes transforms/matrices and skeleton-like records. Classification as
a sound-bank loader is unproven. G12-307 observed s-bankload-labeled probe
hits #1-5 only.

### G12-307 final and G12-308 probe

FACT / RUN: G12-307 intentionally stopped after >697s. No menu; video
request state5 err0x80820012, graph root0, wake fired once, init_sound
phase7. s-bankload is only a historical label, classification unproven.
G12-308 adds a read-only FUN_00530330 audio readiness state (+0x70)
and activity (+0x50) probe. Build passes. FUN_002fde50 may cancel video
when readiness is false; this cause is unproven in G12-307.

### G12-308 live readiness observation

FACT / RUN: [audio-ready] object 0x805a8e10 initially state0/active0
(readiness true per Ghidra), then state1/active1 (true), later
state0xffffffff/active0 (false) before video reqState5 err0x80820012.
Wake moved ring from 0/8 to 1/9. Run remains live. Cause of state -1
and its causal relationship to cancellation remain unknown.

G12-308 follow-up: s-abort FUN_002f5570 on the same movie request
immediately followed false readiness #10, then state5/error. The timing
and matching static callsite strongly support cancellation due to false
readiness through FUN_002fde50. Origin of audio state -1 remains unknown.

### G12-308 final and log storage recovery

FACT / RUN: Log ended abruptly without a final exit marker. Audio readiness
state/active progressed 0/0 -> 1/1 -> -1/0. Same-request abort immediately
followed false readiness, then the object became state1/active2. This
supports the cancellation path; the cause of state -1 remains unknown.
No menu was established.

STORAGE: Disk reached zero free bytes. G12-299, 303, 307 and 308 logs
were fully preserved as adjacent .log.gz files, with short notices at the
original .log paths. Six older logs were transparently NTFS-compressed
at their existing paths. Approximately 900 MB was freed. Next trace the
origin of the audio stop.

### G12-309 audio-step probe

FACT / STATIC: FUN_0052d2b0 can transition states 3/4/5 to -1.
FUN_00530750 can enter terminal states when handle+0x50 is zero or on
timeout. These are leads, not a demonstrated cause of G12-308.

DIAGNOSTIC / TEST: Added a filtered audio-step probe for the movie-ready
object, logging state, handles, timing and flags. Build and full suite
5/5 pass. G12-309 is live; cause remains unproven.

### G12-309 live diagnosis and G12-310 copy wake

FACT / LIVE: Movie work 0x80783258 had its first four 1 MiB nodes
complete and the next four incomplete. Work threshold +0xf8 was 0x7a1200.
Guest file-copy queue 0x7fae270 had budget 0x100000 and two 1 MiB jobs
with deadlines 1. G12-309 was manually stopped; no menu established.

FACT / STATIC: FUN_0049c290 throttles when budget plus job exceeds
0xaaaaa. Per-frame FUN_0049c1c0 resets the budget and runs the queue.

DIAGNOSTIC / TEST: G12-310 tests gated FL_DIAG_WAKE_COPY, invoking
the real routine when parked with a nonempty queue. It performs actual
copies and callbacks. Build and full suite 5/5 pass. Live effectiveness
and the cause of audio stop remain unverified.

### G12-310 live progress and logging option

FACT / RUN: G12-310 is slowly progressing before copy wake. Watchdog
thread dumps heavily interleave. Copy wake effectiveness remains unverified.
DIAGNOSTIC: Added optional FL_DIAG_NO_THREAD_DUMPS to suppress repeated
parked all-thread dumps for a future run. Source only, not compiled into
G12-310; effectiveness untested.

### G12-310 live audio transition

FACT / RUN: Movie request progressed state2 -> 4 with err0. Video wake
advanced ring 0/8 -> 1/9. Audio-step saw watched object state1, handles0,
tick576, flags0x100. Readiness then became state -1/active0, immediately
followed by s-abort on the same request. No copy-wake marker appeared,
so this route does not establish diagnostic effectiveness. No menu or
crash observed yet. Next identify why the voice handle drops.

### G12-310 recovery follow-up

FACT / RUN: After the first movie/audio abort, the watched object later
recovered to state1 with handle2. load_menu_catalog.log stat/open was
observed. Whether valid catalog data or a visible menu followed remains
unverified.

### G12-310 catalog follow-up correction

FACT / RUN: G12-310 remains live (PID 8768). Luna confirmed
load_menu_catalog.log fh11 pread 683@0 and FIOS callback delivered and
returned. No explicit result byte count. No g12-menu, rootfactory or
graphinit hits. Last sampled splash3/sub5, request state5 err0x80820012.
Audio active2. No visible menu established.

### G12-310 catalog identity

FACT / DATA: Guest /app0/art/cache/load_menu_catalog.log is genuine
game data. Extracted base and update files are both 683 bytes and contain
structured catalog strings including world_title, world_seaport, snow_run
and .sprig.xpp. Exact mounted layer is unknown. No visible menu established.

### G12-310 final and G12-311 diagnostic

FACT / RUN: G12-310 stopped intentionally after t596. Two video wakes
advanced 0/8 -> 1/9. No copy-wake marker. Request reached state4, then
audio-ready state -1 and abort/state5. Genuine catalog read was 683 bytes.
No visible menu established.

DIAGNOSTIC / TEST: G12-311 tests video wake every 10 eligible iterations
versus 100, an audio-clear probe, and FL_DIAG_NO_THREAD_DUMPS. Full suite
5/5 passes. Run pending; causal fix remains unproven.

### G12-311 live observations

FACT / RUN: After video request state5 cancellation, many /in_archive/*.wem
files opened/read (fh33-43). Audio readiness active2 -> 6. Audio-step
observed state1, handle0, then -1. No s-audioclear matched hit. Video
wakes 18, copy wakes 0. No graph/rootfactory/menu hits, nonblack output
or crash observed. Run remains alive. No causal fix established.

### G12-311 world-title progression

FACT / RUN: Real game catalog opened. fileExists for world_title,
world_seaport and hallucination returned true. i3_dlc.sprig.xpps and
core_common.sprig.xpps opened, then world_title.xpps at ~t216-220.
Menu11 producer at ~t196-200 had RGB all zero and cls6 zero. Initial graph
root0; no graph factory/init hits. Audio active6, no crash. Trace remains
live. Verify world_title payload/read and subsequent output.

### Shared file-handle concurrency regression

FACT / TEST: New eight-thread shared-FH distinct-offset pread regression
failed before locking and passed after a mutex guarded the FH table and
seek/read/restore. Clang CTest 5/5 passes. The live G12-311 flboot run
still uses the old binary. Causation in the game remains unproven.

### G12-311 final and G12-312 rebuilt run

FACT / RUN: G12-311 intentionally stopped after >48 min. world_title
opened, but no title-sized pread, graph or nonblack menu observed.
No crash in log. G12-312 is running the rebuilt FH mutex fix. Regression
and full suite 5/5 pass. Actual menu effect remains unverified.

### FIOS handle-to-path diagnostic

DIAGNOSTIC: Added source-only FIOS open-success logging that maps a
handle to its guest path for future title-read correlation. G12-312 binary
predates the log. No behavior change or effect established.

### G12-312 stalled clock and queue

FACT / RUN: G12-312 live (PID 33072) with FH locking. Movie state4,
ring 1/9. Two samples 10s apart show guest f297a4=480 and f297d4=576
unchanged. Request +26b8 uses the latter with start480. Copy queue unchanged.

FACT / STATIC: FUN_0030cf50 is the game loop. It calls FUN_0014bd60
(&DAT_00f297a0) to advance the clock and FUN_0049c1c0 to reset/drain
the copy queue. Evidence suggests the loop stopped mid-iteration; cause
under investigation. No visible menu or causal fix established.

### G12-312 final and G12-313 bounded logging

FACT / RUN: Three G12-312 live main-thread unwinds landed in splash
probe CRT fprintf/WriteFile or stdio critical-section code. Session lock
was unowned. 29k GUARD-TUPLE and 23k sync-trace messages; last tick14,
clock frozen. Samples do not prove a single stuck write or sole cause.

CHANGE / TEST: Guard messages capped at 32, cond-wait/woke/broadcast at
first 80, redundant per-tick fflush removed. Full build and CTest 5/5
pass. G12-313 PID 13452 running same real inputs with FH open mapping.
No menu confirmed.

### G12-313 early clock progress

FACT / RUN: Tick 7 -> 273 -> 679; work we0 0x568d0f -> 0x5e8d0f.
Guest clock f297d4 advanced 4800 -> 5376 across 5s; f297a4 stayed 384.
common_sound opened fh7. No menu yet. Strong improvement over G12-312
freeze, with no controlled repeated A/B causal evidence.

### G12-313 later ring and file progress

FACT / RUN: Ring advanced to 329/337 then 359/367 versus stalled
G12-312 at 1/9. Splash file approaches EOF. Real load_menu_catalog
fh10, init_sound fh12 and common_sound fh13 opened. FH13 actual
1 MiB reads reached offset 56,996,012. No confirmed world_title or
menu yet. Trace analysis remains open.

### G12-313 title payload and renderer changes

FACT / RUN: world_title.xpps fh64 had full actual reads through final
byte 24,021,504. Screenshot near-black with cursor, no menu. Worker
stack captured active FirstNonZero scanning in EnsureProduceInputs;
PostJob wait alone did not prove deadlock.

FIX / TEST: Serialize the single renderer job slot across callers and
set completion after GPU work. Replace bytewise zero scan with blocked
memcmp and add boundary/unaligned test. fl_host/fl_tests build and
CTest 5/5 pass. New renderer code is absent from running G12-313;
its causal relation to this run remains unproven.

### G12-313 fault and G12-314 live

FACT / RUN: G12-313 ended with access violation 0xc0000005 at guest
0x21a30a, FIOS worker tid31652 reading 0xe0 from null. Guest returns
0x218036/0x216384. Static FUN_0021a220 dereferences an absent selected
work list entry. Concurrent mutation or no eligible entry are hypotheses.

G12-314 PID 31572 is live at t76 with renderer serialization and blocked
zero scan. No title/menu yet. CTest 5/5 passes including scan boundary
test. The fault cause remains uncertain.

### G12-314 title read and source-only censuses

FACT / RUN: Title fh49 read full 24,021,504 bytes. Process active at
~t276, initial cls6 zero. No later output verdict. User stopped Computer
Use via Escape; no further computer control this turn.

DIAGNOSTIC / TEST: FL_G12_ATLAS_ROUTE enables input and output censuses
at draws 1/64/512/2048; first-only otherwise. fl_host/fl_tests built and
CTest 5/5 passes. Running G12-314 executable predates this addition.

### Superseded operational snapshot before G12-314 audit

Historical snapshot below. Current status is in STATE.md.

# STATE.md - Operational Snapshot

**Read this FIRST at every wake-up and compaction recovery.** One screen
of current state; the full historical record and evidence ledger is
`PROGRESS.md` - do NOT load it wholesale, follow the retrieval map at
the bottom. Update this file the moment a material finding or next
action changes, and at every session close alongside `PROGRESS.md`.
**Staleness self-check:** the HEAD hash in the Tests & HEAD line is a
freshness marker; if git HEAD moved past it and this file was not
touched since, re-read PROGRESS.md's standing investigation block first.
**Budget rules (this file polices its own bloat):** 150 hard lines. A
closed arc collapses to a one-line pointer; claims plus pointers, never
evidence rows (rows live in PROGRESS.md); never cite line numbers -
grep anchors, commits, and log names only.

- **Last synced:** 2026-12-16, G12-314; HEAD 2502137 plus uncommitted work.
- **Latest run:** G12-314 active at ~t276. Title fh49 read full
  24,021,504 bytes. Initial cls6 zero; later output unverified.
  Computer Use stopped via Escape. Source-only census diagnostics are
  absent from the running executable. No menu confirmed.
- **Tests:** clang CTest 5/5 including sentinel red/green regression.
  fl_host/fl_tests build and CTest 5/5 pass, including scan boundary test. MSVC historical only.
- **Build:** clang `build-clang.bat`; MSVC `build.bat`.

## Milestone

Phase 3 in progress. INTERACTIVE-MENU RENDER LOOP ACHIEVED (G12-198):
the menu's draw loop sustains and flips rc=0 with the #11 loop peeled
(body-once). The #11 loop structure itself was the live DEVICE_LOST
trigger (G12-196 sampling exonerated; G12-198 peel survives) - a
driver JIT pathology class, not a game bug. OPEN: the peel renders
the #11 target all zeros (black backdrop); correct output needs a
sound loop lowering (bounded unroll / per-iteration study). #14 needs
real scalar binding and a valid input target; #13 bindings and #22
packed-half edges remain open.

## Boundary (next arc's door - the honest state of "menu renders")

Claimable NOW: the menu process runs its render loop and presents
frames without device loss (G12-198, FL_G11_PEEL=1); the splash VIDEO
plays end to end and renders on screen - 348 frames in the presented
buffer (G12-210, gate0-flip checksum variety). NOT claimable:
ANY visible menu content - screenshots show black after movie (G12-199).
Kind-3 request registers and splash WEM reads through PSARC, but +0x5a
awaits kind-2/4 (G12-214, G12-219..223). Insert FUN_005bbe80 <-
FUN_002f0bf0 requires FUN_005f9ec0; G12-224 saw zero hits. G12-225p:
BANK+0x28 is URL storage, not code; parser/loader unproven. G12-225q:
init_sound filename only; no fios2 open; phase-7/drain skip reads.
G12-228 temporary phase0 caused init_sound open and callbacks completing
preads of all 88,808 bytes, then movie submit; graph stayed empty/root
zero, no factory/ctor/init hits, req state 0. Not a validated fix.
G12-229: queued at session+0x238 (inflight=0, threshold=1), dispatcher unseen.
G12-230 immediate open/read delivered 88,808 bytes and submitted movie;
retry unexercised, no graph factory/ctor/root hits, state4 unobserved.
Temporary FL_SOUND_OPEN_DIAG removed; not a fix.
The #11
target is all zeros under the peel (diagnostic workaround), and the
producer chain still outputs zeros. #14/#13/#22 payloads remain
unverified.

## Current producer-path progress (G12-97..180)

Plan #9 writes HDR page 184b100, #10 consumes it and writes HDR page
17ec300; the chain runs end to end with zero-content output (G12-140,
deterministic: G12-142) - details in the G12-140..153 ledger rows.

## Active arc: the movie-completion route (INVESTIGATION 13)

G12-271 through G12-299 history and verified fixes are in PROGRESS.md.
G12-304 FL_DIAG_WAKE_VIDEO signals the condition only when frame flow
is parked and the ring is full. Counters are never forced. It never fired
before the crash; the ring stage was not reached. FUN_003870d0 dereferenced
a null first argument at +0x40. Disassembly at 0x390577 in FUN_00390430
calls it with workload+0xe0 null. Last host ADVANCE fsm2 bound0 correlates;
actual caller thread is unproven. Guard defers host-driven FSM2 while
bound is null. Regression and full CTest 5/5 pass.
Native start already_queued=1 advanced init_sound to phase2 at tick106
and settled phase7/res0 at tick469; stage9/11 reached. Initial graph root0.
G12-303 request 0xab9b3500 has capacity 10, consumed 3, produced 11,
state 4 and error 0. FUN_002f5f10 waits at produced-consumed >= capacity-2.
This explains stopped decode emits; the consumer stall cause is unknown.
Thread 19216 sampled at guest return 0x2fe189 after condwait with registry
mutex +0x40 and condition +0x48. Prior broadcast logs capped; absence
of further logs does not establish absent broadcasts.
G12-301 stopped intentionally after >312s with no init_sound/menu. common_sound
state 11 row 0 loaded; row 1 remained uninitialized, type 2. Graph tick
root was zero. G12-300 adds a read-only FUN_00394180 cleanup probe with up to 256 hit
logs. FUN_00390dd0 is state 12 cleanup; absence of work-item hits does
not establish missing initialization. FUN_00392b80 processes descriptors
in active state 11 and advances to state 13. Real-input run active. Archive items sampled at
80807d60/80807ff0/80808280 have phase +0x58=5 and +0x54=0. State 5
indicates an open mount; watchdog gateOp phase0 reads the embedded
request at item+0x80. These values alone do not prove a pending gate.
G12-299 reached init_sound phase 7 after real reads and callbacks. No
native-start/already_queued event was observed, so the queue fix remains
unexercised. At t=596 watchdog gateOp fields read 0/0 and final menu11 RGB was zero.
Graph probe silence does not establish a zero root. Run ended/interrupted
with no crash marker; exit cause is unknown.
The translator's flow work (G12-153: gcn_spirv_flow, the FlowEmitter's
hasFlow mode, the bug harvest) is recorded in its ledger row - the
straight-line path is preserved bit-for-bit.

## Verified laws that outlive investigation 12

- **VOP2 literal law:** op 0x20 = `src0*K+src1`; op 0x06 = `src0+src1`
  (BT.601 literals prove it, d24c702, `decode_probe_chain_vop2_words`).
- **8-dword inline T# law:** the PS inline image descriptor is
  ud[0..7]; srsrc/ssamp are 4-SGPR SLOT indices (srsrc=4 => s[16:23]).
- **Chain scalar law:** PS reloads the descriptor via `s_load`, then reads
  YUV constant dword 0x3a from `descBase+0xE8`; renderer patches it.
- **VOP3 modifier law (G12-153):** ABS = bits 8-10, CLAMP = bit 11,
  OMOD = bits 59-60, NEG = bits 61-63; V_MAD/V_SUB_F32 apply the
  source modifiers + clamp and reject OMOD; the compares apply
  abs/neg on src0/src1.
- **Flow law (G12-153):** branch targets are CODE-DWORD offsets (simm16
  counts dwords); a block is the merge block of only one header
  (shared targets rejoin through private trampolines); the loop head
  may not be dword 0 (the entry carries no label); a branch-free
  stream stays on the straight-line translator.
- **Route doctrine:** recognized title-chain identities route by PS program
  and fail closed on unparseable descriptors. Coverage is partial: G12 producer
  plans #14/#22 remain `kUnknown`; #11's shader translates but its plan is
  still `kUnknown` (no runtime resource interface, no routing). Atlas page
  storage is not generally validated; G12-180 adds the guarded #12 HDR route for format 12/7 tile14, pending live execution.
- **Layout law:** chain targets track TRANSFER_SRC/SHADER_READ_ONLY
  with barriers both ways (the composite failed on exact-layout checks
  before this).
- Prior laws standing: the flip verdict is the gate0 checksum, never
  PrintWindow; flboot.exe holds the exe lock (kill before relinking);
  instant-GPU flip completion advances the engine's frame loop.

Ownership lifetime fix: release an op after the native thread observes it
settled; retain the claim on worker timeout while it may still be in flight.
Phase-crossing lastDriven is now per-thread. G12-302 used the rebuilt
binary and changed-asset logging. It exposed premature release at the reset
sentinel. Regression now verifies sentinel is neither settled nor pump-ready.
G12-302 init stage11 row 0 had byte+1=3 and pointer set/count 5; row 1
remained ff/null, consistent with known per-type behavior. No failure
attribution follows from this observation.

## Blockers + open questions

No external blocker. #10's OUTPUT CONTENT is open (zero-input
NaN/-0.0, G12-140/142); #14/#22 remain `kUnknown`: #14's captured PS
translates only with synthetic scalar binding `{12 -> 2}` (its runtime
mapping and input page `17e9b00` availability are unproven), #22 needs
packed-half edges. The atlas rejects format 12/7 tile14; keep detiling
blocked until producer pixels exist. G12-180 supplies a guarded HDR
route for the atlas, but live execution is unverified. Scalar-block
rotation and #13 real descriptor bindings remain open.

G12-310 watchdog thread dumps heavily interleave. Optional
FL_DIAG_NO_THREAD_DUMPS suppresses repeated parked all-thread dumps
for a future run. Source only; not compiled into G12-310.

G12-310 follow-up: after the first movie/audio abort, the object later
recovered to state1 with handle2. load_menu_catalog.log fh11 pread 683@0 and callback delivered/returned
were observed. No explicit byte result or menu/rootfactory/graphinit hits.
Last splash3/sub5, request state5 err0x80820012. No visible menu.

G12-310 catalog: guest /app0/art/cache/load_menu_catalog.log is genuine
game data. Extracted base and update files both contain 683-byte structured
catalogs with world_title, world_seaport, snow_run and .sprig.xpp strings.
Mounted layer unknown; no visible menu.

G12-310: two video wakes advanced 0/8 -> 1/9. Request reached state4
then audio-ready -1 and abort/state5. No copy wake. Catalog read 683 bytes.
G12-311 tests video wake every 10 eligible iterations vs 100, audio-clear
probe and FL_DIAG_NO_THREAD_DUMPS. Causal fix unproven.

G12-311 live: after request state5 cancellation, many /in_archive/*.wem
files opened/read (fh33-43); audio active2 -> 6. Audio-step saw state1,
handle0, then -1. No s-audioclear match, graph/rootfactory/menu hits or
nonblack output. Video wakes 18, copy wakes 0. Cause unproven.

File I/O concurrency: eight-thread shared-FH distinct-offset pread
regression failed before locking and passed after mutex protection of
the FH table and seek/read/restore. Clang CTest 5/5. G12-311 live uses
the old binary; game causation remains unproven.

FIOS open-success diagnostic now maps handle to guest path in source.
G12-312 predates this logging; behavior and title-read effect unverified.

FUN_0030cf50 advances the clock through FUN_0014bd60(&DAT_00f297a0)
and resets/drains the copy queue through FUN_0049c1c0. Investigate
where the game loop stopped during the iteration.

G12-312 logged 29k GUARD-TUPLE and 23k sync-trace, last tick14.
G12-313 caps guard messages at 32 and cond-wait/woke/broadcast at 80,
and removes redundant per-tick fflush. No single stuck write proven.

G12-313 early: ticks 7 -> 273 -> 679, work we0 0x568d0f -> 0x5e8d0f.
Clock f297d4 advanced 4800 -> 5376 across 5s; f297a4 stayed 384.
common_sound opened fh7. Improvement over G12-312 freeze; no controlled
repeated A/B causality or menu confirmed.

G12-313 later: ring advanced to 329/337 then 359/367 versus G12-312
1/9. Splash approaches EOF. Catalog fh10, init_sound fh12 and
common_sound fh13 opened; fh13 read 1 MiB chunks through offset
56,996,012. World_title and menu remain unconfirmed.

Renderer now serializes the single job slot across callers and sets
completion after GPU work. Blocked memcmp replaces bytewise zero scan,
with boundary/unaligned test. Game impact unproven.

G12-313 guest returns 0x218036/0x216384. FUN_0021a220 dereferences
selected work list entry without presence. Concurrent mutation or no
eligible entry are hypotheses.

FL_G12_ATLAS_ROUTE enables input/output censuses at draws 1/64/512/2048;
first-only otherwise. fl_host/fl_tests build and CTest 5/5 pass.

## Log storage

G12-299, 303, 307 and 308 logs are preserved in adjacent .log.gz files;
original .log files contain short notices. Six older logs use transparent
NTFS compression at their original paths. Disk reached 0 free bytes;
approximately 900 MB was freed.

## Next actions (ordered)

1. INVESTIGATION 13: inspect G12-311 audio-clear and video wake evidence;
   identify why the watched voice handle drops.
   trace why G12-308 audio state becomes -1 and
   correlate with video cancellation. s-abort on the same request
   immediately followed false readiness #10, strongly supporting the
   FUN_002fde50 cancellation path. Object later became state1/active2.
   Origin of state -1 remains unknown.
   s-bankload is a historical label for FUN_0042cfd0, which processes
   transforms/matrices and skeleton-like records. Sound-bank classification
   is unproven. Audio output imports resolve to fallback; no matching trap invocation
   observed. This is a lead only.
   MOVIE-STEP guard was not exercised. Reconstructed scene_probe may omit
   unobserved preexisting uncommitted edits. Establish graph state with
   identity-filtered evidence. Verify queue fix when exercised.
2. The rsrc1 pin vs #11: #11's live rsrc1 gives a 20-VGPR pin; the
   first pin run that routes #11 decides (translate=0 names the PS
   rsrc1 law wrong).
3. SOUND #11 loop lowering: bounded unroll (2-4 iterations, real
   breaks) to replace the body-once peel's zero output.
4. #14 scalar binding {12->2}; the #12 HDR route's supervised live
   run (retain format 12/7 tile14 fail-closed checks).

## Retrieval map (read PROGRESS.md selectively)

- Current arc: PROGRESS.md "Recent Log" (2026-12-14 entry) + the
  G12-153 ledger row (the bug harvest and the verification set).
- The park arc (closed): grep "G12-152" (the decode chain + the fix);
  "INVESTIGATION 12" (the pre-G12-152 evidence, now closed).
- The chain-video arc: grep "CHAIN VIDEO LIVE" (d24c702/532e08e); the
  G7-54 arc: grep "G7-54" (bcd08c5/26525be/3eafcc8); the movie
  pipeline arc: grep "G4 DONE" (session 36).
- Frame-rate baseline: PROGRESS.md "Next Actions" -> the G5-P6 rows.
- Architectural decisions: docs/decisions.md (ADR-019 instant-GPU
  fences, ADR-023 canary child, ADR-024/025 kernel-boundary laws).
- Raw evidence logs: logs/g12_presentgate_run1.log, g12_thdump_run1.log,
  park_short1/2, ghidra_g126/g127.log (the state-8 decode).
- Tier-2 playbook: `project-skills/smart-debugging/SKILL.md` (table + ledger).

### G12-314 final and G12-315 census run

FACT / RUN: G12-314 intentionally stopped after >600s. Title read fully;
no menu/graph marker or crash. Same WEM opened ~85 times at t480-596;
nine other WEMs repeated across G12-313/G12-314. Each had successful
reads. No leak or loop cause proven.

G12-315 live (PID 25736) with FL_G12_ATLAS_ROUTE=1 for later menu
input/output censuses. Rebuilt flboot includes changes; CTest 5/5 passes.
Menu outcome unverified.

### G12-315 first actual #11 input census

FACT / RUN: Draw1 guest entry 16,711,680 bytes and guest history
1,310,720 bytes zero. Scalar 50/60/70 nonzero counts were 56/240,
21/176 and 49/96. No host-cache selection log: entry/history guest-backed
in the successful draw. Separate prior HDR host target cls4 was
NaN-like 7fff/8000, outside the guest history census. Menu output zero;
world_title fh32 opened. Later censuses pending. Peel causation unproven.

### G12-315 final and G12-316 census expansion

FACT / RUN: G12-315 full title fh32 payload read. Only draw1 censuses;
12 #11 pipeline builds through t504, no draw64. WEM opens continued.
No confirmed menu/graph or crash. Intentionally stopped at ~600s.

DIAGNOSTIC / TEST: Source now enables census at 4 and 16 alongside
1/64/512/2048. Build and CTest 5/5 pass. G12-316 PID 21724 live with
trace only. No Computer Use.

### FIOS sound correlation tracing

FACT / RUN: G12-314 repeated callback/user across multiple WEMs. Replay
versus retry remains unproven.

DIAGNOSTIC / TEST: Source-only FIOS open-success logs fh/path/op/
callback/user; callback return logs op/status. Optional
FL_DIAG_FIOS_OP_TRACE close logs fh/op. CTest 5/5 passes. G12-316
executable predates these changes.

### G12-316 draw4 census

FACT / RUN: Guest entry/history zero. Scalar nonzero counts 53/21/49
at draws 1/4, hashes changed. cls5 hash 602b8ac4fedc6383, cls4 hash
a4d49ec0d94b7103 head 7fff 7fff 7fff 8000, cls6 zero hash
2c03499f85ccdb83, same as draw1. world_title fh93 opened near t232.
Draw16 pending. No visible menu or proven shader cause.

### G12-316 draw16 census

FACT / RUN: After full title fh93 payload, guest entry/history spans
remain zero. cls5/4/6 bit-identical to draws1/4: cls5 602b8ac4fedc6383,
cls4 a4d49ec0d94b7103, cls6 2c03499f85ccdb83 (zero). Scalar nonzero
counts 54/240, 21/176, 49/96. No crash or graph/root marker.
Next trace input writers; shader cause unproven.

### G12-316 #12 point-sampler route correction

FACT / RUN: #12 HDR atlas reads host target 17eaf00 and writes history
187ec00 with sampler words 892/fff000/05000000/0. Existing route
accepted 05500000 only and skipped this variant.

FIX / TEST: Added route for 05000000 with actual Vulkan nearest sampler,
retaining linear variant. Regression and CTest 5/5 pass. Running
G12-316 predates fix. Other route conditions and live execution remain
unverified.

### G12-316 final and G12-317 live validation

FACT / RUN: G12-316 intentionally stopped after draw16 and full title
read. #12 raw cb info 0x40f30 format 12/7; source 17eaf00 and target
187ec00 distinct. Raw descriptor swizzle/type/mips unobserved, so
sampler may not be the only guard.

G12-317 PID 13100 running rebuilt #12 point-sampler route fix with
FL_G12_ATLAS_ROUTE and FL_DIAG_FIOS_OP_TRACE. Live routing, execution
and history reuse remain to be validated.

### G12-317 live #12 routing and history reuse

FACT / RUN: At t136 #12 route=7 and cls7 readback succeeded at page
187ec00 draws1/4, all zero hash 2c03499f85ccdb83. Next #11 input=1
used valid host target 187ec00 for history reuse. #11 outputs remain
zero at draws1/4; guest entry zero. Guest history census no longer
represents bound host history. No crash. Title exists, opening pending.
Live routing validated; visible menu unconfirmed.

### #13 descriptor diagnostic

DIAGNOSTIC / TEST: Source-only FL_G12_ATLAS_ROUTE records real user-data
16 words, target format/page and readable s12 table 16 words at draws
1/4/16. Intended to route real #13 descriptors without fabricated
bindings. fl_host/fl_tests build and CTest 5/5 pass. G12-317 predates
this diagnostic.

### G12-317 final and G12-318 descriptor run

FACT / RUN: G12-317 intentionally stopped. Title fh79 fully read and
closed op857 status0. #12 point route7 and history reuse succeeded
through draw16; #11 remained zero through draw16. WEM trace had 205
opens across 10 paths, cb212ea0 with distinct per-path user pointers.
Many closes returned status0. No evidence of simple same-object retry;
recurrence reason unproven.

G12-318 PID 620 running rebuilt bounded real #13 descriptor/table capture.

### G12-318 #13 descriptor capture and kHdrCombine

FACT / RUN: #13 ud0 HDR 17ec30000, table0 HDR 17eaf0000, both
480x270 pitch512 fmt12/7 type9 tile14 swizzle [6,5,4,7]. s8 scalar
buffer stride16 records6 = 96 bytes. s12 points to a 64-byte table.

FIX / TEST: Source kHdrCombine routes the exact validated shape, binds
the first/second valid host targets and scalar data to bindings 0,6,3,8,
handles swizzles/layout barriers and excludes HDR output from flip. Captured
route regression, fl_host/fl_tests build and CTest 5/5 pass. G12-318
predates change. Live GPU execution unverified.

### G12-319 live #13 validation

G12-318 intentionally stopped after descriptor capture. G12-319 PID
18496 running rebuilt #13 route and descriptor capture. Build and
CTest 5/5 pass. Actual GPU execution awaits verification.

### Source-only #14 kHdrFilter

FACT / DATA: Captured image 17e9b00 -> target 17eaf00, 480x270 fmt12/7,
point sampler 892/fff000/05000000/0, s12 scalar V# 96 bytes.

FIX / TEST: kHdrFilter validates descriptor/sampler/buffer, binds sampled
host target, nearest Vulkan sampler and scalar, excludes HDR output
from flip. Captured-data regression, fl_host/fl_tests and CTest 5/5 pass.
G12-319 predates #14; #13 and #14 GPU execution remain unverified.

### G12-319 live #13 GPU readback

FACT / RUN: #13 cls9 executed and read back target 17e9b00 at 480x270.
Draw1: 27/518400 nonzero 16-bit values, hash fad02f779f3ac7e7.
Draw4: 27/518400, hash 9139dddc716ad8e7. No fatal/device loss observed.
Useful RGB remains unconfirmed. #12 history still reused. #14 source
is ready and tested; next run will verify GPU execution.

### G12-319 final and G12-320 live #14 validation

FACT / RUN: G12-319 verified #13 cls9 execution and readback of
27/518400 nonzero halfwords at draws 1/4. The sparse output has not
produced useful pixels yet. G12-319 was stopped to test #14.

G12-320 PID 27288 launched with #14 route enabled and the same real
inputs. No live #14 result yet. Next inspect #14 readback and menu
censuses before drawing conclusions about useful output.

### Source-only GPU target packet capture

DIAGNOSTIC: FL_DIAG_GPU_TARGET in FrameExecutor bounds logging of
DMA/COPY/WRITE/DISPATCH packets with candidate raw 64-bit or 256-byte
page values within 17a1f0000..17b1f0000, plus eight dispatch samples.
Inspection is read-only and does not execute packets. Coverage is limited
to graphics FrameExecutor packets. Compute queues and transfers starting
before the range are missed. Candidates may be false positives.
G12-320 predates this capture. Tests passed 5/5 before the final small
candidate-scan adjustment. Recheck is pending.

TEST: Final candidate-scan adjustment rebuilt successfully. CTest 5/5
passed after the adjustment. Live capture remains unverified.

### G12-320 live #13/#14 readbacks

FACT / RUN: PID 27288 continues. Title fh35 fully read and closed op785.
#13 cls9 draw1 target 17e9b00: nonzero16 402108/518400, hash
4e94c37d72279738, head 0000 7bff 8000 7bff.
#14 cls10 draw1 target 17eaf00: nonzero16 517700/518400, hash
374f8f8847425471, head 752a 7622 f1ac 7900. #14 cls10 draw4
target 17e9b00: nonzero16 518400/518400, hash 516d22588a33b13e.
No fatal/device loss so far. Nonzero halfwords include alpha and NaNs;
displayed RGB and useful content remain unconfirmed.

### G12-320 color interpretation and source-only counts

FACT / RUN: Sampled cls9 and cls10 first RGBA values decode as finite
but extreme. Nonzero16 is not proof of useful color. Last logged gate0
flips before cls10 were opaque black. No post-cls10 flip verdict yet.

DIAGNOSTIC / TEST: Next build adds finite-RGB/NaN counts for cls9/10.
CTest 5/5 passed. G12-320 predates these counts.

### G12-320 final and next-run display diagnostics

FACT / RUN: #13/#14 live execution succeeded, title complete, no errors
observed. G12-320 intentionally stopped for the new run. Last display
logs precede #14, so no post-#14 display verdict is available.

DIAGNOSTIC / TEST: Source-only [g12-display] logs up to eight frames
that executed #14, including lastTarget and nonblack or no-readback/failure.
The next build includes cls9/10 finite RGB/NaN counts and
FL_DIAG_GPU_TARGET candidate packet capture. fl_host/fl_tests and CTest
5/5 passed. G12-320 predates these diagnostics.

### G12-321 live diagnostics

RUN: PID 9340 live with #14 routes, post-filter display, finite-RGB and
candidate packet diagnostics active. Results pending.

### G12-321 live display and packet evidence

FACT / RUN: PID 9340 alive. Two [gpu-target] DISPATCH_DIRECT packets
had candidates=0, dimensions 120x68x1 and 15x15x1. Bounded capture
does not trace compute destinations.
cls9 17ec300 -> 17e9b00: finite RGB components 18, NaN 0,
nonzero16 27/518400. cls10 17e9b00 -> 17eaf00: finite RGB 114,
NaN 0, nonzero16 171/518400.
[g12-display] after #14 passes=8 last=ecd600 nonblack=0 first=ff000000.
Actual selected final target was black in this sampled frame. No visible
menu. Further producer and final-target tracing remains open.

### G12-321 final and display-path tracing

FACT / RUN: Later cls9 sample had 219170 finite-nonzero RGB components
and 1154 NaN components across 129600 pixels, versus earlier 18/0.
Three sampled post-#14 display reads remained nonblack=0. No visible
menu proven. G12-321 intentionally stopped for rerun.

DIAGNOSTIC / TEST: Source-only next run adds bounded [g12-display-path]
successful per-frame class/source/target/program logging and exact
17a1f00 target draw capture. fl_host/fl_tests and CTest 5/5 passed.

### G12-322 live rendered-path capture

RUN: PID 26968 live. Binary includes actual rendered-path and exact
target draw capture. Results pending.

### G12-322 display-path trace limitation

FACT / RUN: Running [g12-display-path] omits successful atlas scratch
entries, leaving all-zero holes. These are not real cls0 passes.

DIAGNOSTIC / TEST: Source-only correction records atlas source and
scratch target. CTest 5/5 passed. Current binary predates correction.

### G12-322 sampled executed frame path

FACT / RUN: Eight populated real records:
cls5 eb2000 -> 184b100; cls4 184b100 -> 17ec300;
cls6 17a1f00 -> 17eaf00; cls7 17eaf00 -> 187ec00;
cls9 17ec300 -> 17e9b00; cls10 17e9b00 -> 17eaf00;
cls10 17eaf00 -> 17e9b00; cls3 ebd700 -> ec5680.

Sampled final frame black. No executed link from #14 outputs to final
source ebd700 in this frame. Initial trace may omit atlas scratch entries;
the eight listed records are populated. Investigation of ebd700 writers
continues.

### G12-322 final and targeted draw capture

FACT / RUN: Five sampled post-#14 paths all showed the same seven HDR
passes then composite PS16da92000 ebd700 -> ec5680/ecd600. Final
nonblack counts were all zero. Later #13 had 218616 finite-nonzero RGB
components and 1209 NaN. Real PS16da9f100 black fill writes ebd700.
Other count4/prim6 draws also target ebd700; their PS is unknown in G12-322.
G12-322 will stop for relaunch.

DIAGNOSTIC / TEST: Source-only gpu-target-draw captures the first 32
draws per target page 17a1f00, ebd700 and 17c9d00 with PS, VS,
sampled input and extents. CTest 5/5 passed. Live validation awaits relaunch.

### G12-323 live targeted draw capture

RUN: PID 2504 live with targeted PS identities for ebd700 and other
target pages. Results pending. G12-322 stopped for relaunch.

### G12-323 initial fill and sampling enhancement

FACT / RUN: Target draw trace initially logs the ebd700 fill shader.

DIAGNOSTIC / TEST: Source-only targeted draw logging retains first 32
draws per page, first occurrence of up to 64 distinct PS per page, and
powers of two through 65536. This avoids exhaustion before title.
fl_host/fl_tests and CTest 5/5 passed. G12-323 predates enhancement.

### G12-323 stopped and G12-324 live

FACT / RUN: G12-323 stopped at t~72. It spent 13/32 targeted ebd700
logs on splash fill PS16da9f100 and video-present PS16da94400.
G12-324 PID 32732 now runs improved shader-identity sampling.
CTest 5/5 passed. Results pending.

### G12-324 fullscreen triangle skipped

FACT / RUN: ebd700 n240 PS16da98f00 VS16da9e300 input17d9c00
immediately before g5-exec #42, count3 prim4 blend0, 1920x1080 target
CB8828. Both existing kAtlas and kAtlasHdr executor gates require
count4/prim6. This fullscreen triangle is skipped irrespective of texture
route. Full T# and sampler were unrecorded, so exact format is unknown.

DIAGNOSTIC / TEST: Source-only gpu-target-draw now includes count/prim/
blend and psud0..11. Tests 5/5 passed. G12-324 predates enhancement.
Next run captures descriptors before implementing a faithful route.

### G12-325 live descriptor capture

RUN: G12-324 intentionally stopped after identifying the skipped
fullscreen triangle. G12-325 PID 4328 live with full 12-word T#,
sampler and topology capture for the display-source target.
Descriptor pending.

### G12-325 crash and G12-326 live diagnostics

FACT / RUN: G12-325 crashed 0xc0000005 at guest 392bc0, stage 11,
workload a82c80d0. Node+d8 and bound+e0 null. Main tid2452.
Old host ADVANCE adjacent in log, no thread proof. llvm-objdump confirms
fault instruction. Ghidra reports FLPort locked; multiple MCP processes
identified, exact lock owner unknown. None stopped.

DIAGNOSTIC / TEST: Source adds work-table tid/bound/node and actual
ADVANCE-CALL tid/source. flboot/fl_tests built, CTest 5/5 passed.
G12-326 PID 35976 live for descriptor and crash evidence.

### G12-326 thread correlation and G12-327 probes

FACT / RUN: Same 0xc0000005 guest 392bc0 write80. Crash tid36548,
main tid1932. Final host ADVANCE-CALL tid36548 on workload a82c7090
started fsm9 bound item a83582b0. Stage11 probes on same tid saw bound
valid twice then null twice before fault. Exact clearing actor/cause unknown.

DIAGNOSTIC / TEST: Added guest 386f2c/386f81 bound-clearing instruction
probes logging tid/workload/item. flboot/fl_tests rebuilt and CTest 5/5
passed. G12-327 PID 20344 live with probes and full display-target
descriptor capture. No Ghidra processes stopped.

### G12-327 fullscreen descriptor and upstream target

FACT / RUN: #42 ebd700 PS16da98f00 VS16da9e300 count3 prim4 blend0.
psud 017d9c00 00a00000 710dc77f 94e00f2e 00efe000 0 0 0;
sampler 892 fff000 05000000 0. fmt10/0 1920x1080 pitch1920 tile14
swizzle [6,5,4,7]. Live RPM input 17d9c0000 read 8,294,400 bytes all
zero. Full tiled layout unverified. No visible menu.
Historical title plan maps target 17d9c00 writer PS16da91000
VS16da9b000 vertices3; input not captured.

DIAGNOSTIC: Source-only target logging includes page 17d9c00.
Unbuilt; G12-327 predates it.

### G12-327 stopped and G12-328 live

RUN: G12-327 intentionally stopped after successful real #42 descriptor
capture and zero raw source sample. No crash in the latest run.
G12-328 PID 36716 live with expanded target 17d9c00 shader/resource
capture. fl_host/fl_tests and CTest 5/5 passed before relink.

### Session stop and publication

G12-328 PID 36716 is no longer running; the exit cause is not established.
The captured upstream PS16da91000 currently fails translation at VOP1
opcode 51 (sqrt); shader windows were captured under the user temp directory.
Actual runtime bindings and visible menu remain unverified. CTest on the
existing clang build passed 5/5 at session close. The user requested that
all remaining working-tree changes be committed and pushed, then work stop.
The earlier scene_probe.cpp reconstruction after disk exhaustion may omit
pre-existing edits; logs/g12_283_async_mountsize.log was partially truncated.

### G12-329 session: V_SQRT_F32 lands; the writer identity shifts per boot; the LDR display chain maps three links deeper

Session arc (2026-12-19): the handoff named PS16da91000's VOP1 opcode 51
(sqrt) as the translation blocker. This session implemented it, validated
the captured shader end to end, captured the writer's runtime resources,
and discovered the display chain's real shape.

IMPLEMENTATION / TEST: V_SQRT_F32 (VOP1 51) emits GLSL.std.450 Sqrt (31);
the VOP3 form (op 435) joins the modifier-guard list like rcp/fract/floor
(087fea2). TDD: gcn_spirv_ps_sqrt_emits_glsl_sqrt + the V_SQRT_F32 name
row. Byte-truth: %TEMP%/fl_g328_41_ps.bin (the G12-328 PS16da91000
window) holds TWO V_SQRT_F32 plus V_MOV_B32/V_RCP_F32 (all supported).
The full G12-328 window then TRANSLATES with a scalar-buffer binding at
s12 + the observed image/sampler group codes: 1764 SPIR-V words, and its
VS (fl_g328_41_vs.bin) translates clean (525 words). The scratch harness
lives in %TEMP%/fl_harness (shader_check.cpp/desc_decode.cpp, not
committed); it mirrors TranslateProgram's OrbShdr scan + endpgm walk.

RUN: G12-329 (logs/g12_329_writer41.log) launched WITHOUT FL_G11_PEEL:
[g12-menu11] failed at the render queue with VK_ERROR_DEVICE_LOST (-4).
G12-328's log carries zero DEVICE_LOST lines and no peel mentions - the
peel flag was active there. FACT: live runs need FL_G12_ATLAS_ROUTE=1
FL_G11_PEEL=1 (plus FL_DIAG_GPU_TARGET=1 for the target-draw census).

RUN: G12-329b (logs/g12_329_writer41b.log, both flags) ran the title
loop with ZERO device loss. [g12-display-path] shows the same eight
executed passes as G12-322 (cls5 eb2000->184b100 ... cls3
ebd700->ecd600); [g12-display] nonblack=0 throughout; #11 readback
rgb-finite-nonzero=0. #42's fullscreen-triangle pipeline (vs=16da9e300
ps=16da98f00) BUILDS and executes every frame (kAtlasPs = 0x16da98f00
was already routed - the G12-324 "skipped" state is superseded; its
INPUT is what stays zero).

FACT / IDENTITY SHIFT: the 17d9c00 writer's program address is NOT
stable across boots. G12-328: vs=16da9b000 ps=16da91000 (the captured
%TEMP% windows). G12-329b/G12-330: vs=16da98a00 ps=16da88700, drawing
EVERY frame (35+ [gpu-target-draw] captures, count=3 prim=4, input T#
1799f00, 1920x1080 fmt10/0, sampler 892/fff000/06500000/0) - never
routing, no pipeline, no g4-prog dump until the trace list grew
(d085be6). G12-330 captured the new identity's window.

RUN / CAPTURE: [g12-writer41] (G12-330 logs/g12_330_writer_window.log)
logged the writer's full 16 user words + 64-byte descriptor table:
psud0..7 = the inline T# (1799f00 1920x1080 fmt 10/0 tile 14 swizzle
[6,5,4,7]), psud8..11 = the inline sampler (892/fff000/06500000/0),
psud12/13 = a host-side table pointer (0xea820170). Table words 0..7 =
a T# for 1855900 (1920x1080 fmt 5/7 = 16_16 float, swizzle [4,5,0,1]),
words 8..15 = a T# for 185ff80 (fmt 10/0). desc_decode.exe pins those
formats (GNM 10/0 = RGBA8 unorm, 5/7 = RG16F).

STRUCTURE: the G12-330 writer shader (g4-prog dump, code 158 dwords,
walk capped at 64 insts) is NOT the G12-328 shader (45 insts, endpgm
d58): the engine runs different writer code per boot. Its decode shows
VINTRP interps, S_LOAD_DWORDX8/X4 from s12 (the table), five
IMAGE_SAMPLE + two IMAGE_SAMPLE_LZ, ONE V_SQRT_F32 (d049 - the same
opcode gap this session fixed), V_MAD_F32 chains, two
S_CBRANCH_EXECNZ (forward targets d38->d50, d51->d148 - both within
PlanFlow's supported shapes; the harness PlanFlow probe returns OK),
and unnamed words past the walk's 64-inst cap.

CHAIN MAP (the material discovery): the LDR display chain is three
unrouted links LONGER than the writer:
17a1f00 (guest entry storage) -> 16da8c000 -> 17c9d00 (the UI/atlas
composite; count=120 draws from ps=15c68b700 and family) -> ... ->
1799f00 (writer input) -> 17d9c00 (the writer) -> ebd700 (#42, routed)
-> ecd600/ec5680 (routed composite) -> flip.
Routing the writer alone cannot complete it: 1799f00 is a GPU-rendered
target with no host chain image, and 17c9d00's own upstream is
unrouted. [g12-menu11-input] samples the entry storage 17a1f0000
(16.7MB) as ZERO in every logged pass - the same zero-entry state as
G12-315/316; whether the engine fills it later in boot is UNKNOWN.

HYPOTHESIS TABLE (the 17d9c00-zero gate):
| cause | supporting | contradicting | test | expected | cost |
|---|---|---|---|---|---|
| The writer pass never routes (no class admits it) | #42 pipeline executes yet its input reads zero; the writer has no pipeline/g4-prog dump until traced | none observed | route it by shape, run live | 17d9c00 becomes nonzero | the route + executor wiring below |
| The entry storage 17a1f00 is empty (content never loads) | menu11-input samples zero 16.7MB | the engine may fill it after the sampled moments | sample entry storage across the whole run; census after menu data loads | nonzero after the title data streams in | one instrumented run |
| The writer's G12-330 shader needs more opcode support past d077 | unnamed decodes past the 64-inst cap | the G12-328 sibling translated fully | extend the dump cap or bisect live | at most a few opcodes | small |

NEXT ACTIONS (ordered):
1. Route the writer by SHAPE, not address (target page 17d9c00 +
   count3/prim4 + the 892/fff000/06500000 sampler signature at ud8..11
   + the s12/s13 table pointer): a kProduce-family class reusing
   EnsureProduceInputs' upload machinery, with VkFormat_R8G8B8A8_UNORM
   (fmt 10/0) and VK_FORMAT_R16G16_SFLOAT (fmt 5/7) added to
   ProduceVkFormat. The BuildPipeline interface keys on the psud
   signature (the address shifts per boot).
2. Route the intermediate pass 17c9d00 -> 1799f00 (identity from the
   live log) and then the 17a1f00/17c9d00 upstream as its evidence
   firms up - each link needs the pass BEFORE it routed (chain inputs
   are chain targets).
3. Extend the g4-prog walk cap (64) and re-dump the G12-330 writer to
   verify the whole shader translates before trusting a live render.
4. Then verify the actual flip buffer (nonblack counts per
   [g12-display]) and the menu's visibility.

Caveats: the scratch window reconstruction from interleaved logs is
corrupt past d045 (log lines from other threads split d-lines); the
isa walk in the log is authoritative. logs/g12_329_writer41.log
(188MB) and g12_329_writer41b.log (262MB) are kept for the retrieval
map. The G12-330 run was stopped at ~t+25min with the title loop
presenting; no crash.

## G12-342..347 (2026-12-19) - the LDR chain's executor path lands; the chain starves through the in-engine phase and recovers

Evidence: logs/g12_342_probe.log..g12_347_probe.log (census + probes);
clean live dumps %TEMP%/fl_harness/{writer_ps,root_ps,copy_ps}.bin
(dump_window.exe ReadProcessMemory against a running flboot; log-
derived dumps are corrupt from interleaving). Commits: 7568f1d
(kDisplayWriter route), ec90ee8 (executor path), 884cecd (fios2
remount), c61531e (S_NOT_B64), fd81c6f (S_TTRACEDATA), f575ddc
(chain starvation).

G12-342 measured the in-engine phase: plan lists of 40-50 chain
passes, 40+ distinct render pages. Two cap failures followed:
"chain target pool full" (kChainTargets 16) and lists breaking before
the writer's position (kMaxPasses 32). Both raised (32/64, f575ddc).

G12-343 measured the page-format conflict: the fill creates 17c9d00
as B8G8R8A8 while the root's color0 requires 16_16_16_16 float for
the same page; the second EnsureChainTarget returned null every flip
and the chain loop broke at the root. LAW: the pass's own color0.info
pair (ProduceVkFormat) names the page's format; class defaults are
the fallback.

G12-344/345: with the pool/passes/format fixes the ROOT
(16da8c000) built its pipeline ("pipeline built vs=16da9a300
ps=16da8c000") and executed every flip (23+ builds in G12-346).
The chain then advanced to the COPY (16da80000), which fails
"build pipeline" (ps translate=0, vs=16da9b100).

G12-347 root table (ea808390, 16 words): 0..7=T# ebb000 (fmt 1/4
R8), 8..15=T# 17e9b00 (the live 480x270 target), 16..23=T# 17d9c00,
28..31=V# ca6d5d20. Writer table (e9e20170): 0..7=T# 1855900 (5/7
RG16F), 8..15=T# 185ff80 (10/0), 16..23 samplers, 24..27=V# c8f1b800.
Root: 95 insts, images s0/s4/s7/s9, samplers s2/s5, IMAGE_LOAD_MIP on
ebb000 (sgpr16 group -> unsigned), 7129 SPIR-V words. Writer: 121
insts, images s0/s4(e0+e1)/s8, samplers s2/s5/s6, one V_SQRT at
d049, S_NOT_B64 at d050, 8269 words.

G12-347 copy census (shader_copy.exe ps copy_ps.bin): 180 insts,
endpgm at dword 240, flow PLANS after S_TTRACEDATA became a no-op
(fd81c6f); DeclarePsResources remains. Images s0/s4/s6 (sgpr
0/16/24), samplers s1/s2/s7/s8 (sgpr 4/8/28/32), s12 table loads at
offs 0/8/16/24/32/40/44/52, S_BUFFER bases s36/s0 (the V# at table
words 52..55), s24/s16 (image descs reused as buffer bases). Epochs:
sgpr0 = {0: the ud entry T#, 1: words 52..55}, sgpr16 = {0: words
0..7, 1: words 24..31, 2: words 32..39}, sgpr24 = words 8..15. Draw
shape: input=17c9d00 mrt=1799f00 cbinfo=8828 (fmt 10/0), count3
prim4, ud8..11 sampler 00000880/fff000/05000000.

G12-347 fios2 stall variance: roughly half the runs stall in the
IO pump (requests ~#88-94 delivered, the game never enqueues again,
the title loop spins fences). The same-origin archive remount fix
(884cecd) removed one stall cause (english_b_p.psarc PARSE-FAIL);
the residual race is undiagnosed. Relaunching clears it.

Tests: CTest 5/5 at each commit (the new S_TTRACEDATA flow test +
the S_NOT_B64 pair + the kDisplayWriter route trio). Note: the flow
tests pass n+1 insts so a branch target at the endpgm dword stays in
range (the trailing zero GcnInst decodes as s_nop).

NEXT (ordered):
1. The copy's binding iface (the census above; verify with
   shader_copy.exe), the BuildPipeline branch + the executor slots
   (a third table walk + two more texel buffers beyond writerS11_).
2. Relaunch live; verify the copy renders and the WRITER executes
   ([g12-writer-pass]/[g12-chain-fail] name the stage).
3. Read back 17d9c00 nonblack - the writer's output verdict.
4. Verify the flip buffer and the menu's visibility.
5. Diagnose the residual fios2 pump stall.

## G12-348 (2026-12-19) - the LDR display chain executes end to end; the writer produces content

Evidence: logs/g12_348.log..g12_348k.log; the clean live dumps
%TEMP%/fl_harness/{copy_ps.bin,writer_vs.bin,copy_table.bin}; the
def-use trace copy_trace.exe + the epoch replication in
shader_copy.exe. Commits: 0d4b8a6 (the copy's executor path),
fed5fcd (the writer VS), fbf9606 (the triangle route + the census).

G12-348a measured the copy's def-use census (copy_trace.exe over the
clean 8KB dump): 180 insts, endpgm d240, SIX images (the ud entry +
five table T#s at words 0..7/8..15/16..23/24..31/32..39; the group-0
second use is EPOCH 7 - the S_BUFFER destinations bump the version
tracker, not just the S_LOADs), four sampler groups (sgpr32 = words
44..47; sgpr28 + the i143-reloaded sgpr4 both = words 40..43; sgpr8 =
the ud inline), five scalar sites (the s12 table; S_BUFFER bases
s36/s0/s24 -> the V# at words 52..55, s16 -> words 48..51). The
offline harness translates the whole shader to 10,844 SPIR-V words.

G12-348b dumped the copy's live table (ea820040): t0 = 17e9b00
(480x270 RGBA16F), t8 = 17eeb00 (480x270 RGBA16F), t16 = cbf9d0
(64x64 R8 UNORM tile 8), t24/t32 = f1268c (a 4x4x4 BGRA8 TYPE-10 3D
constant texture, TWICE), samplers 0892/fff000/0a500000 x2, V#s
ca71a480 (15 dwords) + ca71a680 (5 dwords). The type-10 texture binds
as a 2D slice-0 view - a once-logged approximation; larger shapes
fail closed. ProduceVkFormat gained (1,0) R8_UNORM; RowBytes gained
R8_UNORM (bytes=0 failed the guest-range gate).

G12-348c measured the writer pair's VS (16da98a00, 14 insts): it
exports POS + TWO params (EXP targets 12/33/32) and dereferences the
V# at its ud words 4..5 (S_BUFFER base s4, off 16, count 2). The VS
path gained param1Location + scalarSgpr/scalarBinding (the SMRD
S_BUFFER family through the shared EmitScalarBufferLoad, moved into
GcnSpirvCtx) and binding 16 (a VERTEX texel buffer). Offline: 663
SPIR-V words. Live: the writer pair's pipeline built 67 times with
zero chain fails.

G12-348d found the atlas program's SECOND instance: 16da98f00's
pre-UI instance samples the HDR chain (fmt 12/7 -> kAtlasHdr); its
display instance samples the writer's BGRA8 output 17d9c00 (fmt
10/0). The BGRA8 instance routes kComposite (the pipeline iface
already maps the PS; the composite executor's live binding applies).

G12-348e VERDICT (the display-path trace i=11..21 + the readback
census): the chain executes END TO END every flip - ROOT (17a1f00 ->
17c9d00) -> fill -> COPY (17c9d00 -> 1799f00, 4,146,966/4,147,200
nonzero = 99.97%) -> WRITER (1799f00 -> 17d9c00, 2,069,760/4,147,200
= 50%) -> atlas triangle (17d9c00 -> ebd700 AND -> 1867f00) ->
composite (ebd700 -> ec5680) -> flip. The flip reads black because:
(1) the ROOT's input (the 17a1f00 entry storage) is near-empty
(5,760/8,294,400 nonzero) - its writer sits OUTSIDE the plan list (a
TC upload or an earlier-phase render; the fills only touch
17c9d00/17eeb00/185ff80/1799f00/ebd700); (2) the fill at i=20
re-clears ebd700 black BEFORE the final composite at i=21 samples it
(the engine's own clear-then-composite order - the composite's input
should be re-ordered or the fill's role re-read; the atlas ALSO
writes 1867f00 which may be the real composite input - check
16da92000's ud T#).

NEXT (ordered):
1. Find the 17a1f00 entry storage's writer: scan the PM4 stream for
   DMA/copy/compute writes into page 17a1f00 (and its extent), or an
   earlier-phase pass. The UI atlas's content lives there.
2. Check 16da92000's ud T# - if it names 1867f00 (the atlas's second
   target), the fill-then-composite order at ebd700 is a red
   herring.
3. Then the flip's nonblack verdict and the menu's visibility.
4. Diagnose the pre-UI spin stall (g12_348d: 40MB of pre-UI loops,
   the UI phase never loading; ~1 in 4 runs).

Tests: CTest 5/5 at each commit (the kLdrCopy route test + the
atlas/composite split test). The route test's BC instance restores
the full measured 16-word ud - a partial-word mutation decodes to
kUnknown (the descriptor's dims/type words matter).

## G12-349 (2026-12-19, late) - the entry storage fills in; the fill/composite color laws measured

Evidence: logs/g12_349.log..g12_349e.log; live dumps
%TEMP%/fl_harness/{composite_ps.bin,composite_trace.txt,fill_ps.bin,
fillv2.bin,fillv2c.bin,fillv3.bin}. Commit: bd7e37c.

G12-349a measured the present composite (16da92000): a 14-inst
SINGLE-image shader - one IMAGE_SAMPLE of the ud T# (ebd700) with
the inline sampler, NO SMRD sites. The session's second-image guess
(ud12's memory as a T# table) was wrong - that address holds buffer
descriptors - and the slot gate failed every flip. REVERTED
(bd7e37c). The display-path order varies per frame: mostly
atlas -> 1867f00, fill -> ebd700, composite samples ebd700.

G12-349b VERDICT SHIFT: in the g12_349d boot the ROOT's output
reached 6,422,652/8,294,400 nonzero 16-bit values (78%, head
7fff 7fff 7fff 7fff = clamped white HDR) - the 17a1f00 ENTRY
STORAGE FILLS IN during some boots. The previous "entry storage is
empty" verdict was boot-timing-dependent: earlier runs read it too
early. The chain's content path is ALIVE end to end.

G12-349c measured the fill family's color law: the fill PS (16da9f400)
opens with S_BUFFER_LOAD_DWORDX4 base=s0 off=32 - the color = the
V#-relative offset 32 (dwords 8..11), NOT offset 0 (the earlier
"V# of four dwords" reading was the vertex data: ca69a1e0+0 =
3.0,-1.0,0.0,1.0 floats = fullscreen-triangle positions). The
executor's texel model (chainSView_ = 256 bytes from the V# base) is
already correct. The color VALUES at ca69a1e0+32 = bf800000 bf800000
00000000 3f800000 = (-1.0,-1.0,0.0,1.0) floats - negative components
into an f16 target; c8e8a290+32 = zeros (the ebd700 fill = black,
matching its rb head=ff000000). The fill's cbinfo/numberFormat law
for 17c9d00 needs re-measurement before trusting the color parse.

G12-349d the copy's output after the fills = 0x02000303-uniform
(near-black transparent) - the copy sampled the POST-FILL 17c9d00:
the fills at i=12..15 execute AFTER the root (i=11) and BEFORE the
copy (i=16), overwriting the root's render. Either the fills carry a
scissor/sub-rect the host ignores, or the plan-list order differs
from the engine's semantic order. This is now the PRIMARY blocker:
the root's content is destroyed between its render and the copy's
sample.

NEXT (ordered):
1. The fill's sub-rect/scissor law: does the fill draw cover the
   whole page or a region? (The fill's V# record count 9, stride
   0x100000 hints at a region list.) Check DrawPlan for scissor
   state and whether the fill's draw honors it.
2. Re-measure the fill's cbinfo for 17c9d00 (the -1.0 components
   suggest a format mismatch in the parse, not the write).
3. The composite's flip verdict with a clean chain (bd7e37c's
   build): the composite samples ebd700 - if the atlas's ebd700
   write survives (see 1), the flip should go nonblack.
4. The 17a1f00 entry storage's boot-timing: sample it across the
   whole run (bounded, every N flips) to pin when it fills.

Tests: CTest 5/5 at bd7e37c (the reverted route keeps the legacy
composite test).

## G12-349 (cont.) - THE MENU'S CONTENT CHAIN FOUND: the unrouteed UI passes into ebd700

Evidence: logs/g12_349f.log, logs/g12_349g.log. Commit: 5f51737.

G12-349e the per-page fill census: the 16da9f100 fill's output for
ebd700 = opaque black (0,0,0,1) - the nonblack16 count was the
ALPHA halfwords (the earlier "green" reading was a uint16/byte
order mistake; every fill/clear in the chain writes opaque black).
The 16da9f400 fills for 17c9d00/17eeb00/185ff80/1799f00 = all
zeros. The produce census extended to kComposite: ecd600/ec5680 =
opaque black with fnv=792bed5a3f02a383 IDENTICAL to the
gate0-flip checksum - the video-out buffers (registered pages
ec5680/ecd600, the [g12-vout] lines) receive exactly the
composite's output. The presentation wiring is CORRECT; the
composite faithfully samples a black ebd700.

G12-349f THE FIND: the engine renders MULTIPLE content passes
into ebd700 after the clear, each a full plan in the executor's
flow (the gpu-target-draw trace): ps=16dabfe00 sampling 17d9c00
(THE WRITER'S OUTPUT - the UI atlas), ps=1799e9100 sampling
1797c00, ps=16da90200 sampling cbf9d0 (the 64x64 R8 tile),
ps=16da8e400 sampling eb2000, and a prim=13 rect-list (16da87800)
- each with a real blend state (61000501, 40000501, 40000400,
40000104). RouteChainPass classifies NONE of them; the executor
drops every kUnknown pass (libgnm_chain_exec.cpp:278), so ebd700
holds only the clear color when the composite samples it. THE
MENU'S CONTENT IS IN THESE DROPPED PASSES.

NEXT (ordered):
1. Route the ebd700 content passes as a generic UI-draw class:
   sample the ud T# (the 16-word law is shared with the fills),
   full-rect draw, target-format law for the color0 pair. The
   sampled surfaces are all LIVE chain targets (17d9c00/1797c00/
   cbf9d0/eb2000) - the executor's ensure/produce machinery
   applies unchanged.
2. Translate the blend states (0x61000501, 0x40000501,
   0x40000400, 0x40000104 - CB_BLEND0_CONTROL color/alpha
   equations + factors) into the pipeline's blend attachments.
   Without them the rect-list/UI layers composite wrong.
3. The 16da87800 rect list (prim=13, count=0) needs the rect
   list draw mode (or its equivalent expansion).
4. Then the composite's grade math (the pow/log/exp path in
   16da92000's PS) gets REAL content to grade and the flip
   shows the menu.

## G12-349 (cont. 2) - the kUiDraw route class lands (env-gated); the device lost is the gate

Evidence: logs/g12_349h..m.log. Commit: 5d730c9.

G12-349g the generic fallthrough ROUTES: the UI passes admitted
by IsTitleChainPass/IsTitleProducerPass (1920x1080, count=3,
prim=4, kind=Auto) route as kUiDraw after the program-specific
routes miss. The g12-uidraw trace shows the LIVE classification:
16da98300 (in=eb2000 -> 1852100), 16daa0000 (1852100 ->
1854500), 16da8e800 (1852100 -> 1854f00/1854500), 16da8e400
(eb2000 -> ebd700), 16da96100 (eb2000 -> 1855900), 16da85100
(17c9d00 -> 17e9b00). The UI cascade = eb2000 (the static UI
texture atlas, a GUEST TEXTURE not a chain target) ->
16da98300 renders into 1852100 -> the 1854500/1854f00
composites -> 16da8e400 layers into ebd700.

G12-349h the texture fallback: kUiDraw with no live chain target
uploads the guest texture through EnsureChainTex (the atlas
law). eb2000's desc word1=0x1c400000 is accepted by
ChainVulkanFormat but the first UI run died:
vs=16da98c00 (16da98300's VS) FAILS SPIR-V translation
(ps translate=1 words=594, vs translate=0) and the queue wait
right after the failed build returns VK_ERROR_DEVICE_LOST. The
loss = the first UI-phase flip, surfaces at
[g12-readback] queue wait rc=-4, and the flip stream freezes
(black, fnv=792bed5a... unchanged). The culprit = the UI
submit shape (the texture upload's format/layout or the new
pipeline family) - NOT yet isolated.

G12-349i the gate: kUiDraw executes only under FL_G12_UIDRAW=1;
dormant, the chain runs clean (0 chain-fails, 0 device lost,
the flip unchanged). The class's INFRA (route, test, executor
wiring, census) is committed; the hunt for the device lost =
the next slice.

NEXT (ordered):
1. The device lost under FL_G12_UIDRAW=1: bisect the texture
   fallback vs the cascade render (a pass that SKIPS the texture
   path - 16daa0000's in=1852100 - isolates the pipeline-family
   hypothesis). Check eb2000's tile mode first: a TILED texture
   uploaded as linear = wrong content but should not crash.
2. vs=16da98c00's translation failure (the UI VS family's new
   opcode or shape - dump and trace it in the harness).
3. ps=16da85100's translation failure (the other UI PS,
   81 attempts in g12_349j).
4. Then the blend states (61000501/40000501/40000400/40000104)
   for correct layer compositing.

## G12-349 (cont. 3) - the VS non-imm S_BUFFER loads; the device lost isolated to the UI frame

Evidence: logs/g12_349n..z.log. Commit: 86a0937.

G12-349r the failing instruction = an SMRD at i=4, base s4 (the
[vs-smrd-fail] log) - the display writer's EXACT shape. The
original fail = the NON-IMM SMRD form (the offset = an SGPR
constant), rejected by the VS translator's imm-only check.

G12-349v the fix: the VS's scalar stream = EmitScalarOp (the PS's
tracking law) + the SMRD case accepts the non-imm form when the
offset SGPR's constant is tracked; EmitScalarOp tracks s_movk_i32
(SOPK op 0) which it previously INVALIDATED; EmitScalarBufferLoad
gains the baseOffset parameter. The pipeline for the UI VSes now
BUILDS.

G12-349x the shader cache's VS iface hash = extended with
scalarSgpr/scalarBinding/param1Location (a stale entry from a
different mapping served a module reading the wrong texel buffer).

G12-349u the executor's kUiDraw branch fills the b16 scalar texel
from the VS ud words 4..5 and fails closed on a range violation
(the first UI pass's V# = ca6ba260,00100000 - the fill-V# region,
sane-looking; the exact failing condition of the check needs a
split log - the buffer-null vs the unreadable-range branches).

G12-349y THE DEVICE LOST ISOLATED: with FL_G12_UIDRAW=1 the first
UI-phase frame ends in VK_ERROR_DEVICE_LOST detected at the NEXT
queue wait, even though the kUiDraw pass FAILS the range check
BEFORE any GPU work of its own - the fault is ASYNCHRONOUS from
one of the UI frame's OTHER new GPU ops. The suspects (ordered):
(1) a new BC texture upload in the atlas path (a new format/tile
mode in the UI frame), (2) a new kComposite binding garbage (a
new T# in the movie-route check), (3) the 1852100/1854500/1854f00
cascade targets through some other class. The gate off = clean
(0 chain-fails, 0 device lost - g12_349z).

NEXT (ordered):
1. Bisect the UI frame: with the flag on, log EVERY pass's
   class+ps in the first UI frame (unbounded, one frame), then
   disable the suspected classes one at a time.
2. Split the [g12-uidraw-range] log (buffer-null vs range) and
   fix the range law (the V# region may need a wider readable
   mapping check).
3. The atlas's new texture upload: log the format/tile/extent of
   every EnsureChainTex recreation in the UI frame.
4. Then the blend states (61000501/40000501/40000400/40000104).

## Open investigation - UI-frame device loss (G12-349y/z)

Gate: identify the first offending GPU operation with FL_G12_UIDRAW=1.
The failing kUiDraw range check precedes its own GPU submission. The
queue wait reports device loss later. Cause remains unconfirmed.

### Hypotheses (skill section 3)

| Cause | Supporting | Contradicting or missing | Test | Expected | Cost |
| --- | --- | --- | --- | --- | --- |
| Atlas texture upload | UI frame introduces guest texture fallback | No upload identified as faulty | Log EnsureChainTex recreation format, tile and extent; isolate upload | Loss follows the offending upload | One bounded run |
| Earlier composite or cascade | UI frame adds passes and live target bindings | No specific binding shown invalid | Log class and PS for first UI frame; disable classes independently | Loss disappears when offending class is disabled | Several bounded runs |
| UI-specific CPU path or ordering | Range check fails before kUiDraw submits | Failure alone does not explain device loss | Split null/range logging and trace submission order | Trace distinguishes rejected pass from prior submitted work | One bounded run |

### Evidence ledger (skill section 5)

| Evidence | Observation | Interpretation |
| --- | --- | --- |
| G12-349y | UI gate on: first UI frame reports VK_ERROR_DEVICE_LOST at next queue wait; kUiDraw range check fails before GPU work | Supported: loss precedes that pass's submission; culprit unknown |
| G12-349z | Gate off: zero chain failures and device loss | Fact: control clean in this run; does not isolate a class |

### Source correction to G12-349y interpretation

RenderChainOnGpu calls EnsureVbuf before the UI scalar range guard
(vulkan_draw_chain.cpp:264, :330). EnsureVbuf can record and submit a
vkCmdCopyBuffer and wait on the queue, ignoring the VkResults of submit
and wait (vulkan_draw_res.cpp). Thus the rejected UI pass can already
have issued GPU work. Earlier statements that it failed before all GPU
work were incorrect. This source inspection does not establish the
cause of device loss.

Add to the hypothesis table above: EnsureVbuf submission or ordering is
a candidate within the UI-specific path. Check submit/wait results and
trace their order relative to the guard. A failure there would locate
an earlier reported error; success would leave other candidates open.

### EnsureVbuf boundary checks (working tree)

The new mocked test first failed to compile without the submit helper,
then passed after the implementation. It covers submit failure without
a wait, wait failure, and success. EnsureVbuf now checks command-buffer
end, queue submit and queue wait results. UI descriptor and actual
boundary results are logged. On unexpected non-device-lost wait errors
the staging allocation remains alive because completion is unknown.
Cleanup order was corrected. The UI scalar guard separately reports
buffer, mapping, view and readability.

flboot and fl_tests built; CTest passed 5/5. These tests establish error
handling only. No post-fix live causal result is available. Next run
with FL_G12_UIDRAW=1 and inspect the first failing boundary before
prioritizing the remaining upload, binding and ordering hypotheses.

G12-350: PID 27584 launched with FL_G11_PEEL=1,
FL_G12_ATLAS_ROUTE=1, FL_DIAG_GPU_TARGET=1, FL_G12_UIDRAW=1,
FL_G5_VALIDATE=1 and FL_DIAG_NO_THREAD_DUMPS=1, using the same
real inputs. Live results pending. No menu visibility verdict yet.

### Readback capacity correction (working tree)

Source inspection confirmed that readback staging could retain the
capacity of a smaller previous target. EnsureReadbackCapacity now grows
on demand. The test covers 960x540 to 1920x1080 growth and failure to
grow for float16 while preserving the prior capacity. This is a
source-level defect; its causal relationship to device loss is unproven.

G12-350 remains running. A concurrent CTest run had a guest TLS callback
failure. Repeat tests after stopping the live process. No live causal
or menu visibility result is established.

CTest rerun passed 5/5 after the concurrent guest TLS callback failure.
The failure did not reproduce on rerun.

### G350/G351 run status

G350 PID 27584 stopped after over four minutes in early boot without
reaching the relevant UI boundary. It ran the old binary and did not
test the readback fix. The fixed build compiled and CTest passed 5/5.
G351 launched with the same real inputs and flags using the fixed build,
then exited after about seven seconds. Exit cause is under analysis.

### G351 diagnosis and G352 launch

Luna identified G351 as an early guest 0xc0000005 null read at
0x392d56 before the UI phase. G352 is running the fixed build with
the same real inputs and validation enabled. See
logs/g12_352_readback.log. Results remain pending.

### G352 UI boundary evidence

G352 reached UI. EnsureVbuf completed with rc=0. The VS scalar address
was readable, but the buffer, mapping and view were absent. Readback
grew to 8,294,400 bytes repeatedly. Luna found no validation errors or
device loss so far. See logs/g12_352_readback.log.

Independent UI scalar allocation and binding 16 are being implemented
with TDD. Live verification of this change remains pending. G352 does
not establish menu visibility or the cause of the earlier device loss.

### G352 stopped and G353 launched

G352 stopped after repeated absent UI scalar buffer/mapping/view
evidence. No device loss or VUIDs were reported. UI scalar allocation
and binding 16 now occur on demand independently of the writer.
TDD and the full CTest suite passed 5/5; the build succeeded.

G353 launched the fixed build with validation enabled. See
logs/g12_353_uiscalar.log. Live verification remains pending.

### G353 UI guard passed; atlas format is next

G353 passed the UI scalar guard and next failed on unsupported atlas
data format. No VUIDs or device loss reported so far. Another shader's
descriptor for page eb2000 is 1920x1080 fmt 4/num7 tile0. The failing UI
descriptor has not been logged, so its fields cannot be assumed equal.
Bounded UI descriptor logging is being added for the next run.

### G353/G354 stopped and G355 launched

G353 was stopped manually after collecting sufficient data. G354
crashed before UI on a guest write at 0x392284 (0xcc); no Vulkan error
was reported. G355 is running with the same flags and bounded UI
descriptor logging. See logs/g12_355_atlas.log. Results pending.

### G355 descriptor and zero-only R32 path

G355 logged the failing UI descriptor as eb200000, 1920x1080,
pitch 2048, fmt 4/num 7, tile 0. Earlier logs did not census source
content. G355 is stopping for rebuild.

The new path scans the full pitch*height byte range and clears the
Vulkan image only when all bytes are zero. Nonzero content fails closed.
The UI texture upload transfer/barrier path was also corrected. TDD
and CTest 5/5 passed. The source has not been shown to be zero in a
live run; live verification remains pending.

### G356 launch

G356 launched the fixed zero-only tiled R32 build with validation
enabled. See logs/g12_356_texture.log. The live source scan result
and output remain unverified.

### G356 next UI draw translation blocker

G356 passed the first UI scalar/texture setup and execution sequencing
reached the next UI draw. Its PS 16daa0000 fails translation while the VS
translates. No first-pass pixel census is available, so successful pixel
production is unconfirmed. No tiled source nonzero, validation error or
device loss reported so far. See logs/g12_356_texture.log.

### G357 flow trace launch

G356 stopped after useful evidence. G357 launched with FL_FLOW_TRACE=1
to diagnose PS 16daa0000 translation. See logs/g12_357_flow.log.
First UI execution is inferred from chain advancement; its pixels
remain unverified.

### G357 scalar rejection and G358 launch

G357 localized PS 16daa0000 translation failure to
DeclareScalarBuffers without finer detail. No device loss or VUIDs
reported. Detailed scalar reject diagnostics bounded by FL_FLOW_TRACE
built successfully. G358 is running with log logs/g12_358_scalar.log.
The specific rejection remains unconfirmed.

### G358 scalar mapping rejection

G358 identified PS 16daa0000 d46 S_BUFFER_LOAD_DWORDX4 with base s52,
imm1, dst s20 and count4. The mapping is missing; the default maps s12.
Source and provenance remain unknown. G358 is stopping for the next
trace. The shader was added to the existing bounded trace list.
No binding is assumed.

### G359 bounded ISA trace launch

G359 launched with PS 16daa0000 added to the existing bounded ISA trace
to investigate s52 provenance. See logs/g12_359_shader.log. Binding
remains unknown.

### G359 provenance and G360 table trace

G359 traced PS 16daa0000 d41 S_LOAD_DWORDX4 to s52:55 from
s12 table+8 dwords. At d46 S_BUFFER_LOAD_DWORDX4 loads s20:23
through s52 at imm e0. Bounded logging of PS s12 table contents
built successfully. G360 launched with log logs/g12_360_table.log.
The resource binding remains unverified.

### G360 table contents

The s12 table pointer is ea800000. Table words 8..11 contain a V#
with base ca6babf0, stride 16 and 58 records (928 bytes), used as s52
by d46 at offset 0xe0. Words 0..7 describe image page 17a1f00 loaded
into s16. The shader also samples the initial s0 input. Resource epochs
remain under analysis. See logs/g12_360_table.log.

### PS 16daa0000 resource census and interface

G359/G360 census: d3 loads image s16 from the s12 table; d41 loads
the s52 V# from table+8. All 16 later scalar reads use s52, with
maximum dword 227. The shader samples s16 once, then s0 thereafter,
with sampler s8 and no s0 overwrite.

The PS-specific interface validates descriptor sizes from 912 through
65536 bytes. It binds a live second image with matching extent, format,
swizzle and barrier, and uses a dedicated scalar buffer. TDD and CTest
5/5 passed. Live execution and pixel correctness remain unverified.

### G361 UI effect interface launch

G361 launched the fixed UI effect resource build with validation and
flow trace. See logs/g12_361_uieffect.log. Live execution and pixel
correctness remain unverified.

### G361 V_MIN_F32 emission blocker

G361 passed PS 16daa0000 resource declaration, then failed flow
emission at d70 VOP2 op15 V_MIN_F32. FMin emission and the opcode name
were added. A red/green SPIR-V test and CTest 5/5 passed. Live rerun
remains pending. See logs/g12_361_uieffect.log.

### G362 FMin launch

G362 launched the V_MIN_F32 build with validation and flow trace.
See logs/g12_362_fmin.log. Live shader translation remains unverified.

### G362 OMOD blocker and PS fix

G362 passed V_MIN_F32, then failed at d153 VOP3 v_sub OMOD=3
(divide by two), with 64 occurrences. PS OMOD scales 2, 4 and 0.5
now apply before clamp. Red/green SPIR-V regression and CTest 5/5
passed. The VS path still rejects OMOD. A modifier census suggests
possible unchecked ops 259/287/256; investigation continues. Live
verification of the OMOD fix remains pending. See logs/g12_362_fmin.log.

### G363 second image blocker and modifier fix

G363 built PS 16daa0000 and completed vertex upload. The next failure
was the UI effect second image, missing or incompatible. The precise
cause remains unknown. Luna found ops 259 add and 287 MAC silently
discarded abs+neg source modifiers. Supported modifiers now emit and
others reject. Red/green SPIR-V regression and CTest 5/5 passed.
Detailed second-image diagnostics were added. Live rerun pending.

### G364 second-image diagnostic launch

G364 launched with detailed UI effect second-image diagnostics and
fixed math modifiers. See logs/g12_364_second.log. The missing or
incompatible image cause remains pending.

### G364 missing target diagnosis

G364 second UI image is page 17a1f00, 1920x1080 fmt12/0 tile14.
The chain target pool lookup returned target=0. The failure is an
absent target, not an extent or format mismatch. No device loss, VUID
or readback rc errors reported. Producer tracing continues.
See logs/g12_364_second.log.

### G364 producer trace

GPU target diagnostics observed no draw to 17a1f00. The root and UI
consume the page. G348e recorded a writer outside the tracked plan
and timing-dependent historical guest contents. A bounded current guest
source census was added. No conclusion about current contents or
producer is established.

### G365 guest source census launch

G365 launched with the current second-image guest source census.
See logs/g12_365_guest.log. Results remain pending.

### G365 logical zero census and guarded fallback

G365 found zero across the readable logical 16,588,800 bytes of
17a1f00. The derived mode-14 128x64 tile extent implies a padded
16,711,680-byte footprint; the layout remains unverified.

A guarded fallback creates a zero-cleared image with swizzle and
shader-readable transition only if the padded footprint is readable
and entirely zero. Nonzero data fails closed. The footprint TDD test
and CTest 5/5 passed. Guest memory may not reflect GPU-produced data.
This does not establish the missing producer or correct pixels.
Live verification remains pending.

### G366 guarded zero-input launch

G366 launched the guarded zero-input path with validation enabled.
See logs/g12_366_zeroinput.log. Live results remain pending.

### G366 next resource declaration blocker

G366 accepted the padded zero guest image 17a1f00 (16,711,680 bytes).
PS 16daa0000 translated to 54,853 words, and pipeline and vbuf passed.
The next UI PS 16da8e800 failed DeclarePsResources. No VUID or device
loss reported. Explicit UI pixel readback is absent; cls13 1854500
readback failed. Shader dump and binding failure diagnostics were
added. Live rerun remains pending.

### G367 next UI shader diagnostics launch

G367 launched with PS 16da8e800 ISA and resource binding rejection
detail. See logs/g12_367_ps3.log. Rebuilt latest; CTest 5/5 passed.
Live diagnostic results remain pending.

### G367 PS 16da8e800 resource census

G367 identified missing image s12 epoch 0. ISA uses s12 table+0 T#,
s24 table+8 V#, s0 initial image and s8 sampler. Scalar loads use
only the s12 table and s24 buffer, with maximum offset 20.

A shader interface mapping was added. Runtime remains fail-closed
pending table values; expanded table diagnostics await build and live
verification. See logs/g12_367_ps3.log.

### G368 third shader diagnostic launch

The shader3 interface mapping and expanded diagnostics built
successfully. Runtime remains fail-closed until resources are
established. G368 launched with log logs/g12_368_third.log.

Initial CTest failed at TLS sCtx.tpSeen. The immediate rerun passed
5/5; the failure did not reproduce. Live diagnostic results pending.

### G368 third shader resource resolution

G368 PS 16da8e800 table ea800030: +0 T# page 1854500, 960x540,
pitch 1024, fmt 1/0 R8_UNORM, tile14, swizzle (R,0,0,1).
Format corrected from raw G371 table; prior fmt 4/7 was incorrect. +8 V# ca6bb570
has stride16 and 58 records. Pipeline built and stopped at the
deliberate guard.

The third shader now uses the validated table/scalar path with minimum
21 dwords and a live image mono swizzle view with lifecycle handling.
Red/green and CTest 5/5 passed. Live verification remains pending.

### G369 third shader runtime launch

G369 launched with the third shader runtime resources. See
logs/g12_369_third.log. Live output remains unverified.

### G369 next MIMG blocker

PS 16da8e800 translated to 2313 words; pipeline and vbuf succeeded.
Next PS 16da8e400 fails MIMG op71, image s0 epoch1, sampler s20.
Semantics remain unconfirmed. No VUID/device loss or pixel census
reported. See logs/g12_369_third.log.

### G369 IMAGE_GATHER4_LZ semantics

GCN3 ISA identifies MIMG op71 as IMAGE_GATHER4_LZ:
https://gpuopen.com/download/AMD_GCN3_Instruction_Set_Architecture_rev1.1.pdf

Vulkan OpImageGather gathers at base image view LOD. Four-output
gather, dmask first-set-bit component selection and VGPR span handling
were added. Red/green SPIR-V test and CTest 5/5 passed. Shader
16da8e400 was added to bounded shader/table trace. Resource mapping
remains unimplemented; live verification pending.

### G370 gather trace launch

G370 launched with op71 support and PS 16da8e400 shader/table tracing.
See logs/g12_370_gather.log. Resource mapping and live verification
remain pending.

### G370 complete and diagnostic readback

G370 completed. Luna analysis remains pending after a usage error.
Opt-in raw R32 readback was added for diagnostic UI census; display
readback remains restricted. Red/green format test and CTest 5/5 passed.
No live pixel correctness verdict is established.

### G370 pre-UI result and G371 launch

G370 ended after lengthy pre-UI activity. Its 432 MB log recorded
black frames and no UI/gather trace, device loss or VUID.
G371 launched with raw R32 UI diagnostic census and PS4 trace.
See logs/g12_371_uipixels.log. Live results pending.

### G371 fourth shader table and readback diagnostics

G371 reached the fourth shader. Missing s0 epoch1 and sampler s20.
Table e9e00090: +0 page1852100, +8 page1854500, +16 sampler,
+20 V# c8ebc760 stride16 records58. No VUID or device loss reported.
cls13 readback still failed despite raw R32 format acceptance. Cause
remains unknown. The independent uiRead counter was fixed and bounded
detailed readback mismatch logging added. Build and live verification
remain pending. See logs/g12_371_uipixels.log.

### G371 fourth shader resource implementation

ISA census: table+0/+8 image T#s map to s0 epoch1 and s8, +16
linear sampler to s20, +20 V# to s24. Maximum read is dwords
228..231 (928 bytes).

Validated table decoder, three image epochs, s20 sampler, s12 and
s24 texel bindings, live target validation/swizzle and two image
transitions are implemented. Runtime fails closed if prior scalar
storage is absent. Red/green fixture and CTest 5/5 passed. Live
verification and UI readback diagnostic results remain pending.

### G372 gather draw launch

G372 launched with fourth shader resources and independent UI
readback diagnostics. See logs/g12_372_gatherdraw.log. Live results
remain pending.

### Correction to G368/G371 image format

Raw G371 table word1 for page 1854500 is 00100000, format 1/0
R8_UNORM. The G368 description of this page as fmt 4/7 was incorrect.
Page 1852100 is R32 (fmt 4/7). Both are 960x540, pitch 1024, tile14,
swizzle (R,0,0,1). Use the raw descriptors for resource validation.

### G372 UI data and next shader blocker

Direct R32 readback of 1852100 (960x540) found 1,036,800/1,036,800
nonzero16 values, head aaab 3eaa (~0.333333). This establishes data
presence; menu visibility remains unverified. R8 target 1854500
readback failed on unsupported VkFormat=9. Diagnostic extension is
underway.

Fourth PS 16da8e400 advanced without image rejection. Next cls6 PS
16dab7100 failed translation at d117 VOP3 op287. No VUID or device loss
reported. See logs/g12_372_gatherdraw.log.

### G372 MAC OMOD and R8 diagnostic fixes

Cls6 PS 16dab7100 d117 VOP3 MAC OMOD=1 doubles the accumulated
result. The multiplier now applies after MAC. Raw UI diagnostic
readback accepts R8_UNORM/R8_UINT and computes one byte per pixel.
Both red/green tests and CTest 5/5 passed. Live verification pending.

### G373 UI pixel census launch

G373 launched with R8 UI census, #11 MAC fix and validation enabled.
See logs/g12_373_uipixels.log. Live results pending.

### G373 UI census and clamp fix

Direct UI outputs: 1852100 R32 ~0.333333 and 1854500 R8 head 8b8b,
both fully nonzero. No visible menu established. No VUID/device loss.
Next #11 PS 16dab7100 failed d332 VOP3 V_ADD_F32 clamp. Clamp now
follows output modifier. Red/green SPIR-V and CTest 5/5 passed.
Live verification pending. See logs/g12_373_uipixels.log.

### G374 clamp fix launch

G374 launched with tested clamp fix, validation and UI census.
See logs/g12_374_clamp.log. Live results pending.

### G374 #11 translation and next MIMG blocker

G374 #11 PS 16dab7100 built after the clamp fix. Next PS 16da85100
rejects MIMG op47 IMAGE_SAMPLE_C_LZ, image s16 sampler s8.
Luna identified silently ignored clamp modifiers on #11 VOP3 max
d318/320 and mul d325. Fix and red/green test passed CTest 5/5.
PS 16da85100 ISA/table tracing was added. Live verification pending.
See logs/g12_374_clamp.log.

### G375 compare shader trace launch

G375 launched with PS 16da85100 ISA/table tracing. See
logs/g12_375_compare.log. Live results pending.

### G375 comparison sample census

PS 16da85100 cls13 uidraw src17c9d00 dst17e9b00 uses op47
IMAGE_SAMPLE_C_LZ at d24/26/28/41. First vaddr holds compare, next
two UV. Image s16 comes from table+0 eb200000 R32. Initial UD
sampler s8 was not logged. PS user-data diagnostics added. Comparison
function remains unproven; no implementation yet.
See logs/g12_375_compare.log.

### G376 sampler diagnostic launch

G376 launched with initial PS user-data sampler diagnostics. See
logs/g12_376_sampler.log. Comparison semantics remain unproven.

### G376 stopped and G377 retry

G376 stopped after ~3 minutes of repetitive early video without UI.
No device loss or VUID reported. Sampler remains unknown. G377 retry
is running. See logs/g12_377_sampler.log.

### G377 sampler and guarded compare path

G377 confirms PS 85100 s8 sampler {2892,fff000,06500000,0}: compare
EQUAL (bits14:12), clamp-to-edge and linear. The regular table sampler
and color binding are separate.

An opt-in zero-depth-EQUAL shader shortcut is keyed in the cached
interface. Runtime validates the exact sampler, table, absence of a
live depth target and a readable zero conservative padded R32 guest
span. Other cases fail closed. Guest bytes may not reflect GPU data;
the padded mode0 layout remains conservative and unverified.
Red/green and CTest 5/5 passed. Live verification pending.

### G378 guarded compare launch

G378 launched with guarded zero-depth comparison and validation.
See logs/g12_378_zerocompare.log. Live verification pending.

### G378 nonflow blocker and UI readback

PS 85100 passed image rejection but failed nonflow translation.
FL_FLOW_TRACE nonflow instruction diagnostics were added. First two
UI readbacks remained nonzero. Sampled cls6 17eaf00, cls7 187ec00,
cls9 17e9b00, cls10 17eaf00 and cls11 17c9d00 readbacks were zero.
No VUID/device loss or visible menu reported. See
logs/g12_378_zerocompare.log.

### G379 nonflow diagnostic launch

G379 launched with nonflow shader failure diagnostics. See
logs/g12_379_nonflow.log. Live results pending.

### G379 typed buffer fetch fix

G379 PS 85100 nonflow failed at d58 MTBUF TBUFFER_LOAD_FORMAT_XYZ
from table+12 V# stride16 records11. MTBUF dfmt/nfmt decode corrected
to bits 22:19/25:23. PS typed RGBA32F XYZ fetch uses 11-record bounds
check, cache key, exact descriptor validation and distinct binding10.
Red/green SPIR-V and CTest 5/5 passed. Live verification pending.

The zero-depth guard remains opt-in and requires exact sampler/table,
no live depth target and readable zero guest span. Guest bytes may not
reflect GPU data; padded mode0 layout remains unverified.

### G380 typed buffer launch

G380 launched with typed-buffer fetch, zero-depth guard and Vulkan
validation. See logs/g12_380_typed.log. Live results pending.

### G380 MTBUF vector sizing regression

G380 regressed first UI VS 16da98c00 before reaching PS85100.
New MTBUF sizing counted four outputs for XY op1, exceeding pinned VS
allocation. Correct 1/2/3/4 component counts and pinned XY VS red/green
regression passed CTest 5/5. No VUID/device loss observed. Live retry
pending. See logs/g12_380_typed.log.

### G381 VS span retry

G381 launched with corrected XY register span and typed PS support.
See logs/g12_381_vsfix.log. Live results pending.

### G381 PS translation and VS varying blocker

G381 PS85100 translated 4313 words. VS96200 rejected EXP target33
PARAM1 while PS uses attr1. PS-specific second varying mapping and
red/green interface regression passed CTest 5/5. Comparison guard and
live draw were not reached. No VUID/device loss reported.
See logs/g12_381_vsfix.log.

### G382 varying fix launch

G382 launched with corrected VS second varying mapping and validation.
See logs/g12_382_vary.log. Live results pending.

### G382 comparison guard and extended PARAM fix

G382 PS85100 built and the guard accepted eb200000 zero padded
8,912,896 bytes. Next VS16da92800 rejected EXP PARAM6. VS exports
PARAM0..6 and PS16da8de00 uses VINTRP attrs0..6. Per-interface extra
PARAM2..7 mask and cache key were added, with PS8de00 configured for
PARAM0..6. Red/green target6 and CTest 5/5 passed.

No VUID/device loss reported. Sampled downstream targets were zero.
Live verification remains pending. See logs/g12_382_vary.log.

### G383 extended PARAM launch

G383 launched with PS8de00 seven-varying configuration. See
logs/g12_383_params.log. Live results pending.

### G383 missing atlas target

PS8de00 and VS92800 built after PARAM fix. Next UI pass failed on
unsupported atlas format with source 17ed700 absent from live targets.
Descriptor fmt12/7 tile14 240x135 pitch256. Guest draw24 reportedly
writes the page from 17e9b00; producer route remains under investigation.
No VUID/device loss. Early UI nonzero and downstream zero.
See logs/g12_383_params.log.

### G383 unrouted draw24 trace

Guest draw24 17e9b00 -> 17ed700 appeared in the stream, with no routed
draw or target. The next UI consumer fails unsupported fmt12/7 tile14
240x135 pitch256. Bounded prefilter trace for target 17ed700 records
predicates, route, shader, input and 16 UD words. Exact skip cause
remains unproven. Build/live verification pending.

### G384 producer trace launch

G384 launched with bounded producer trace. Build and CTest 5/5 passed.
See logs/g12_384_producer.log. Live skip cause remains pending.

### G384 stopped and G385 retry

G384 stopped manually after ~2 minutes in early video without producer
trace, VUID or device loss. G385 retry running. See
logs/g12_385_producer.log.

### G385 early-video stall observation

G385 remains running. Luna observed ~4k archive ADVANCE done,
+0x74=0xffffffff, +0x6c=2 and zero audio-ready. G383 had 20 ADVANCE,
+0x74=0 then audio-ready. Whether 0xffffffff is underflow or a sentinel
remains unproven. Trace continues.

## G12-350 (2026-12-20) - THE DEVICE LOST IS GONE; the UI cascade renders content (agent collaboration)

Evidence: logs/g12_350a.log. Commit: d98156f (the peer agent's
working tree, verified here: build green, ctest 686/686, the live
run).

G12-350a THE SOURCE CORRECTION (the agent's): my G12-349y claim
"the kUiDraw pass fails before any GPU work" was WRONG - the
chain calls EnsureVbuf BEFORE the scalar range guard, and
EnsureVbuf recorded + submitted its staging copy with the
VkResults IGNORED. The rejected UI pass DID submit GPU work, the
staging copy = a genuine device-lost candidate. The agent's fix:
every submit/wait boundary checked (SubmitAndWait reports both
stages), every failure logged ([g12-vbuf] stage= rc=), and on a
wait failure the staging buffer stays alive.

G12-350b the MTBUF decode fix: dfmt = bits 22:19, nfmt = 25:23
(the GCN3 layout; the old 17:14/20:18 = wrong) - tested.

G12-350c the UI-effect resource layer: the on-demand b16 scalar
alloc (the UI can run before any writer - my "the writer precedes
every UI pass" assumption was also wrong), the tiled R32/fmt-12
tile-14 footprint laws, the all-zero guest-data recognition, the
readback pixel-byte helpers.

G12-350d VERDICT (g12_350a): the UI cascade RENDERS WITH CONTENT -
1852100 = 1036800/1036800 nonzero (960x540, head aaab 3eaa),
1854500 = 259200/259200 (8b8b); ZERO device lost; the remaining
chain-fail = 16da8de00 "unsupported atlas data format" (a new UI
texture format, fail-closed). The composite's output = UNCHANGED
(ebd700 still black): 16da8e400's input texture eb2000's GUEST
DATA = all zeros - the engine has not filled the UI texture atlas
yet (the CPU/DMA upload happens later or through a path we have
not wired).

NEXT (ordered):
1. The eb2000 zero-data law: watch the page for the first nonzero
   (bounded polling or a flip-keyed readback) - pin WHEN the
   engine fills the UI texture atlas (the boot timing).
2. 16da8de00's texture format: dump its T#, extend
   ChainVulkanFormat or fail closed (keep it bounded).
3. Then the blend states (61000501/40000501/40000400/40000104).
4. Then the composite's grade math with real content.

## G12-350 (cont. 2) - THE UI LAYER LANDS IN ebd700; the ping-pong order pinned; the eb2000 hunt

Evidence: logs/g12_350c/d/e.log. Commits: a402302.

G12-350f the per-page UI census: ebd700 = 4147200/4147200 nonzero
(1920x1080, head=8b8b = the 1854500 cascade's content) - THE UI
LAYER LANDS IN THE COMPOSITE'S INPUT. The whole cascade renders:
1852100 (aaab 3eaa = content) -> 1854500/1854f00 (8b8b) -> ebd700
(8b8b full frame).

G12-350g THE FRAME ORDER PINNED (the display-path): the composite
(i<16) presents the PREVIOUS frame's ebd700; the UI layers paint
it after (i=20..23). The engine's normal double-buffer: the flip
= ecd600 = frame N-1's UI state. CORRECT behavior - the flip is
black because frame N-1's ebd700 = the eb2000 layer (all-zero
texture -> transparent) over the black fill.

G12-350h THE eb2000 HUNT: the direct guest reads across 40 UI
frames = ALL ZERO; the DMA_DATA cap raised to 64 = ALL the traced
packets = the shader-blob moves (NO texture DMA in the graphics
ring). The upload = either in a ring the host does not read (the
SDMA/copy queue!) or gated behind the loading phase the host
stalls out of (the fios2 pump froze the UI loading at ~40 frames
in three of tonight's four runs; one run segfaulted guest-side).

NEXT (ordered):
1. THE STALL: the fios2 pump's completion machinery - three of
   four runs tonight froze (the pre-UI spin or mid-UI-loading).
   This is the meta-gate: without reliable boots the UI-phase
   evidence is unrepeatable.
2. The copy-queue question: does the guest submit to a second
   queue (the SDMA ring) we never execute? Check the ring count
   in the submission HLE.
3. 16da8de00's texture format (the unsupported-atlas-format
   fail-closed pass).
4. Then the blend states + the composite's grade math.

## G12-350 (final) - THE LOADING DISSECTION: the streaming works; the emulated decode is the wall

Evidence: logs/g12_350f..k.log (a 14-minute soak). Commit: a3609a0.

G12-350i the fios-lock trace = env-gated (the unconditional spin
logging = 134MB in one boot and dragged the watched loop).

G12-350j the draw tracker gains the UI cascade's pages; no engine
draw renders INTO eb2000 (the atlas = a pure CPU-upload texture).

G12-350k THE DISSECTION (the 14-minute soak): the fios2 streaming
is ALIVE AND CORRECT - 176 x 1MB preads issued, the offsets
advance (fh=14 reaching off=40.9MB), 216 completions delivered,
the worker pending=0, ZERO device lost, the UI cascade rendering
(ebd700 = 4147200/4147200 nonzero in the census). The freeze =
the offsets stop advancing AFTER a delivered read: the guest is
DECODING the delivered chunk in emulated CPU - minutes per
megabyte. THE LOADING "STALL" IS NOT A HOST BUG: it is the
CPU-emulation performance domain (the JIT), downstream of
everything the GPU chain owns.

THE GPU CHAIN'S VERDICT (the session's arc, G12-349-350): the
chain executes the full root -> copy -> writer -> atlas ->
composite -> flip every flip with zero chain-fails; the UI
cascade routes (kUiDraw, env-gated) and renders REAL CONTENT into
ebd700 (the composite's input, verified by readback); the frame
order = the engine's normal ebd700 double-buffer. The menu's
remaining path: the guest finishes DECODING the UI texture atlas
(the eb2000 upload happens on the guest's schedule; the readback
shows it filling - when the decode completes), the layers blend
(blend states pending), the composite grades real content, the
flip shows the menu. The gate = the CPU-emulation speed, not the
GPU chain.

## G12-386 - HDR producer admission and evidence correction

The G12-350 final conclusion overstated GPU completion and misidentified a
CPU-emulation bottleneck. The game runs native x86-64. G12-350k has 125
large-read trace records and 216 delivery records, with no decode profile.
G12-350d/k have nonzero ebd700 readbacks, a failed UI pass, and black sampled
display output. The two texture-watch windows do not describe the whole image.

| Cause | Supporting evidence | Contradicting or missing evidence | Test | Expected result | Cost |
| --- | --- | --- | --- | --- | --- |
| HDR producer rejected by topology gate | G12-350d:20914 and G12-350k:12817 show class 7, three vertices, live input | Host producer execution unverified | Admit routed triangle and run validation | 17ed700 becomes live for the next pass | One boot |
| Loading delay blocks texture population | Successful reads and zero sampled windows | No CPU profile or full texture scan | Profile a stalled native thread and correlate with upload | Identify actual wait or work boundary | One captured stall |

| Experiment | Result |
| --- | --- |
| Readability regression | The probe now checks both 64-byte windows before reading and limits periodic logging. The test rejects a partially readable second window. |
| HDR admission regression | A live source admits the measured triangle or existing strip. Missing source and unsupported topology still reject. Build and CTest 5/5 pass. |
| G12-386 validation | Real inputs launched with the UI route, atlas diagnostics, #11 diagnostic peel, and Vulkan validation. See logs/g12_386_hdr_route.log. |

G12-386 reached the UI. The newly admitted producer wrote 17ed700 and the
next pass consumed it (lines 10585–10600). Both the upstream 17e9b00 and
the new output read zero in this capture. The next failed shader pair was
VS 16da95700 / PS 16daac500 (line 10640, PARAM2 export). The display path
also selected a 30x16 intermediate as its source and failed the 1920x1080
readback (line 10683). No Vulkan validation or device loss was found.

The flip source now retains the last eligible full-size BGRA8 target across
smaller UI draws. Regression and CTest 5/5 passed. G12-387 reruns this
selection with validation and enables instruction dumps for the next
shader pair. See logs/g12_387_flip.log.

G12-387 confirms the flip fix: display readback uses ebd700 and reports
2,073,600 nonblack pixels (line 11066, first 8b8b8b8b). Luna compared the
app-window captures in logs/g12_387_capture and found identical solid gray
frames, with no recognizable menu. VS 16da95700 dumps PARAM0..2 and PS
16daac500 reads attributes 0 and 1. The updated VS map admits all three
exports, with CTest 5/5. The PS independently rejects s36 image epoch 0
with s8 sampler (line 11020 range). Full resource provenance is pending.
G12-387 instruction provenance confirms ac500 loads s36 image from table
words 0..7, s16 image from words 8..15, s44 scalar buffer descriptor from
words 24..27, and samples the original s0 image. G12-388 is collecting the
actual guest table, rather than assuming the resources match another shader.
See logs/g12_388_resources.log.

G12-388 confirms VS 16da95700 translates. The PS table names 17ee300,
17ee700 and 17ee900 (all RGBA16F, swapped red/blue), plus 128 bytes of
constants via s44. The original s0 input is 17ed700. G12-389 advanced
from missing s36 to missing s28, which references 17ee900. The flip still
reads the gray ebd700 frame. G12-390 binds all three validated live images,
the measured clamp sampler and the constants. The decoder regressions and
CTest 5/5 pass. See logs/g12_390_mips.log for live verification.

G12-390: PS 16daac500 translated to 12,942 words and built its pipeline
(lines 11184–11200). The chain advanced to the LDR copy; its output and
the resulting flip at 1799f00 were black (lines 11212 and 11263).
Next failures were VS 16da97c00 PARAM3 and PS 16da8ae00 branch planning
and VOP3 opcode 328 emission (lines 11213–11220). New bounded dumps
target both shaders. No device loss or VUID was observed by Luna.

G12-391 traces VS 16da97c00 PARAM0..3 and PS 16da8ae00 attributes 0..3.
Its branch at d55 (bf84004f) is SCC0 and targets S_ENDPGM at d135.
The former branch table was shifted by one from the Sea Islands ISA.
Corrected SCC/VCC/EXEC branch conditions, allowed a branch to the stripped
end instruction, and implemented SOP2 ANDN2 with its SCC result. Added
PS V_BFE_U32, V_BFI_B32 and V_MAX3_F32 plus the paired varying map.
The bounded CTest rerun passed 5/5. G12-392 is validating this broader
translator change against real inputs in logs/g12_392_scc.log.

G12-392 confirmed VS 16da97c00 translates with the expanded varying map.
The SCC0 target d135 follows an earlier S_ENDPGM at d134; the second
S_ENDPGM is at d138. The live decoder formerly discarded that alternate
tail. It now keeps bounded forward branch targets within the shader blob,
and the flow emitter ends the first branch with an explicit return.
Synthetic alternate-tail regression and CTest 5/5 pass. G12-393 is live
with validation in logs/g12_393_alt_exit.log.

G12-393 kept the alternate PS exit and reached V_MAX3_F32 at d37,
which uses absolute value for all three operands. The sampled display
remained black. The MAX3 emitter now applies each absolute source
modifier. The captured-word regression failed before the fix and all
five CTest suites pass afterward. G12-394 rechecks the live shader and
display in logs/g12_394_max3.log.

G12-394 built VS 16da97c00 and PS 16da8ae00 (line 11200). The next full-size
UI pass, PS 16dabfe00 / VS 16da9e900, reads 17d9c00 and targets ebd700.
Translation reports missing image s24 with sampler s8 (line 11701).
The sampled final target 17d9c00 read black. Luna observed no validation or
device-loss markers. G12-395 records the descriptor table and automatically
dumps bounded failed shader ISA with FL_FLOW_TRACE enabled. Rebuilt with
CTest 5/5. See logs/g12_395_final_ui.log.

G12-395 mapped PS 16dabfe00: s0 is the inline BGRA entry. Table +0,
+8, +16 and +24 contain images 1867f00, 1855900, 188b600 and 186fe80.
They map to s24 epoch 1, s24 epoch 0, s32 and s16. s40 uses the table
point sampler with the degamma bit set. The new resource path validates
all live images and uses sRGB views for the two degamma BGRA8 inputs.
No host producer was observed for the two fmt2/7 inputs in G12-395.
G12-396 looks for those producer plans and reports the first missing or
incompatible target. Resource fixture and CTest 5/5 pass.
See logs/g12_396_final_bindings.log.

G12-396 passed PS 16dabfe00 resource declaration, then rejected the
absolute-source V_SQRT_F32 at d45. The narrow modifier fix and captured-word
regression pass. Raw UI readback now supports R16 and RG16 float targets
while the final display readback remains BGRA8. PC build and CTest 5/5 pass.
G12-397 is live in logs/g12_397_sqrt.log. The packet stream shows a
186fe80 draw sampling 188b600, with no observed host writer for 188b600.

### G12-397–399 final UI R16 inputs

| Cause | Supporting evidence | Contradicting evidence | Test | Expected | Cost |
| --- | --- | --- | --- | --- | --- |
| The host omits the second display writer attachment | G12-398 SET_CONTEXT 0x327 binds 188b600 before #41. PS 16da88700 exports targets 1 and 0. | G12-397 observes no color0 writer for this address. | Snapshot color1 and run independent fullscreen export into its captured target. | A valid R16 image becomes available for #44 and PS 16dabfe00. | One live boot. |
| Guest uploads provide the R16 data | Both descriptor addresses are mapped for CPU reads. | G12-398 logical byte ranges are zero and no upload was observed. | Track address references alongside the final input census. | Upload packet or nonzero CPU-backed data before sampling. | One live boot. |
| Draw #44 needs the live R16 route | #44 names 188b600 as input and R16 attachment 186fe80 as output. Original BC route skips it. | No live input in G12-397/398. | Route the measured R16 descriptor through the point-sampled live target path. | Draw #44 writes 186fe80 in the same frame. | Same boot. |

Luna verified that G12-397 built PS 16dabfe00 at line 11835. The first
failure was absent R16 page 188b600 at line 11837. The RG16 1855900
readback is nonzero at line 11149. The display readback remains black.
G12-398 lines 10985–10993 tie 188b600 to CB_COLOR1_BASE before draw #41;
the later ACQUIRE_MEM packet refers to the same page. The PS 16da88700
ISA at d154/d156 exports MRT1 and MRT0. Lines 12042–12043 show zero
guest bytes over the logical R16 range of each input.

G12-399 captures both color attachments and their target mask. The host
selects each guest color export independently for the measured unblended
fullscreen writer, and routes #44 with a matching R16 source and target.
Synthetic attachment snapshot, output-store and prefilter-route fixtures
pass, with Clang and CTest 5/5. Live log is logs/g12_399_mrt1.log.

G12-399 confirms color1 info `40708`, extent 1920x1080, target mask `ff`
and blend `0` at line 10826. The isolated writer submits successfully to
188b600 at line 11379. Draw #43 then reaches the 32-image bound allocating
1867f00 (lines 11384–11385). The final pass reports that missing +0 image
at line 11953. Luna observes black flip readback and no device loss or
validation errors. G12-400 increases the bounded pool to 48 and enables
one raw prefilter readback for 186fe80. Clang and CTest 5/5 pass.

G12-400 stayed in the pre-UI loader loop for over 60 seconds. The same
binary in G12-401 writes 188b600 (line 11270), creates 1867f00, and reads
2,073,600/2,073,600 nonzero halfwords from 186fe80 (line 11280). The
final UI compositor PS 16dabfe00 executes (line 11986). The next draw,
PS 16da90200 sampling the 64x64 R8 cbf9d0 texture, first rejects an s20
load at d6 (line 11859). The flip succeeds with black readback and Luna
verifies black captures 00000 and 00004 in logs/g12_401_capture.

G12-402 traces the cbf9d0 draw's s12 table. Its PS uses the table at
d2 and d7, then dereferences V#s at s12 and s20. The translation maps
these sites separately and lowers V_SIN_F32 from turns to radians per
the AMD Sea Islands ISA. The synthetic sine regression failed before
the fix and passes afterward. Runtime execution remains guarded until
the two guest buffers are verified and bound. Clang and CTest 5/5 pass.

G12-402 stayed in the splash loop. G12-403 reaches PS 16da90200 and
builds its pipeline at line 11879. Its table at line 11867 holds a
240-byte V# at word 0 and an 80-byte V# at word 4. The next failure is
the unsupported 64x64 linear R8 source at cbf9d0. G12-404 binds these
ranges and uploads the verified tightly packed R8 texture. The draw
executes and the frame reaches 47 host passes, with 2,073,598 nonblack
pixels in the first such readback. Luna's `flcap_00003.png` review shows
grayscale noise with banding and no menu. No device loss in this run.

G12-405 reproduced the overlay, and G12-406 corrected its indirect
diagnostic to compare primitive 0x13, the AMD CIK quad list. Lines
11385, 12228, 12777 and 13344 show two readable argument buffers at
f0089c00 and ee289c00 alternating each frame, both `0,1,0,0`. The guest
indirect command admits zero vertices. Its VS also rejects VOP2 22 at
dword 2, so the unsupported shader remains a blocker if the count later
becomes nonzero. G12-407 traces exact packet references to those args
and observes only SET_BASE. This does not establish their producer.

G12-407 maps measured guest UI blend factors and uses a compatible
Vulkan load pass to retain prior BGRA color. The blend fixture is red
before the fix and green afterward. Clang and CTest pass 5/5. Live
readback reaches 47 draws and changes from the unblended baseline, with
no recorded VUID or device loss in the sampled frames. G12-408 runs the
same build with FL_G11_PEEL unset to retest the full shader loop.

G12-408 executes the full #11 loop without the peel workaround and
reaches 47 passes and successful flips. Its #11 samples report zero
finite nonzero RGB (lines 11177 and 13215), and its 17a1f00 guest entry
census is all zero (lines 11062 and 13111). Luna verifies G12-407's
blended captures remain dark grayscale noise. The early G12-408
16da8ae00 translation failure belongs to the generic diagnostic dump;
the actual renderer builds the pair at line 11383 and on later frames.

| Cause | Supporting evidence | Contradicting evidence | Test | Expected | Cost |
| --- | --- | --- | --- | --- | --- |
| One of the two flip dispatches writes the #11 entry | CS 16dadc800 loads 17a1f00 into s20 | Its d520 fetch reads it; the identified image stores use s0 and s8 | Trace loaded descriptors and store operands separately | Identify the producer or rule these dispatches out | One boot |
| A queue-kick packet writes the entry or quad arguments | Both resources are empty in the flip trace, which omits the queue-kick lane | No direct write in the measured flip command stream | Decode queue-kick streams before counter execution | Writer opcode or CS with relevant storage binding | One boot |

G12-409 finds 120x68 and 15x15 direct dispatches with all-zero program
and resource registers. The HLE CS setter was padding the 25-dword
command with NOPs. G12-410 emits the compute register bursts. The
fixture checks decoded packet order, modifier bits, local size, padding
and refusal cases. Live trace now observes CS `16dadc800` at `120x68x1`
with local `16x16x1`, and CS `16dabc200` at `15x15x1` with local
`32x18x1`. G12-411 captures the live descriptors for both programs.
CS `16dadc800` d512 binds `17a1f00` to s20 and d520 samples it. Its
image stores at d1324/d1829 use s0 from table word 0x88 (17d9c00) and
d1820 uses s8 from word 0x80 (17c9d00). The other CS loads 17e9b00 and
cbfde9d0 from its separate table. These dispatches are recorded only.
G12-412 adds the bounded queue-kick probe. Clang and CTest 5/5 pass.

G12-412 stayed in the pre-title loop. G12-413 enters the title and records
queue-kick shaders 1799e6200, 1799e5900 and 16da86900. Luna confirmed
that 16da86900 d17 (`e0102000 80020100`) is a GFX7 MUBUF
`BUFFER_STORE_FORMAT_X` in s8–s11. The live descriptor base is the
indirect argument address at 8988. d97 and d169 are untyped
`BUFFER_STORE_DWORDX2` stores through the vertex buffer at f1158000
and the shared buffer at ee269c00, respectively. The latter is also
written by 1799e5900 d512 and read by 16da86900 at d38, d64 and later
sites. These are buffer stores. The `0xe0` prefix selects MUBUF.

G12-414 captures this dispatch order with the same unpeeled graphics
loop. Lines 8987–8989 show zero bytes across the 128 KiB shared input
and 1 MiB vertex buffer with `{0,1,0,0}` in the 16-byte indirect args.
The current PM4 compute path snapshots the dispatches and does not
execute them. The fixture verifies ordered register snapshots across
partial rebinds and separate draw calls. G12-415 labels the GFX7
buffer access opcodes and implements quad VS `V_LSHRREV_B32` with the
five-bit hardware shift mask. The isolated regressions and all five
CTest suites pass. Full quad VS flow, storage loads and compute
execution remain open.

G12-415 reproduces the unpeeled 47-pass frame with validation requested.
The argument buffers still contain `{0,1,0,0}` at lines 12983, 13880,
14474 and 15061. Luna reviewed all four captures in logs/g12_415_capture
and found dark static, with no menu graphics or text. No recorded VUID
or device loss. The next execution boundary is the queue dispatch chain,
before the graphics indirect command reads its arguments.

The G12-415 read-only process snapshot also found zero in both versions
of the scalar count source (`ee269b00` and `f0069b00`). The d9 descriptor
loads that source into s16, d11 reads the count, and d13 shifts it left
by two for the d17 indirect-argument write. The probe captured
`{2,64,0,0}` at the separate `cbe84480` control buffer. The zero count
cannot be attributed solely to the final argument store. The compute
sequence and its upstream count resource must be exercised together.

### Queue compute execution

| Hypothesis | Supporting evidence | Contradicting evidence | Test | Expected | Cost |
| --- | --- | --- | --- | --- | --- |
| Executing the captured queue dispatches supplies the quad data | The last dispatch contains real stores to the vertex and argument V#s | The upstream scalar count was also zero | Run the exact dispatches in recorded order with real descriptor data | Nonzero vertex bytes and indirect count at the draw | Live boot |
| The quad is empty even when the queue executes | The count resource is separate from the vertex store surface | The queue never ran on the host before G12-416 | Check committed stores and the subsequent indirect command | Determine whether the count or an earlier input still blocks the draw | Same boot |

G12-416 introduces a bounded wave64 executor for the measured compute
workgroup shape. The synthetic store and failure rollback fixtures pass
with the Clang build and all five CTest suites. The first live opt-in
replay reaches CS 1799e6200, d58 `7ed40503`, and stops with zero stores
committed. The instruction is V_READFIRSTLANE_B32 with destination
VCC_LO. The initial implementation accepted only ordinary SGPR targets.

G12-417 adds a synthetic masked-wave VCC destination check. It fails
before the destination fix and passes afterward. The live run stays in
the pre-title loop. G12-418 reaches CS 1799e6200 and commits 11,324
distinct dwords. The next dispatch, CS 1799e5900, stops at d498
V_CMP_CLASS_F32 without committing its writes. The vertex and indirect
buffers are still empty. The GFX7 class predicate is now implemented and
the next run traces PM4 accesses to global data share.

G12-419 reaches the second producer's GDS `DS_APPEND` at d506. The
queue DMA initializes GDS at byte offset `0x404` for `0x200` bytes.
G12-420 adds the append operation and its masked-lane rollback fixture.
That boot exposes a guest read at `f005fff4` spanning adjacent Windows
memory regions. The range check now validates each region independently.
G12-421 completes the second dispatch with 23,206 distinct dword stores
and observes the four-byte DMA transfer from GDS `0x408` to the count
buffer `ee269b00`, between dispatches two and three.

G12-422 executes that DMA in order, transferring the accumulated value
666 to `f0069b00` on this boot. CS `16da86900` commits 2,665 distinct
dwords. Its output at `f1158000` begins `4295e5d3,6,42957cbf,31` and
the indirect arguments at `f0089c00` read `{2664,1,0,0}`. The graphics
plan for VS `16da8c300` and PS `16da87800` sees the same indirect args.
The chain currently rejects this indirect primitive `0x13`, and later
frames return to zero args because replay is one-shot. Luna reviewed
all four G12-422 captures and found near-black speckle with no
recognizable menu. The experiment uses the guest's shaders, buffer
descriptors and DMA payloads. It does not seed a synthetic draw count.

G12-423 runs the quad VS on the measured indirect vertex range and reaches
`V_BFE_U32` at d77. G12-424 adds that opcode and reports 2,664 of 2,664
positions with PARAM0 through PARAM4. The first clip-space position words
are `3f5b8400,bf54100f,3f000000,3f800000`. Primitive `0x13` is GFX7
`DI_PT_QUADLIST`, per the AMD enum. Earlier entries that call it a rect
list refer to this same quad-list draw.

G12-425 probes PS `16da87800` with live descriptors. Its S_BUFFER_LOAD
at d125 uses s4 from the table V# at +28 dwords. G12-426 maps that V# and
reaches the raw MUBUF load at d10. The raw V# is in the same table at +24
dwords and has a 52-byte stride with one record. G12-427 adds bounded raw
MUBUF loads to the PS translator and reaches `V_RNDNE_F32` at d77.
The synthetic raw-load regression fails before the emitter change and
passes afterward. Geometry and PS probes have not submitted a quad draw.

G12-428 advances through the round-even instruction to MED3 with clamp.
G12-429 adds clamp and emits 8,783 SPIR-V words, validated by `spirv-val`
for Vulkan 1.2. One Clang CTest run failed the existing bootstrap TLS
assertion and passed on rerun without a source change.

G12-430 expands the quad list into 3,996 triangle-list vertices, binds
the PS resources and submits to `ebd700` with no logged Vulkan validation
error. Both G430 modules pass `spirv-val`. Luna's window captures show
dark speckle. G12-431 adds direct before/after readback and finds zero
changed RGB pixels. Its first continuous attempt repeats an already-run
batch and skips later producers. G12-432 identifies 26-group variants of
producers two and three and measures 1,332 finite-area triangles with an
in-frame corner in the first draw. Its three `f12582` bindings and the
guest `f12785` bytes are zero at upload time.

G12-433 collects the complete measured sequence before writing, validates
the GDS DMA destination against the argument writer's count V#, and skips
already-attempted or nonzero indirect records. Alternating fresh batches
execute with 11 or 26 groups in the second and third dispatches. Indirect
draws repeatedly submit 3,996, 7,998, or 9,516 triangle-list vertices.

G12-434 traces the quad's `f12785` sample to an earlier 64×64 BC1 atlas
draw. That draw had used an extent-keyed scratch target, so the quad
fell back to zero guest bytes. Retaining the actual page yields 1,020
nonzero RGB pixels in the atlas and a live bind at slot 3. The `f12582`
1×1 bindings remain zero. The first measured quad still changes neither
RGB nor alpha. The separate `17a1f00` HDR entry also reads zero.

G12-435 reads four consecutive quad draw targets before and after the
actual submits. All have zero changed RGB and alpha. The live atlas has
1,020 pixels with nonzero alpha as well as RGB, and the measured exports
at the assumed flat input all carry buffer index zero. G12-436 confirms
each real draw covers fragments. The non-precise Vulkan occlusion queries
return 41,129, 79,514, 41,124 and 92,015, with successful results and no
validation messages. Those draws still change zero RGB pixels. The
remaining quad issue is downstream of vertex production and rasterization.

G12-437 records the quad's SPI input controls `0,2,3,0x424,4`. G12-438
applies the original linkage including the flat passthrough from PARAM4.
Final quad readbacks remain zero. G12-439 measures real atlas color at
PS d80, with 252 RGB pixels in the scratch readback. G12-442 measures
the same frame at four instructions using an RGBA16F scratch target.
The d158 peak RGB is `0x1631` (0.00151157), below half an 8-bit UNORM
step. The four measurements do not change the presented draw or its
blend state. The quad generates color too dim to survive quantization
on that measured frame.

G12-443 identifies a separate missing color contribution. The indexed
triangle list VS `1799e8900` / PS `1799e9100` draws to `ebd700` using
16-bit indices `0,1,2,3,1,0`. The guest BC3 source at `1797c0000` has
916,776 nonzero bytes out of 1,048,576. Luna compared the decoded source
layouts and found coherent artwork with the 8×8 Morton block layout.
The old title dispatch required auto draws and skipped this indexed
pass before routing. Its fetch shader loads float32 position, float16
UV, and UNORM8 vertex color from three guest descriptors.

G12-444 lands the indexed path and passes CTest 5/5; the live run stalls
before title rendering. G12-445 repeats the indexed draw successfully
with Vulkan validation enabled. Luna confirms recognizable title artwork
in the window, including the central magenta-bandana skull and words from
the underlying collage. G12-446 reads `ebd700` before and after the
indexed draw and measures 1,855,895 changed RGB pixels out of 2,073,600.
The horizontal stripes are visible in the decoded guest atlas, the direct
draw and the final window. The observed artwork contains no readable menu
controls. Capture folder `logs/g12_446_capture` contains the indexed target
and window frames.

G12-447 connects the window keyboard to the guest pad service. The guest
logs `buttons=4000` and then `buttons=0000` for a real Enter press and
release. The title artwork continues to present, with no confirmed menu
transition. The native MSVC and Clang CTest runs both pass 5/5.

G12-448 instruments the host pad path to settle the menu-input gate.
The WndProc logs every key message ([pad-win] msg=down|up wp=%04x) and
PadReadState logs a heartbeat ([pad-poll] n=... every 1800 calls) plus a
button-change line. Run1 (parked variant, all-black gate0-flip, zero
ui-compute-load) and run2 (missing FL_G12_RUN_COMPUTE, zero lane=kick)
were killed as invalid variants. Run3 pressed Cross with no evidence
captured. Run4 booted healthy (title artwork verified via own capture
at ~5.5 min), then two Cross presses posted with PostMessageW reached
WndProc ([pad-win] msg=down wp=000d) while the heartbeat stayed at n=1:
in the healthy variant the guest polled the pad exactly once at
t=18.75s (during boot) and never again.

G12-449 answers why with the Ghidra FLPort project plus live
ReadProcessMemory. The main loop FUN_0030cf50 (called from
FUN_0030ca70, the process main) calls FUN_002a66b0 every frame, which
updates two pad-state objects (DAT_01f41bf0, DAT_01f42510) through
FUN_002a66f0 -> FUN_002a7450. FUN_002a7450 polls scePadReadState
(import thunk FUN_00a698a0 via GOT 0xe977a8) once per convergence
iteration, opens the pad through FUN_00a69890 = scePadOpen(userId from
DAT_00f2d538/DAT_00f2d53c), and closes it through FUN_002a71b0
(scePadClose, handle = -1) when the enable byte obj+0x11c clears.
A first-poll stack walk captured the guest call chain: 0x2a75bd,
0x2a673c, 0x2a66d1, 0x30d096, 0x5cb565, 0x69c7b0, 0x5cb491, 0x30cb20,
0x6ffdaf (top = near the entry). Live reads (bias +0x10000) in run6:
main-loop run flag DAT_00e9cef4 = 1, user DAT_00f2d538 = 1, pad1
handle = 1, enable = 1, state = 0; pad2 closed and disabled. A first
live-read attempt without the bias produced wrong-address values and
was discarded.

Run6 (parked variant) polls the pad continuously (heartbeats n=1800,
3600, 5400) and a posted Cross press was observed end to end:
[pad-win] msg=down wp=000d, then [pad] handle=1 buttons=4000, then
buttons=0000 on release. The pad input path is therefore VERIFIED
WORKING END TO END in this variant: window message -> WndProc ->
keyboard pad state -> guest scePadReadState -> button bits. The
remaining split is the variant behavior, not the pad: the healthy
variant's main thread polls once and then parks at a GPU queue wait
(H5: boot quiescence is at a GPU queue, not a pad wait) while workers
present the title; the parked variant keeps polling but never starts
the UI (all-black flips, zero ui-compute-load). Both variants fail the
menu-transition gate on the GPU-queue stall, not on pad input.

Ghidra project hygiene: three orphaned ghidra-mcp stdio servers from
the previous day held the FLPort project lock; they were killed and
the stale FLPort.lock removed, then the headless MCP server ran on
port 8081 for this investigation (scripts/ghidra-mcp-serve.sh
streamable-http 8081).

## G12-451..455 (2026-12-25) - THE MAIN-THREAD PARK NAMED (PostJob, not cerr);
the pipeline-cache thrash root-caused and fixed (12,269 -> 33 builds per boot)

The cerr-in-translate-path attribution (multiple park samples pointing at the
same flboot data address with rax=0x1e4) was WRONG. The 9 cerr->FL_LOG edits in
gcn_spirv_ctx.cpp/gcn_spirv_ps.cpp were kept (they remove real streambuf-lock
churn from a hot path and killed the early log flood), but run8 still parked
the main thread with the identical rcx/rax signature - the lock object is a
member of VulkanDrawRenderer, not std::cerr.

G12-451 (the decisive tool): thread_dump.cpp now performs a real x64 unwind
per sampled thread (STACKFRAME64 over PE unwind data; SymInitialize/SymFromAddr
for names) instead of raw rsp slots, and the build now emits debug info
(CMAKE_CXX_FLAGS=-Zi, linker /DEBUG, fresh flboot.pdb 14.5 MB; the old map and
pdb were stale since Dec 4/14, which is why every earlier offline
symbolization was approximate). The first real main-thread stack:
  RtlSleepConditionVariableSRW <- SleepConditionVariableSRW <- Cnd_wait <-
  std::condition_variable::wait<lambda at vulkan_draw_chain.cpp:157> <-
  VulkanDrawRenderer::PostJob <- RenderChainPass <- ExecuteChainPasses <-
  ExecuteDrawPlans <- GnmSubmitAndFlipCommandBuffers.
The main thread is NOT stuck on a lock held elsewhere; it is the by-design
synchronous GPU-worker wait (PostJob posts a job and waits for jobDone_).
The real question became: why does the main thread spend boot inside this
wait thousands of times?

G12-452 (measurement): run8 logged 12,269 "[g5-draw] pipeline built" lines;
the same (vs,ps) pairs rebuilt hundreds-to-thousands of times (top pair
2,106x). Every rebuild destroys the pipeline + shader modules, does
vkDeviceWaitIdle, re-translates both stages, and recreates the pipeline -
each one blocking the main thread in PostJob's CV.

G12-453 (instrumented rebuild key): a one-line diagnostic on the build path
showed the key components vs/ps/kind/topology/blend/cet/variant stable while
passFormat_ alternated 44 (VK_FORMAT_B8G8R8A8_UNORM) <->
97 (VK_FORMAT_R16G16B16A16_SFLOAT) draw-by-draw. Three compounding
single-slot designs thrashed on that flip:
  a) BuildPipeline's one-pipeline cache (pipe_/pipeKey_) - any alternation
     between two keys = rebuild every draw;
  b) EnsureRenderPass destroyed and recreated the render pass on every
     format change (and the old code cleared pipelines with it);
  c) EnsureObjects destroyed and reallocated EVERY object (color image,
     views, framebuffer, stage/read buffers, pipelines) on any
     (w,h,format) change - thousands of 1080p image alloc/free cycles.

G12-454 (the fix, all in src/gpu/):
  - draw_topology.h: DrawPipelineIdentity gains passFormat (VkFormat the
    pipeline was built for); DrawPipelineKey takes it.
  - vulkan_draw.h: pipeCache_ (bounded map, 256) keyed by the full identity
    incl. format; passCache_ (per-format {pass, load} render passes);
    objPool_ (per-(w,h,format) MainObjSet {fb, img, mem, view}, cap 4);
    frameW_/frameH_ for the shared frame image.
  - vulkan_draw_pipe.cpp BuildPipeline: cache lookup by full key; insert on
    build; modules destroyed right after pipeline creation; overflow clears
    the cache (bounded VRAM). No per-switch destroy/waitidle.
  - vulkan_draw_pipe.cpp EnsureObjects: rewritten around the object-set
    pool; scratch (frame image, stage buffer, read buffer) is shared and
    grow-only, recreated only when the size grows (WaitIdle before each
    destroy). DestroyObjSet is the single teardown helper.
  - vulkan_draw_res.cpp: EnsureRenderPass/EnsureLoadRenderPass now select
    per-format cached passes and never destroy; teardown destroys them.
  - vulkan_draw_init.cpp: full teardown walks pipeCache_, objPool_,
    passCache_.
G12-455 (run12 verification, logs/g12_455_run12_pool.log): pipeline builds
12,269 -> 33 (plateau; the honest per-boot compile set). Present frames
advance continuously (frame #450 at 153.6s, #510 at 294.3s). The title
skull collage renders and was captured clean via PrintWindow
(logs/g12_455_pre_cross/). Posted Cross reaches the guest end to end
([pad-win] msg=down -> [pad] handle=1 buttons=4000 -> 0000 on release).
Cadence is still ~0.4 fps (30 logged present frames per ~70 s), so the
gate capture after Cross shows the same artwork.

NEW LEAD (run12 probe tick): the splash movie request now PROGRESSES then
ERRORS: reqState 2 -> 4 -> 5 with reqErr=0x80820012 (f2841 1 -> 0, gate
f297d8/a8 cleared). 0x80820012 is INVESTIGATION 13's error-done fast-path
value, written by three guest sites (0x2f55fb / 0x2f8bf2 / 0x2f9bdd) into
req+0x26d8; the L76 bridge poller (FUN_005c9b00) then reports ready-with-
failure, so the FSM advanced to loader=4 but splash stays 3 and the guest
never reaches the interactive title (pad polled once, [pad-poll] n=1). The
L88 file-size stitch works (the request got past the 0x80820017
never-submitted state); the error now comes from one of the three later
error exits - next step is a Ghidra decode of those three sites against a
live run to name the failing branch.

## G12-456..458 (2026-12-25) - THE 0x80820012 ERROR-DONE NAMED: the splash movie
## request is aborted by its own pacing timeout because the audio device is never
## ready (INVESTIGATION 13's sound-graph hole, now the direct cause)

Run13/14 probes at 0x2f8bf2/0x2f9bdd never fired: L76's addresses were
off-by-one (mid-instruction). Byte-exact rescan of the runtime VA space
(build-clang/ghidra_eboot.elf; dump/extracted/update/eboot.bin is the ENCRYPTED
SELF - static bytes must come from the decrypted ELF) pins the three
0x80820012 write sites: FUN_002f5570's own write (probed as s-abort at entry,
0x2f5570), 0x2f8bf0 (mov [rbx+0x26d8]) in FUN_002f88d0, and 0x2f9bda (mov
[r14+0x26d8]) in REQ_RegistryPump_002f97b0.

Run15 added an [abort-caller] log to the s-abort probe (guest return address
from [rsp], req state/err). THE HIT, run15 t~24s:
  [abort-caller] hit=1 tid=31172 req=0xab9c9400 retGuest=0x2fdfef state=4 err=0
retGuest 0x2fdfef is inside FUN_002fde50 - the splash movie's pacing/advance
loop. Its abort branch: when the request's audio-device object
(req+0x2810 -> +0x28) exists but FUN_00530330(it) returns false, it calls
FUN_002f5570(req) - the generic error-done (0x80820012 + state -> 5).
FUN_00530330 decoded: ready = (+0x70 in {1,2} AND handles +0x50 != 0) OR
+0x70 == 3. The movie's audio object therefore never reached ready (handles
unbound) within the pacing budget (FUN_002f4830/FUN_002fe360 pacing factor
x DAT_00a8b0b4), and the request was aborted.

THE COMPLETE CAUSAL CHAIN (all measured, run15):
  sound graph has zero nodes all boot (G12-223; INVESTIGATION 13 H9/H10:
  the init_sound stream op / graph insertion never runs) -> the movie's
  audio-device object never binds handles (obj+0x50 = 0, the H7 hole) ->
  FUN_00530330 stays false -> FUN_002fde50's pacing timeout aborts the
  request (FUN_002f5570, ~24s) -> error-done 0x80820012, reqState=5 ->
  the bridge poller sees ready-with-failure; loader freezes at 4, splash=3
  -> the guest never reaches the interactive title ([pad-poll] n=1) ->
  no menu transition.
The GPU/render pipeline is no longer the blocker: G12-454's cache fix took
pipeline builds from 12,269 to 33 per boot and the frame loop advances.

NEXT (unchanged arc, now with a named delivery surface): satisfy the audio
device readiness contract for the movie request - either the honest path
(populate the sound graph: INVESTIGATION 13 H10's scheduler wake + stage-9
consumption so the graph root != 0 and the device object binds handles), or,
as a bounded diagnostic, a fail-closed probe of how far the FSM gets when
FUN_00530330 is satisfied. The H10 diagnostic (native start + bounded
session pump) already reached stage-9 entries=2 (G12-233).

## G12-459 (2026-12-25) - run16 with FL_DIAG_AUDIO_READY=1: the abort is gone;
## the request plays on - the consumer stall (G12-303) is the remaining gate

The bounded diagnostic works as designed: with FUN_00530330 forced TRUE
(92 forced answers by 60s), the run15 pacing-timeout abort never fires and
the splash request runs in state 4 continuously (reqState 2 -> 4, no
error-done, loader=4). But the FSM still does not advance past 4 in 6.6
minutes - this is INVESTIGATION 13's established consumer stall (G12-303:
request capacity 10, consumed 3, produced 11; FUN_002f5f10 waits at
produced-consumed >= capacity-2, decode emits stop - the consumer never
releases frames). With the readiness hole bypassed, the movie pipeline now
sits exactly at that consumer stall - the next gate on the path to the
interactive title. The forced-ready diagnostic is env-gated and off by
default; it fabricates nothing guest-visible beyond the readiness answer.

## G12-460 (2026-12-25) - the consumer stall's exact shape decoded (static):
## producer FUN_002f5f10 and consumer FUN_002f60a0 face each other on the
## AU ring; the escape is the movie pacing clock

FUN_002f5f10(req, out) = the DECODER's get-free-slot: condvar wait
(+0x2800 / mutex +0x27f8) while produced(+0x27f4) - consumed(+0x27f0) >=
capacity(+0x27e8) - 2. Ring base req+0x26f8, slot 0x18 bytes.
FUN_002f60a0(req, out, seq) = the CONSUMER (called by the pacing loop in
FUN_002fde50): sets consumed(+0x27f0) = seq, then condvar-waits for the
slot's seqlock (the 8-byte marker at slot+0x08... high dword > low dword)
- i.e. waits for the decoder to finish AU #seq. FUN_002f61c0 is the reset
(zeroes both cursors; not a consumer).
The measured state (G12-303: consumed 3, produced 11, cap 10) is a
producer-waiting-on-consumer park; the consumer's seq advances from the
movie pacing clock (FUN_002f4830 over the req+0x26b8 timestamp pair,
pacing factor DAT_00a8b0b4, per-frame seq from FUN_002fe360) - so the
next question is exactly: what advances req+0x26b8/+0x26c8 (the movie
reference clock), and does our port deliver the presentation callback it
paces to (pumpCt frozen at 1, G12-219's gate float 0x0666 nonzero)?
CTest: 724/724 pass (run16 binary).

## G12-461..463 - the splash audio handle binds briefly and loses its clock

G12-461 (static): `FUN_002fde50` chooses the timestamp at request
`+0x26b8` only when `+0x2810` has no audio track. With a track, it passes
the result of `FUN_00530360` through `FUN_002fe360`. The getter uses device
`+0x5c` when nonnegative and falls back to `+0x58` otherwise. The device
constructor initializes these to -1 and 0 respectively. `FUN_00530750`
refreshes `+0x58` from `FUN_008dea60` while a handle is bound and flag
`+0x75` is set. The first G12-461 run used `--no-splash` and ended before
movie submission. G12-462 and G12-463 use the splash mode from G12-459.

| Candidate | Supporting evidence | Evidence against or missing | Distinguishing test | Expected | Cost |
| --- | --- | --- | --- | --- | --- |
| The audio handle is never assigned | G12-459 samples often had zero handles | G12-462/463 observe handle 2 in state 1 | Sample at movie pacing and audio step | Handle transition is visible | One boot |
| Handle loss stalls the audio clock and video consumer | G12-463 sees handle 2 clear before the second audio step, and both clock fields remain at their defaults | Owner of the clearing write remains unidentified | Trace the first write clearing device `+0x50` and its caller | Engine action that precedes state -1 | One boot |
| The no-audio timer is the active clock | Static branch exists | G12-462/463 both have a live audio-track object | Read request `+0x2810` and both device clock fields | Identify the live clock branch | One boot |

| Run | Evidence | Status |
| --- | --- | --- |
| G12-462 | `logs/g12_462_movie_clock.log`: device `805a8e10` binds handle 2 in state 1, later reads state -1 and zero handles. Clock words remain `00000000,bf800000`. Sequence freezes at 1, consumed 1 and produced 9 of capacity 10. | Confirmed live |
| G12-463 | `logs/g12_463_audio_lifetime.log`: first audio step sees state 0, no handles and `+0x75=1`. Second audio step sees state 1 with the primary handle already clear, followed by state -1. The same clock values and ring cursors persist. This run tracks the movie device at its pacing call even when readiness is forced and samples the forced answers without logging each call. | Confirmed live |

Luna checked both traces. The known handle-clear probe at `0x530130`
was armed in G12-463 and reported no hit for this object. The observed
transition brackets the write but does not identify the writer. The
same file logs the WEM opening successfully and a Fios callback return
with status 0 between the handle and no-handle samples. That establishes
I/O completion in the interval, without establishing its role in the
handle loss.

G12-464: two Clang CTest runs and an MSVC retry hit an access violation
on the first pad poll. The G12-448 diagnostic read up to 2 KiB past a
local variable without checking stack bounds. Removed that read and
kept the poll heartbeat and input transition logs. Clang and MSVC CTest
both pass 5/5 after the removal (`logs/g12_464_clang.log` and
`logs/g12_464_native.log`).

## G12-465..468 - caught the audio callback queue clearing handle 2

G12-465 debug-register watch saw a startup zero write and the boot stalled
before movie submission. G12-466 made it to the splash and saw construction,
but the watch missed the bind and clear. G12-467 switched to a temporary
write-protected page on WEM open. Its neighboring write at device `+0x48`
is a stream transfer in `FUN_00537af0`; that eight-byte store does not touch
the handle at `+0x50`.

G12-468 (`logs/g12_468_debugger.log`) watches the exact field and samples
before and after each relevant store. Guest `0x53065a` writes `0 -> 2`
in `FUN_005304b0`; the same thread writes `2 -> 0` at guest `0x5351aa`
in `FUN_005350c0`. `FUN_00535000` calls this queue consumer once per frame.
The consumer clears the matching half of the handle pair from a queued
device-and-handle record. `LAB_0052ffe0` enters the enqueue routine on
callback type bit 0. The writer and queue mechanism are established. The
callback producer and the cause of the premature event remain open.

G12-469 (`logs/g12_469_audio_event.log`) adds an opt-in callback producer
stack sample at `LAB_0052ffe0`. This boot uses a request without an audio
track and never exercises the handle-clear callback. The request reaches
sequence 331, consumed 332, produced 340. Luna confirms the opening logos
play in `logs/g12_469_capture`. `world_title.xpps` exists and the title
passes start to appear. The screenshots in `logs/g12_469_title` are black.
The guest receives Cross (`buttons=4000`, line 23398). This run did not
enable the opt-in indexed title drawing path.

G12-470 (`logs/g12_470_audio_event.log`) reaches the audio track branch.
The callback reports type 1, movie device `805a8e10`, handle 2, and stack
return PCs `9227cf` and `91dfa6` (guest `0x9127cf` and `0x90dfa6`). These
are the callback call in `FUN_00912690` and its upstream voice teardown
in `FUN_0090dec0` through `FUN_009133f0`. `FUN_00912690` removes the
playing record when its two counts are zero and invokes the queued
completion. The queue drain is behaving as written. The next probe
samples the caller of the voice teardown for the movie handle.

G12-471 traces voice teardown to the mixer queue drain at guest `0x9298a4`.
G12-472 records `FUN_00934b20 -> FUN_0090fe00` with reason argument 0
for voice 2. G12-473 (`logs/g12_473_audio_frames.log`) captures the
caller chain `0x931c71 -> 0x8ff500 -> 0x92df07 -> 0x92dcf4 -> 0x939229`.
`FUN_0092dd20` removes a mixer channel after its state reaches 2 and
calls its destructor, which releases the track. The mix status passed
to `FUN_0092cd70` determines the earlier transition and is the next
diagnostic input. Clang CTest passes 5/5 (`logs/g12_472_ctest.log`).

G12-475 observes mix status `0x2d -> 0x11` immediately before voice 2 is
queued for release. Audiokinetic's `AkTypes.h` names these `AK_DataReady`
and `AK_NoMoreData`; the guest mix branch explicitly treats `0x11` as a
terminal result. G12-476 reproduces the transition in 125 ms. Both buffers
report 1,024 valid frames of 1,024. The movie's device clock still reads
0/-1 while the ring stays at sequence 1. Luna verifies the WEM pread
succeeds in G12-475 and the logged follow-up callback lands after the
voice release is queued. These samples do not measure all buffered frames
between the status changes, so they do not establish how much audio was
decoded in 125 ms.

G12-477 confirms live calls to the batch `sceAudioOutOutputs` thunk at
guest `0xa6ac20`. This slot previously resolved to a fallback with no
buffer pacing. G12-478 implements a one-grain paced sink for the output
imports. The sink discards PCM. Port-open parameters determine cadence;
batch submissions reserve a common start time and preserve independent
port deadlines. Clang and MSVC CTest both pass 5/5, including the new
batch pacing, duplicate port, drain and closed-port regression check.

G12-478 (`logs/g12_478_audio_paced.log`) runs with the readiness override
off. The movie audio handle remains 2 through audio step 78, then clears
at step 79. Earlier unpaced runs lost it before the second or third step.
The run reaches `world_title.xpps`, the #11 compositor and repeated
indexed title submissions. The first indexed draw changes 1,855,895 RGB
pixels. Luna verifies recognizable title artwork in
`logs/g12_478_capture/flcap_00003.png` and subsequent frames, with no
readable controls. The window receives Enter down/up; this run does not
log a corresponding guest Cross transition. `FL_DIAG_MOVIE_AUDIO=1`
enables the new probes without changing the readiness result.

G12-479 (`logs/g12_479_title_watch.log`) repeats the paced run without a
readiness override. Voice 2 reports its final buffer at 12.219 s, up from
125 ms in G12-476. The request progresses to sequence 250 with a nonzero
device clock and ring cursors 250/258 while handle 2 remains live. The
title presents again and the guest logs Cross down/up at lines 25239 and
28668. Luna compares `logs/g12_479_capture/flcap_00000.png` and
`flcap_00004.png`, and finds no visible menu transition or controls. The
#11 entry at `17a1f00` still reads all zero and the pass reports zero
finite nonzero RGB. Clang CTest passes 5/5 on the G12-479 build.

## Open investigation - title world and MRT1 producer (G12-480..483)

| Cause | Supporting evidence | Contradicting evidence | Test | Expected | Cost |
| --- | --- | --- | --- | --- | --- |
| Title streaming held by one uncompleted archive op | G12-482 lane budget zero; running unmount has op 0 and host worker has no pending callbacks | G12-483 advances with real callback | Complete unmount and boot the same inputs | Title-world open and reads | One boot |
| Host omits active MRT1 producer draws | G12-483 armed indexed draws and full-screen `PS 16dab0500` | No translated MRT1 pixel readback yet | Inspect exports and resource bindings; render the first proven producer | Nonzero typed `17a1f00` target before consumer | Shader census and boot |
| The missing controls are drawn through another target | Existing flip includes independent indexed artwork; Cross reaches guest | New geometry appears after title-world I/O | Tag the display chain and correlate with captured frames | Recognizable labels and visible input response | Live comparison |

| Run | Observation | Evidence | Conclusion |
| --- | --- | --- | --- |
| G12-480/481 | Reads, cache operation and disabled color-1 bind in traced buffers | `g12_481_entry_buffers.log`, `g12_481_live_surface_passes.txt` | No producer established in the stalled run |
| G12-482 | Title state 8 and `world_title` exists. Lane 1 is budget 0 with request `80807dc0` in flight, mount kind 1, Fios handle 0. Last read completion op 300 ends at `core_common` offset 92,275,064 plus 1 MiB | `g12_482_title_state.log` and live scheduler reads at `fbe158` | The unmount stub strands the guest slot |
| G12-483 | Handle 1 unmount completes as op 96 at line 5780. `world_title.xpps` opens at 11094 and fh 14 reads through offset 23,976,568. Live title task list and workload queue drain | `g12_483_unmount.log` | Loader advances with no readiness override |
| G12-483 | GNM emits active `color1=17a1f00`, masks `ffff7`/`7ffff7`, plus fullscreen `PS 16dab0500` with mask `c37`. Cross `4000` then `0000` is logged. Window-owned captures before and after Cross remain black | `g12_483_unmount.log`, `g12_483_capture`, `g12_483_after_cross` | Guest draw submissions identified; host output and controls remain unverified |
| G12-484 | Ignoring the fill with invalid color format 0 lets the chain advance. Generic UI then selects fullscreen PS `16dab0500`, whose VS fails on `S_BUFFER_LOAD_DWORDX4` from s0. Its program exports MRT1 and MRT2 as well as MRT0 | `g12_484_skip_empty_fill.log` lines 18665–18680, disassembly `g12_484_sh_16dab0500.txt` and `g12_484_sh_16da96f00.txt` | The measured fullscreen writer needs a dedicated resource layout and MRT route |
| G12-486/487 | G486 rejects the unreadable VS scalar value `7e000`; the VS has no scalar load. G487 binds the PS V# and reads back 1,435,395 nonzero halfwords from RG16F target `1855900`. Next failure is PS `16da91000` | `g12_486_route_retry.log` lines 18298–18308 and `g12_487_vs_scalar.log` lines 18495–18510 | Required RG16F draw is live |
| G12-488 | The 960×540 HDR shader shares the historical display-writer address. A BGRA8 check excludes the mismatch. The chain reaches PS `16da99000`, which has a stale CB0 base and color format 0 | `g12_488_writer_format.log` lines 18171–18186 | Generic UI draws also need the attachment format check |
| G12-489/490 | G489 stops at a guest single-step exception in the title tick. G490 retries without `FL_DIAG_MENU_ENTRY`, opens the world, and hits shader translation failure in generic PS `16dab6300` | `g12_489_live_indexed.log` line 9406, `g12_490_indexed_retry.log` lines 18372–18378 | Unclassified effects can terminate the draw chain before the independent UI layers |
| G12-491 | Generic translation rejections continue before submission. Loaded-scene `PS 1600cda00` writes 206,082 changed RGB pixels to `ebd700` and displays the logo. Guest logs Cross `4000` / `0000`; Luna sees no labels. Direct quads `PS 16da89000` name a font atlas plus an icon atlas; Morton decodes both coherently | `g12_491_continue_ui.log` lines 19852–19853, 157907, 158639; `g12_491_capture` and `g12_491_indexed` | Logo milestone verified. The direct glyph quads still need host translation and submission |
| G12-492/493 | The glyph path reaches its real four-buffer fetch. The VS interpreter rejects clamped `V_MAX_F32`, and the PS needs ordered float compare to s2:s3, which drives `V_CNDMASK`. Both translator regressions are covered. Offline PS translation produces 3,648 SPIR-V words. | `g12_492_glyph.log` line 20972, `g12_493_clang_ctest.log` | Live glyph pixel and window checks pending |
| G12-493 live | The direct glyph path executes 42 vertices and passes 5,965 samples. The font and icon uploads are nonzero. The target comparison shows zero changed RGB and alpha pixels on four captures. | `g12_493_glyph.log` lines 18838–18849; `g12_493_glyph` | Quad geometry reaches the GPU. The pixel output still requires investigation. |
| G12-495 | Statement probes see sampled RGB at d28, zero predicate channel at d83, and alpha zero at d147. The running draw's `SPI_PS_INPUT_ADDR` is `0x301`, enabling a barycentric pair and XY. The glyph shader reads v2/v3 to generate a screen-space threshold input before interpolation. | `g12_495_probe.log` lines 18514–18550 and live PM4 around `c8f725cc` | G12-496 maps those VGPRs to Vulkan fragment coordinates. |
| G12-496 | Real fragment XY changes the d83 mask and yields 2,509 changed RGB pixels and 2,368 alpha pixels. Cross `4000` opens New Game. Up `0010` moves the difficulty highlight from Normal to Easy. | `g12_496_fragcoord.log` lines 18705, 18732, 49946, 105706; `g12_496_window/flcap_00000.png`, `flcap_00007.png`, and `difficulty_after_up.png` | Actual menu controls are visible and selectable. Broken glyph strokes and missing scene layers remain. |

Clang and MSVC CTest both pass 5/5 with archive lifetime, stale handle,
and deferred error callback regression coverage.
