# decisions.md - Architecture Decision Records

Short, numbered, append-only. Do not re-litigate decided rows; add a new ADR
that supersedes if reality changes.

## ADR-001 - GPL-3.0; graphics stack may derive from shadPS4 (2026-11-29)

The graphics translation problem (GNM->Vulkan, GCN->SPIR-V) is already solved
in shadPS4's GPL codebase. Deriving from it saves months and inherits years of
GPU bug-fixing; the GPL obligation (our runtime stays open source) costs
nothing for a non-commercial fan project that must ship tooling-only anyway.
User chose GPL over clean-room explicitly. Runtime code in this repo is
GPL-3.0.

## ADR-002 - Per-game HLE host runtime, not emulation or recompilation (2026-11-29)

PS4's CPU is x86-64: there is nothing to recompile. The game's binary runs
directly as a native process; imported Orbis functions are answered by HLE
stubs; GPU work is translated to Vulkan. Proven by bbport/ReCasted/Driveclub
ports. Full-system emulation excluded by requirement.

## ADR-003 - Windows-first, clang-cl required from Phase 2 (2026-11-29)

Game code uses the Orbis (SysV-like) x86-64 calling convention. MSVC cannot
emit `sysv_abi` functions; clang-cl can (`__attribute__((sysv_abi))`). Phase 1
stubs take zero args so MSVC builds are tolerated (with a CMake warning);
from Phase 2 every stub uses `FL_SYSV_ABI` and the toolchain must be
clang-cl. Linux (clang) is second-class until CI exists.

## ADR-004 - Tooling-only distribution; user-supplied dump; hash-pinned (2026-11-29)

No game data, keys, or firmware in the repo, ever (hard rule in AGENTS.md).
The user supplies their own legally obtained dump (any of: decrypted folder
dump, .pkg/.fpkg base+update, .iso). Build tooling fingerprints it and pins
exactly one release+region+update. Sibling projects survive on this posture.

## ADR-005 - Synthetic-fixture TDD; zero game data to build/test (2026-11-29)

All tests run on generated ELF fixtures (tests/fixtures/make_fixture_elf.py),
checked in so fresh clones build immediately. The loader integration test
executes generated x86-64 code in-process through the full
load->resolve->run path. Real dumps are only ever *inspected*, never required.

## ADR-006 - No silent stubs (2026-11-29)

An unimplemented import must never return fake success - that is how corrupt
game state ships. Unresolved imports are recorded to the JSON worklist (with
caller RIP when known) and are fatal when the game needs the result. The
worklist is the master task list for HLE development.

## ADR-007 - Public homebrew fpkg keysets in-tree (2026-11-29)

**Decision:** The two RSA keysets used for fake-package decryption
(FakeMountImageKeyset, PkgDerivedKey3Keyset) are committed as generated
code (`src/crypto/fake_keyset_data.cpp`), with provenance comments.

**Rationale:** These are not Sony secrets. They are the well-known
keypairs flatz generated for the fpkg format and distributed in every
homebrew pkg tool (LibOrbisPkg `Util/Keys.cs`, pkg2zip, pkg_pfs_tool).
The "fake" mount-image keypair is baked into every fake pkg ever made; the
private half is public by design. Shipping them saves every user from
sourcing them separately and lets the extraction tests exercise the real
decryption path. No game data, no per-title secrets, and nothing that
could decrypt a legitimate retail package is included (retail EKPFS keys
are absent).

**Consequences:** The files carry generated-from headers naming the
source and purpose. Regeneration is scripted; git history records it.

## ADR-008: shadPS4 printf engine + SysV variadic capture (vendored, GPL-2.0-or-later)

The guest is SysV-ABI; clang-cl rejects `va_start` in `sysv_abi` functions,
so the HLE cannot use host `va_list` forwarding for the libc printf family.
`third_party/shad_printf/` vendors shadPS4's `common/va_ctx.h` +
`libc_internal/printf.h` (GPL-2.0-or-later -> GPL-3.0 compatible, "or later"):
variadic stubs capture the SysV register args as named parameters (VA_ARGS)
and the engine walks a reconstructed SysV va_list; the v* family receives
the guest's own va_list pointer directly. Provenance headers in both files;
adapted only for includes/typedefs (recorded there).

Cross-validation: shadPS4's NID registration strings match our DeriveNid
output for independent symbols (memcpy/strlen/sinf + the wiki pairs), a
second-source verification of the NID derivation.

Triage (ADR-006): libc functions with unverifiable signatures (sceLibcMspace*
family, _Dbl/_Flt/_Sin CRT internals, _Stod family, _Getpctype family,
_init_env, catchReturnFromMain, sscanf) and all of sce::Json2 stay
UNREGISTERED until the trap-stub smoke pins their signatures with call-site
evidence - never guessed. MSVC note (ADR-003): register-capture variadic stubs
are exercised on clang-cl only; MSVC tests cover the same engine via the v*
family.

## ADR-013: Guest-call TP shim + self-healing fault recovery
The game's TLS access reads `fs:[0]` and the TCB is established via `wrfsbase` (a host-ABI
contract the PS4 codegen assumes). Windows preserves FS.base across ordinary calls but
destroys it on waitable transitions (pinned by `tests/host_tp_test.cpp`), and async APC/timer
callbacks can clobber it inside guest-only windows. Since the main mapping is RWX for the
driver JIT, per-page DEP shims are unusable; the chosen mitigation is (1) `nids/tp_shim`:
a signature-transparent JIT shim wrapped around every HLE stub that restores the TP around
the call, and (2) flboot's self-healing vectored handler that restores the TP and retries
when an FS-prefixed access faults with a live TCB. Both layers are covered by tests/smoke.
Constraint (session 21, e31cd16/a689a07): the self-heal restores the
FAULTING thread's own recorded TCB (`host::HealThreadPointer`) - never
a global boot TCB. Applying the wrong TCB makes guest TLS reads land in
another thread's data (observed as the NULL-slot crash class), and
SetThreadPointer with a foreign TCB poisons the thread's remembered
value so every later EnsureThreadPointer re-applies the wrong one. A
thread with no recorded TCB is never healed; its fault is real and gets
reported.

Revision (2026-12-06; see PROGRESS.md, Investigation 6): the shim ALSO swaps FS to the thread's
REAL TEB for the duration of the host call (`mov rax,gs:[0x30];
wrfsbase rax` before `call r11`, restore on return) - the HLE-TLS
contract. Guest threads otherwise run host CRT/locale/TLS code with FS
= the emulated TCB, and MSVC thread-local storage (magic-static
init-epochs, locale facets) read garbage - the
`locale::id::_Get_index` crash class (g187-g192). The absolute gs read
needs the SIB form (`65 48 8B 04 25 30 00 00 00`); ModRM rm=101
without SIB is RIP-relative. Guest-code callbacks inside a host callee
must re-enter via `EnsureThreadPointer` (unchanged contract); the RAII
`host::HostFsScope` covers host->guest-callable host paths that need
the swap without the shim (see libvideodec/libfios2 exports).

## ADR-014: Fios2 host design - layered mount + ASYNC completion delivery (2026-11-29, REVISED 2026-11-30 session 26)

**Revision (session 26):** the original SYNCHRONOUS completion contract is
retired. It collapsed the engine's workload state machine (its whole
chain ran inside one submit call, skipping a required phase - see
PROGRESS.md session 26). The contract is now the real-hardware one:
Fios2FireCallback ENQUEUES the completion; a runtime worker thread (the
fios2 worker's role) delivers it via Fios2PumpCompletions(). The pump
also runs at the game's clock/fios2 entries. Tests drive the pump
explicitly (deterministic). Ops still complete at submit (the data is
copied); only the CALLBACK DELIVERY is deferred.
The completion queue holds a mutex for enqueue and batch extraction.
Callbacks run outside that mutex, so a callback can enqueue work for
the next pump.

**Decision:** The libSceFios2 layer resolves the guest's paths (including
the PS4 `/app0/...` convention) against a priority list of extracted game
trees (update over base, supplied via `flboot --game-root`) on the host
filesystem. Fios2 submits do their work at submit (the data is copied,
the op record is complete) but the completion CALLBACK DELIVERY is
deferred: Fios2FireCallback enqueues it and the runtime worker thread
delivers it (Fios2PumpCompletions; also pumped at the clock/fios2
entries). sceFiosOpWait pumps first and succeeds immediately; results
are fetched via sceFiosOpGetActualCount. Time units are host-internal
nanoseconds for both sceFiosTimeGetCurrent and
sceFiosTimeIntervalFromNanoseconds (the game only needs mutual
consistency for deadline math). SceFiosFH is 32-bit and stubs never write
more than 4 bytes at the guest's handle slot.

**Rationale:** The ABI shapes are call-site-pinned (game disassembly:
attr-first calls, 24-byte SceFiosOpAttr, DWORD handle loads) and
cross-checked against public VitaShell/anyps5 prototypes. The completion
contract is the real-hardware one (the fios2 worker thread): the
engine's per-tick state machine must observe the intermediate states
between an op's submit and its callback, and inline delivery collapses
that window (the session-26 root cause). The deferred queue also makes
the callback delivery deterministic for tests (an explicit pump).

**Consequences:** The PSARC archive layer: UNREGISTERED at the ADR's
original writing, REGISTERED since G12-214 (2026-12-14) - the PSARC
reader (hle/psarc) + Fios2Mount::AddArchiveMount expose real entry bytes
(extracted to host temp files) at the mount path, and
SceFiosArchiveMount registers mounts honestly (a parse failure is an
error, never a silent stub). The engine's own archive-op completions
register the dialogue/scrubber psarcs by their manifest shape
(PsarcMountRootForManifest). The deferred callback question (Rationale) is
resolved by ADR-016: completion fires the op's callback exactly once -
without it the game's workload state machines never advance (this was
the session-19 asset stall).

## ADR-015: Boot-advance no-op stubs (2026-11-29)

**Decision:** Where an import's call-site contract is pinned but its real
implementation belongs to a later phase (e.g. GNM), a stub may be
registered that performs no work but returns contract-valid values
(`sceGnmMapComputeQueue`: s32 handle >= 0; 
`sceGnmDispatchInitDefaultHardwareState`: 0 dwords written) and writes
nothing the caller does not own. Each such stub carries its evidence in
its header, and its no-write guarantee is pinned by canary tests. These
stubs are explicitly NOT the later-phase implementation and are replaced
by it.

**Rationale:** Leaving the import trapped halts the boot at the first
call and hides the downstream surface; fabricated success data violates
ADR-006. A no-op with a contract-valid, meaningful value ("nothing done
yet" is a truthful return) advances the boot to reveal the next REAL
requirement - this is how the job-dispatch wake path, not GNM, was
revealed as the true frontier after the GNM init calls went quiet.

## ADR-016: HLE->guest callback invocation + guest-entry TP guard (2026-11-29)

**Decision:** An HLE stub may invoke a guest function pointer (Fios2
completion callbacks are the first family). The callback ABI is
call-site-pinned before registration (ADR-006): the game's own
trampoline and its argument dereference patterns supply the evidence -
Fios2's contract is `cb(userPtr, status, event, code)`, fired exactly
once per op with event==1, status 0 or a negative Fios2 error, and
code == the completion result the guest's own handler records at
op+0x7c (game trampoline file-vaddr 0x202ea0, which forwards rcx
through WITHOUT ever setting it - the ground truth is the END CONSUMER
0x202ec0 (`mov r12d, ecx`), not the wrapper; session 22). Every
host->guest re-entry passes
`host::EnsureThreadPointer()` first: guest code inside a stub runs after
host blocking primitives (fopen/fread) that destroy the wrfsbase FS.base
(ADR-013), and the guard re-applies the recorded TCB before guest entry.

**Rationale:** Without completion callbacks the game's workload state
machines never advance - the asset-stage drain poll waited forever
(session 19's root cause). Invoking guest code from inside a stub is a
new hazard class (host->guest re-entry), and the FS.base destruction is
observed (NULL writes in ntdll with fsbase=0), not theoretical; the
EnsureThreadPointer guard + `ClobberThreadPointerForTest()` make it
testable deterministically.

**Consequences:** Callback-bearing op shapes must be pinned per family
(only Fios2's is, so far) - and PIN EACH FUNCTION FROM ITS OWN CALL
SITE: sibling functions in one library can carry different argument
shapes (Fios2: open/read = attr-first, seek/tell/getsize = FH-first
attr-less - session 22's two crashes). `tests/fios2_callback_test.cpp`
and `tests/host_tp_test.cpp` cover both halves.

**Revision (2026-11-30, session 28):** arg2 is the fios2 OP HANDLE,
not the result status. Ground truth: both wrappers (`0x202ea0`,
`0x204940`) forward the int to the end consumer, which feeds it to
`sceFiosOpGetActualCount` / `sceFiosOpDelete` (thunks `0xa69100` /
`0xa690f0`) - a status value cannot be a handle. The corrected
contract is `cb(userPtr, opHandle, event=1, code)`. Fixed the same
day (session 28b): the deferred queue carries the handle and the
submits create it before firing (`fios2_callback_arg2_is_the_op_
handle_even_on_error`). A companion defect found in the same
investigation: a completion delivered INLINE inside a stub re-enters
the engine's non-nestable fios2 lock dance and wedges the host mutex
(PROGRESS E12-E13) - delivery is therefore worker-thread-only, never
inline (`fios2_stubs_never_deliver_completions_inline`).

## ADR-017: PresentFrame seam - GDI first, Vulkan behind the same seam (2026-11-30)

**Status (2026-12-01, session 30): IMPLEMENTED.**
`src/host/present.{h,cpp}` (Win32 window + StretchDIBits on a dedicated
UI thread, headless test seam) + `src/hle/libgnm_submit.{h,cpp}`
(`sceGnmSubmitAndFlipCommandBuffers`, ABI pinned at guest
0x13fcdd..0x13fd08) presenting registered display buffers through the
seam. The seam is live; the engine's submit has not fired yet (the
post-draw spin gate - PROGRESS.md INVESTIGATION 4).

**Decision:** The splash milestone presents decoded video frames through
a `PresentFrame(pixels, w, h)` seam whose first implementation is a GDI
`StretchDIBits` blit into a Win32 window. Phase 3 swaps in a Vulkan
swapchain presenter behind the SAME interface. (User decision
2026-11-30: "start with gdi then go to vulkan".)

**Rationale:** GNM -> Vulkan is settled (ADR-001) - GDI physically cannot
render game frames, so Vulkan is coming regardless. The question was only
which presenter serves the MILESTONE of first pixels (the game's splash
video: ffmpeg H.264 decode of the .bsf + a window). GDI reaches it in
1-2 days vs 1-2 weeks for a Vulkan swapchain, and ~80-90% of the splash
work is permanent either way (the Win32 window, input, the ffmpeg decode
pipeline, the frame queue - the game plays more videos and cutscenes
later). Only the single blit function is throwaway.

**Consequences:** The presenter interface is the only coupling point -
decode and window code must not include GDI headers beyond the presenter
implementation file. Phase 3 replaces that one file's guts with a Vulkan
swapchain + a staging upload; no callers change. The seam also gives
Phase 3 a reference renderer: a known-good GDI frame next to the Vulkan
one catches swapchain color/stride bugs on day one.

## ADR-018: HLE contract-stub rules - install-order override + deterministic returns (2026-12-01, session 30)

**Decision:** Two hard rules for call-site-pinned contract stubs
(the ADR-006 class that overrides a generated error stub):

1. **Install-order override.** A contract stub MUST be registered AFTER
   `InstallServiceErrorStubs` (the generated error table) - the registry
   keeps the last registration, so installing before it silently
   restores the generic error return. Verified by the boot log: the
   stub's own log line must appear (session 30 lost a debug round when
   `sceAudioOutInit` was installed first and never fired).
2. **Deterministic returns.** Any stub whose return value feeds the
   engine's SIZE or INDEX bookkeeping (buffer sizing, allocation counts,
   capacity math) must return a deterministic value - never a trap
   fallback's register garbage. Session 30 proved the cost:
   `sceFiosArchiveGetMountBufferSize` garbage fed direct-memory
   allocation sizes, which fragmented the pool differently every run
   (the same boot reached 636 lines one run and crashed at 40 the next).
   A constant honest value is strictly better than non-determinism,
   even when the constant is a documented placeholder.

**Rationale:** Both rules address failure modes that look like engine
bugs but are harness artifacts: (1) produces "my fix did nothing", (2)
produces "the bug moves every run". Both cost a full debug round each in
session 30.

**Consequences:** The installer list in `tools/flboot/main.cpp` keeps
contract stubs in a block after the generated error stubs with a
comment. Placeholder returns that feed sizing must carry a comment
naming the follow-up (e.g. the fios2 archive mount's "psarc contents
NOT yet exposed", the GNM draw-init's PM4 NOP placeholder pending the
real 350 register-state blob).

## ADR-019: instant-GPU model for PM4 fence packets (2026-12-01, session 31)

**Status:** Accepted, implemented.

**Context:** the engine's frame loop submits work, then waits on GPU
fence counters written by PM4 `FENCE` packets (header 0xC0054902, 7
dwords, layout byte-verified against the live queue ring - E67).  With
no GPU the counters never advance and the loop spins forever (the
post-draw gate).

**Decision:** the Phase-2 "instant GPU" - counter-writing packets
execute on the CPU at three seams: (1) `sceGnmDingDong` (the queue
kick) executes every fence packet in `[begin, cursor)` of the ring;
(2) `sceGnmSubmitAndFlipCommandBuffers` executes the counter packets
of the submitted FRAME command buffers (the 0xc0044700 EVENT-WRITE
family lives there, not in the ring - INVESTIGATION 5); (3) every GNM
trap dispatch processes pending ring fences (the engine emits and
waits between kicks).  Executed packets write the (address, value)
into guest memory and are NOP-stamped for idempotence; addresses are
validated as committed writable memory before any write.  Families
with byte-verified layouts: 0xc0054902 fences (u64 value), 0xc0044700
event-writes, 0xc0055000 EOP writes; 0xc0055800 is not executed
(layout unverified).  This is an ADR-015-class honest placeholder:
only the counter SEMANTICS the engine's bookkeeping requires are
executed; draw content stays placeholder NOPs until Phase 3.

**Consequences:** the frame loop runs at ~11 fps continuously
(`present frame #N` without bound - MILESTONE 1: steady frame loop).
The model extends to any counter family the loop waits on
(acquire-mem, interrupts).  Phase 3 replaces it with real Vulkan
signals behind the same seam.

Revision (2026-12-06; see PROGRESS.md, G1 command-stream record): the NOP stamp PRESERVES the packet's
count field (0xC0054902 -> 0xC0051000, i.e. opcode/tail reset only).
A bare 0xC0001000 stamp desyncs any later PM4 stream walk (the
consumed packet's payload then decodes as packet headers - measured
live, g207), while a count-preserving NOP keeps every packet's true
length decodable; the CONTEXT_CONTROL class (opcode 0x10) is the
platform's skip shape, so both the executor and the new `src/gpu`
decoder pass over consumed packets cleanly. Idempotence contract
unchanged (tests updated, same guarantees).

## ADR-020: splash display bridge through the ADR-017 seam (2026-12-02, session 32)

**Status:** Accepted, implemented (Milestone 2); **ASTERISK RETIRED
(2026-12-06; see PROGRESS.md, Investigation 6):** the engine drives its
own libSceVideodec chain end-to-end with real data - the movie request ->
the content chain (node+0x38 = raw .bsf bytes) -> read pump -> NAL
scanner -> sub-queue -> decode kicks -> sceVideodecDecode decoding real
splash_america.bsf H.264 (367 AU feeds, 0 crashes, loader=4/splash=3,
g199). The chain required direct maps below 4 GiB, the tp_shim TEB swap,
and the measured AuInfo layout: tag@+0, pointer@+8, size@+0x10,
pts/dts@+0x18/+0x20, counter@+0x28. The initial tag/size interpretation
was corrected after it truncated slices. The host-side
boot trigger still runs by default; `--no-splash` disables it. G5 later
verified engine-driven movie frames through Vulkan with that bridge
disabled, so the bridge is not required for graphics verification.
Title/menu acceptance remains open under Investigation 12.

**Context (historical baseline, 2026-12-02):** the game's own movie
player (`ne/movie.cpp`) drives videos through libSceVideodec and displays
decoded frames through GNM texture draws. At the time, the engine playback
state had not been reached and the placeholder draw path could not show
those frames. By 2026-12-10, G5 verified engine-driven movie rendering
through Vulkan with `--no-splash`; the host bridge remains available but
is no longer required for that verification.

**Decision:** fl::media (Annex-B seam + vendored LGPL ffmpeg backend,
docs/third-party.md) decodes the game's own `splash_america.bsf` and
presents it through `fl::host::PresentFrame` at boot, before the guest
entry owns the loop. This is an ADR-015-class honest bridge: the
window shows the game's own asset through the real decode pipeline;
nothing is faked about the content. The libSceVideodec HLE uses the
same decode backend, so engine playback needs no new decode code. It
makes the bridge unnecessary for rendering, but does not automatically
remove the host trigger from the boot sequence.

**Consequences:** the host bridge plays 1:1 (368/368 frames at the
stream's 30 fps, HALFTONE scaling, DPI-aware). `--no-splash` disables it.
The engine-driven path is separately verified by G5 and does not require
the bridge. The current launcher still invokes the host bridge by default;
its removal or retention as an optional fallback remains a separate
sequencing decision, not a rendering prerequisite.

**UPDATE (2026-12-27, G12-525):** the default flipped - the host bridge is
now OPT-IN (`--host-splash` or `FL_HOST_SPLASH=1`). Verified engine-driven
splash plus the evidence-hygiene rule (a capture must name its producer;
the present seam now tags host-splash vs engine, G12-525) made a
default-on host player a capture-poisoning hazard. This updates the
default, not the decision: the bridge stays available as a diagnostic.

## ADR-021: Vulkan presentation backend behind the ADR-017 seam (2026-12-06, G2)

**Status:** Accepted, implemented (goal ladder G2).

**Context:** Phase 3's goal ladder requires a real GPU behind the
present seam; the Milestone-2 GDI bridge is the fallback, not the
destination. The host has a Vulkan 1.4 runtime (measured: RTX 4060,
loader DLL in System32) and no SDK install.

**Decision:** a runtime-loaded backend (no link-time Vulkan
dependency): `vulkan-1.dll` loads via LoadLibrary, and every function
resolves through vkGetInstanceProcAddr / vkGetDeviceProcAddr in THREE
TIERS - null-instance core, instance-level (only for an instance with
the WSI extensions enabled), device-level (only for a device with
VK_KHR_swapchain). Measured: vkGetInstanceProcAddr(nullptr, name)
returns NULL for everything beyond the core trio. The presenter tries
Vulkan first, falls back to GDI on ANY init failure (--present-gdi
forces GDI; verified live).

Two platform laws were measured on the way and are now contracts:
1. **The device-lost copy-clip law**: VkBufferImageCopy does NOT clip.
   Copying a 1920x1080 frame into a stale 1262x673 swapchain image
   page-faults the GPU and VK_ERROR_DEVICE_LOST surfaces at the NEXT
   submit - which looks like a swapchain-recreation bug and is not.
   The copy extent must fit the image. G5 scales the BGRA source into
   a tightly packed staging buffer that matches the current swapchain
   extent, fitting the whole frame within it and centering any bars.
2. **The swapchain-scoped semaphore law**: a present rejected with
   OUT_OF_DATE leaves the render semaphore signaled (its wait never
   consumed it); re-signaling a signaled semaphore fails the next
   submit. Semaphores are created and destroyed with each swapchain
   generation.

**Consequences:** the engine's own splash presents through Vulkan
(verified live with screenshots: the purple First Light swirl, live
video variance across captures). The host UI thread owns all Vulkan
objects and presents push-driven per arrived frame. G3/G4/G5 build on
this stack (decoded surfaces as sampled images, SPIR-V shaders, the
engine's own draws).

## ADR-022: the movie display path is the video-out FLIP of tiled BGRA buffers (2026-12-06, G3 tiling)

**Status:** Accepted, measured (G3's tiling chapter).

**Context:** G3 needed the decoder surfaces sampled as Vulkan images,
but five probe rounds (PM4 payload scans, SH user-data scans, and full
5.2 GiB committed-window T# sweeps) found NO texture descriptor
referencing the 0xd1000000 decoder-surface family - and none anywhere
else either. The display path had to be something else.

**Decision (all measured, g250-g274):** the splash's display path is
the video-out FLIP: the engine registers two 1920x1080 display buffers
(0xEC568000/0xECD60000, exactly 1920x1080x4 BGRA each) through
sceVideoOutRegisterBuffers with attribute {u64 pixelFormat =
0x8000000020400001 (32bpp sRGB-family; 0x80000000 = the
A8R8G8B8_SRGB-family marker), s32 tilingMode = 0 = TilingMode::Tile
(shadPS4's videoout types: Tile=0, Linear=1), width=1920, height=1080}.
The FLIP of these buffers is what reaches the screen; our port's flip
path already presents them through the ADR-017 seam - at the 2026-12-06 measurement they stayed frozen
zeros because the GPU composite (the YUV->BGRA quad work) was still
counter-bumps. G5 later rendered engine-driven movie video; G12's opaque-
black samples and unsupported atlas path are a separate, newer finding. The display buffer base reaches the GPU through
the SH register block at 0x2F18+ in 256-BYTE-PAGE form
(SET_SH_REG reg=792, value 0x00EC5680 = base>>8).

**The tiling verdict (G3's pinned acceptance item):** decoder surfaces
= LINEAR tight I420 (the videodec contract); display buffers =
TILE-tiled 32bpp sRGB (the GPU writes them tiled; the display
controller untiles at scanout).

**Two platform laws:**
1. **GCN base registers hold addresses in 256-byte pages** (addr>>8).
   Raw-address window scans over PM4 payloads miss every bind; scans
   must include the shifted forms.
2. **In-VEH all-thread dumps are forbidden** (g253-g255): the dumper's
   SafeReadSlots vectorized copy reads past a thread whose guest rsp
   sits near its stack-region top; the nested fault then dies
   unhandled. The L110/L73 snapshots are disabled; the watchdog's
   out-of-VEH dump covers future needs.

**Consequences (current status, 2026-12-10):** G5 renders engine-driven
movie video through Vulkan. The G12 atlas path is a different workload:
its same-frame producer plans are skipped as unknown routes, the reader's
format 12/7 and mode-14 source span are not validated, and the captured
span was all zero. The G3 measurement is historical context, not evidence
that every current guest draw writes initialized pixels.

## ADR-023: the first in-process pipeline compile is gated behind a disposable canary child (2026-12-08, G5 canary verification)

**Status:** Accepted, standing (containment law).

**Context:** the live boot's first inline vkCreateGraphicsPipelines
of the engine's own translated movie pair segfaulted the whole game
process inside the NVIDIA driver. Investigation 8 (E85-E111) later
pinned the fault precisely - the driver dereferences an uninitialized
slot in its own private-heap command-state while recording a
state-change render pass - and exonerated every named environmental
suspect (hooks, implicit layers, the VEH filter, FS-shaped theories,
the canary child itself, the reservation-field shape). The clean-room
--g5rec child with the real pair stays green, so the trigger lives in
a live-only process shape still unidentified.

**Decision:** the renderer NEVER performs its first-time shader
compilation in the live game process. The first pipeline build in a
game session first runs the disposable canary child (flboot
--g5canary, a plain process with no guest loaded) through the full
translate->validate->pipeline-create chain with the same modules. The
live in-process compile runs only behind a green child verdict; a
failing child puts the renderer dormant (draws stay counter-executed)
instead of risking the game's life. The --g5rec instruments (record
cycles with the real pair, the reservation-field replay) extend the
same child for the ongoing investigation.

**Consequences:** a driver bug can cost a fresh process, never the
game session. The gate is a standing containment law - it stays even
after investigation 8 resolves, because the failure shape (the buried
driver fault) made the whole session un-debuggable before it existed.

**Amendment (2026-12-14, G12-190..198):** the gate extends to
EXECUTION. The first pass's draw executes live only after the canary
child has EXECUTED the same modules against the live binding shape
(`FL_G12_CANARY_EXEC`). The child is now 100% VUID-clean under every
A/B (content, age churn, mix, worker thread, validation layer), which
reframed the remaining live-only device loss: G12-196/198 bisected it
to the #11 shader's loop structure (a driver JIT pathology class, not
an API misuse) - the body-once peel keeps the pass alive while the
loop's correct lowering stays open. The canary containment cannot
catch this class (the child never loses the device); the fix must
come from the shader lowering side, and the gate's value here is the
seconds-fast iteration surface it provides.

## ADR-024: kernel-boundary stubs validate handles and return errors (2026-12-08, G6-24..G6-29)

**Status:** Accepted, standing (kernel-contract law).

**Context:** the live boot crashed inside EventFlag::Set's std::mutex
lock with the flag pointer sitting in flboot's own read-only NID-name
string blob (g6_pump12 L3935). The guest had passed a .rdata literal
as an sceKernelSetEventFlag handle; the stubs dereferenced blindly.
After the handle guard landed, the guest kept passing NEW garbage
handles from the same call site (evolving values: heap pointer, more
.rdata literals, 0x80000003, 0x837C) and kept running - the real
kernel's behavior (an invalid id is an ERROR, not a crash) is also
the diagnostic that exposes the guest-side defect.

**Decision:** every kernel-boundary stub that takes an object handle
validates the handle before use and returns the appropriate error
(kErrorEinval / kErrorEsrch) for a non-member. Validation is exact
membership in the live-object registry the create/delete stubs
maintain (g_efTable for event flags), not an OS heuristic - a
VirtualQuery/GetModuleHandleEx plausibility check crashed the test
process and is retired. Rejections log a bounded, rate-capped REJECTED
line and never crash.

**Consequences:** a guest passing garbage becomes guest-visible
kernel errors (which the guest's own error paths may swallow or act
on), the host stays alive, and the REJECTED lines double as the
trace of where the guest's handle source goes bad. New kernel
objects (semaphores, mutexes, condvars, ...) inherit the same law:
create registers, delete unregisters, users validate.

## ADR-025: guest-code pumps run only on guest threads, frame-gated, never under a lock (2026-12-09, G6-20..G6-25, G7-29/30)

**Status:** Accepted, standing (delivery-law).

**Context:** Fios2 completions must be delivered to the guest (guest
callbacks, deliveries, condition broadcasts are guest code). Early
delivery paths ran guest code from host-side contexts and produced three
failure classes: concurrent re-entry racing single-instance statics
(fsbase=0 MSVCP140 crash, G6-22), host waitable transitions clobbering
wrfsbase FS.base under a guest thread (G6-22, fixed by EnsureThreadPointer),
and - the subtlest - a pump scheduled from inside a wait path: CondWait ran
DeliverPendingOps before cv_.wait had released the caller's mutex, so the
delivery tried to take another guest lock while the caller still held the
first one, deadlocking the movie registry guard (0x1f70d40) against the
worker mutex (0x1f70d80) across four threads (G7-29).

**Decision:** guest code runs ONLY on guest threads. The delivery pump is
FRAME-GATED: the primary pump fires from the game's frame-loop tick probe;
a single non-blocking HLE-entry backup shares one process-global
non-blocking guard (a skipped entry is delivered by the next tick); and a
host-side park wake (the fios2 completion worker's periodic loop) releases
the frame loop when it parks outside the pump path. No wait path, no lock
holder, and no host-only context may call the pump: if a wait must deliver,
it wakes another thread that owns the delivery. Pumping from CondWait is
removed outright.

**Consequences:** delivery latency is bounded by the frame loop (or the
wake cadence when parked) instead of being immediate, which is acceptable:
the guest polls its own pending state. The frame-gate explainability
requirement holds: a stalled frame loop stalls delivery, so the park wake
exists precisely for the case where the loop stops flipping while it waits
for a completion (G6-20). Every new HLE wait/lock combination must be
audited against this ADR before adding pump calls.

**Amendment (2026-12-13, G12-143..147):** the fios2 completion worker now
QUALIFIES as a guest thread - it builds its own TLS block from the process
template and carries a recorded TCB for its lifetime (previously it ran
with FS.base = the Windows TEB, which is exactly the corruption class this
ADR exists to prevent). It therefore serves as the parked-side pump
(WorkerPumpTick): while PRESENTS are stalled >100ms (the frame gate now
tracks present attempts, NotePresentTick from PresentFrame - the tick
probe keeps firing after the last present and blinds a tick-driven gate),
the worker drives DeliverPendingOps under the same global guard and
throttle, latched on the first present (early-boot race). Live evidence:
29 [archive-ops] pump lines after the last present where previously zero
(g12_pumpprobe_run1); 2/4 runs non-parked vs ~1/10 baseline. The law's
letter and spirit hold: guest code still runs only on threads carrying a
guest TCB, never under a lock, never from a wait path.

## ADR-026: the #11 menu-shader loop executes body-once peeled behind FL_G11_PEEL=1 (2026-12-14, G12-196..198)

**Status:** Accepted, standing (diagnostic workaround; the correct
lowering is the open follow-up).

**Context:** the #11 menu-producer pass device-lost the live process at
queue-execution time with the real modules (G12-190, 2/2 deterministic).
The bisect ladder exonerated, in order: shader content (G12-192), driver
age (G12-193), injected hooks (G12-195), and image sampling (G12-196 -
the no-sample stub still lost). The loop structure was the trigger: the
body-once peel (the flow emitter emits the loop's body once with no
loop structure, after the opcode-2 back-edge falls through instead of
branching to the unset continue target) executed the draw without loss
every pass (G12-198: the menu draw loop sustained, flips rc=0). The
canary child never reproduces the loss under any condition - a driver
JIT pathology that lives only in the live process shape.

**Decision:** the peel is env-gated (`FL_G11_PEEL=1`) and diagnostic,
never the default. The known-wrong output (the #11 target reads all
zeros - the menu backdrop is black) is recorded as the accepted cost
while the blocker stands. The correct lowering (a bounded unroll with
real breaks, or a per-iteration study of the loop's runtime shape) is
the follow-up that replaces this ADR.

**Consequences:** the menu process survives and presents; the #11
target's content is wrong until the sound lowering lands, so the
screen stays opaque black and the main menu is NOT visible (the
menu-pixel gate remains open). The gate adds one env var to every
live run that must reach the menu phase.
