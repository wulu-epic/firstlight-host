# PROGRESS.md — Live Project Status

**Game:** inFamous First Light (PS4, 2014) · **Approach:** per-game HLE host
runtime (game x86-64 code runs natively; Orbis libs replaced; GNM→Vulkan)
· **Last updated:** 2026-11-29 (session 18 — stall fully decoded: task-queue producers never enqueue; GNM-submit gate identified)

> If you are an agent resuming after context compaction: this file + the last
> 20 commits are your ground truth. Update this file at the end of every
> session — and VERIFY the written result (`git diff`) before committing:
> scripted `str.replace` silently no-ops on drifted text (this file's
> header went stale for 13 sessions that way). Read `AGENTS.md` for
> standards.

## Feature Status

| # | Area | Status | Notes |
|---|---|---|---|
| 1 | Build system + tests (CMake/Ninja/CTest) | ✅ Done | Green on MSVC + clang-cl; `./build.bat`, `./build-clang.bat` |
| 2 | Synthetic ELF fixture generator | ✅ Done | Python, deterministic; fixtures checked in |
| 3 | ELF64/SELF container parsing | ✅ Done | Segments + section lookup; SELF sniffing in flinspect |
| 4 | Process address space (RWX pages) | ✅ Done | VirtualAlloc/mmap, overlap refusal |
| 5 | NID import registry | ✅ Done | Strict resolve-or-null; no silent stubs |
| 6 | Unresolved-import worklist (JSON) | ✅ Done | Master task list for Phase 2+ HLE work |
| 7 | Loader bring-up (load→resolve→execute) | ✅ Done | Executes generated x86-64 fixture in-process |
| 8 | `flinspect` CLI (identify/inspect) | ✅ Done | Container sniffing + ELF report |
| 9 | HLE stub framework seed | ✅ Done | `FL_STUB` macro + registration; no libs yet |
| 10 | Real dump fingerprinting + version pin | ✅ Done | **CUSA00575 base + v1.04 update pinned** (SHA-256 in docs/formats.md) |
| 10a | PKG parsing (header/entries/names) + param.sfo | ✅ Done | `flpkg list/sfo/extract`; layout verified vs both pkgs |
| 10b | Crypto + PFS decryption + full extraction (eboot.bin) | ✅ Done | Verified EKPFS chain + XTS; update eboot.bin (18.1 MB FSELF) extracted |
| 10c | Extraction chain ported to C++ (`flpkg pfs extract`) | ✅ Done | 122 TDD tests; eboot.bin byte-identical to python reference (SHA-256 match) |
| 11 | Orbis HLE: libkernel, FS/PFS, saves | ✅ Done (core) | P2.1-P2.9 + P2.7 Fios2 core + ctype tables + boot-surface stubs live; saves TBD |
| 12 | GNM → Vulkan renderer | 📋 Phase 3 | shadPS4-derived (GPL), see ADR-001; queue-setup stubs live; next after the boot wake path |
| 13 | GCN → SPIR-V shader translation | 📋 Phase 3 | Per-game shader set first |
| 14 | Audio (ATRAC9) + input (DS4 incl. gyro) | 📋 Phase 4 | |
| 15 | Engine correctness (Sucker Punch quirks) | 📋 Phase 5 | The real work — Second Son engine only "boots" in shadPS4 |
| 16 | Ship polish (launcher, FSR/DLSS, settings) | 📋 Phase 6 | |

Legend: ✅ done · 🚧 in progress · ⛔ blocked (needs user input) · 📋 planned

## Current Phase

**Phase 2 complete; the boot surface is cleared. The game runs natively
through CRT init, heap, threads, file I/O (Fios2 over the layered game
roots), and the whole video/GNM init surface (0 traps per run, down from
334) — and now parks in the game's own job-drain poll** (guest 0x388330:
`usleep(1000)` until a job counter hits zero, kicking the dispatcher at
0x38bec0 each round) while 3 worker threads sit parked on CondWait and
never wake. THE CURRENT FRONTIER IS THE JOB-DISPATCH WAKE PATH: find who
should signal those CondWaits when jobs are queued/kicked, and which
stub accepts-and-drops the post (see Next Actions).

Instruments in place: crash forensics + self-healing TP recovery, the
trap log (call-site evidence grade), and the stuck-boot watchdog
(`flboot --watchdog-seconds N` — thread RIP/RSP + stack-slot samples
with stub/guest matching; found this session's stall). 269 tests,
CTest green on both toolchains (verified by running fl_tests).

Remaining surface: the job wake path, the present/flip path (first
pixels: Vulkan clear+flip or the ffmpeg splash video), GNM submit +
cmdproc (Phase 3), the Fios2 remainder (PSARC archive layer, DH/Stat),
and the unverified shapes (Rtc, SystemServiceGetStatus, dialogs, the
VideoOut color family) + sscanf/Json2.

## Next Actions (in order)

1. PRODUCER SIDE (the decoded stall): find who fills the workload list
   the drain poll waits on ([rbx+0x48], fn at 0x386000 / poll caller
   0x386f59) and why the task-queue enqueue+broadcast family
   (0x29f575 cluster) never runs. Then either make the producers run
   (a stub returning wrong state is the prime suspect) or complete the
   GNM path: the poll's wake is sceGnmSubmitDone gated on
   [r15+0x90]==1 ("submits in flight") — pin that gate's setter and
   the submit call shapes from these exact call sites (ADR-006), then
   ADR-015 completion stubs. Method: targeted probes + veneer-inclusive
   call maps (session-18 rules).
2. Present path / first pixels: once jobs run, the flip-status poll
   (0x2379c0) becomes the next gate — wire VideoOut flip completion +
   a Vulkan clear/blit (Phase 3 minimal, shadPS4-derived ADR-001), or
   libSceVideodec over ffmpeg (.bsf = raw H.264 Annex-B) for the
   splash_america.bsf flash screen first.
3. GNM command-processor submit path when the game submits (its queue
   setup is done; submit imports would trap if called).
4. Fios2 remainder + unverified shapes (Rtc, SystemServiceGetStatus,
   dialogs, color family) as the game demands them.

## Recent Log
- **2026-11-29 (session 18 — wake-path investigation, no code, pure
  evidence):** THE STALL IS FULLY DECODED. Runtime truth (probes):
  CondBroadcast/SignalSema/TriggerUserEvent are NEVER called (0 in
  every run) — the wake never happens at all; 5 workers park on ONE
  cond (guest 0x1F51170/mutex 0x1F51168). Park site pinned by a
  live-stack slot scan from inside the wrapped stub (sp[21]=0x2AFD58 =
  call 0x29fd53 + load bias): `task_take` (0x29fcd0) waits while the
  task-queue head (state+0x280) is empty; shutdown flag at +0x260.
  `task_pool_shutdown` (0x29f510) = set flag + CondBroadcast (0x29f575)
  + 1kHz wait for worker exit bits (+0x70 bit2) + join/destroy — never
  ran (its broadcast would have been probed). The drain poll (0x388330,
  second 1kHz loop) waits on [rbx+0x48] (a workload list the kick never
  drains) while kicking the dispatcher 0x38bec0 (entry states 0-4:
  find-by-hash 0x38b6c0 / remove+free 0x3863c0 / free 0x69dce0 /
  range-register 0x62770; tail decrements entry refcounts + zeroes the
  entry count). The poll's conditional wake = **sceGnmSubmitDone**
  (veneer 0x71d710 -> thunk 0xa6a8c0 -> slot 0xe97fb8), gated on
  [r15+0x90]==1 ('submits in flight') — never reached. The surrounding
  veneers = the GNM submit family (AreSubmitsAllowed,
  RequestFlipAndSubmitDone(+ForWorkload), SetGsRingSizes, tess ring,
  MipStats, TriggerCapture, Razor). The job module also holds the
  libSceVideodec splash pipeline (park loops 0x2f7b61/0x2f7dc5;
  CreateDecoder/Decode/Flush/QueryResourceInfo/Reset sites) +
  sceSysmoduleLoadModule — never started (0 traps).
  EVIDENCE-METHOD findings: (1) `jmp thunk` VENEERS hide imports from
  direct call-thunk scans — the GNM submit family was invisible until
  the veneer decode; import maps must include E8->(jmp thunk).
  (2) watchdog stack reads beyond ~512B perturb the boot (2KB reads
  produced a 0xC00000FD crash in ucrtbased with fsbase=0 at ~12s; 64
  slots clean — 1 run each, suggestive). Kept 64 slots.
  FRONTIER: the producer side — who fills the drain list (+0x48) and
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
  guest matching) � the instrument that found the stall. Smoke: 0
  traps/run (was 334). STALL ROOT-CAUSE (FACT): the game's own job-drain
  poll (guest 0x388330: `usleep(1000)` until job counter [rbx+0x48] hits
  zero, kicking the dispatcher at 0x38bec0 each round) runs forever; 3
  worker threads park on CondWait and never wake. The flip-status poll
  (0x2379c0, usleep(1) until numFlipPending==0) exists but is NOT the
  hot path. NEXT: trace the job-queue wake path (who should signal the
  parked CondWaits � the kick dispatcher's job types vs our
  sema/cond/event stubs), then the present path. Also fixed:
  tp_shim TP-survival asserts made deterministic (async-clobber rule;
  flaked 1-in-6). Commits `bc0f779`, `ad620ec`, `3971410`. 269 tests,
  both toolchains green.
- **2026-11-29 (session 16):** P2.7 FIOS2 LIVE � THE BOOT REACHES GNM.
  Evidence-first ABI pinning (skill method): `flinspect --find` + thunk
  scan decoded the game's own call sites (attr-first calls; the fh handle
  loaded with a DWORD read = 32-bit SceFiosFH; the 24-byte OpAttr
  {deadline, callback, userPtr} built at the call site), cross-confirmed
  by VitaShell/anyps5 public prototypes. Implemented (TDD):
  fios2_mount (layered update-over-base roots, /app0/ convention observed
  at the first real open: /app0/art/cache/all_shaders.xpps),
  fios2_handles (FH family + sync-completed op records), libfios2 stubs
  incl. IOFilter ids. Then the ctype family (_Getptolower et al) � the
  boot's per-character string-parse loop hit our trap and produced an
  empty-path open (messenger chain #3); table+1 layout fixed the parse.
  flboot --game-root mounts the extracted trees (base tree extracted
  645 files / 12.7 GB; disk-full mid-extract traced to scratch bytes,
  freed). Smoke now: 9 traps/run (was 334), reaches
  sceVideoOutConfigureOutputMode + sceGnmMapComputeQueue +
  sceGnmDispatchInitDefaultHardwareState before the GNM traps stall it.
  NEXT: Phase 3 GNM � the exact wall the roadmap forecast. Commits
  `d9d448d` + this docs commit. 258 tests green both toolchains.

- **2026-11-29 (session 15):** base-game asset inventory � THE BOOT SPLASH
  IS A VIDEO. New tooling (TDD): PfsVolume FileSize/ReadPrefix +
  OpenFileSource (BlobSource view of volume files � the PFSC stream reads
  without a multi-GB intermediate), pfs_walk::WalkTree, and
  `flpkg pfs ls` (tree listing + 4-byte magic sniff). Base pkg inventory
  (645 files/14 dirs): `splash_america.bsf` is the boot splash and .bsf is
  a raw H.264 Annex-B stream (x264 SEI visible at the head) � first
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
  shapes and the game HANGS there (timeout, no crash) � P2.7's exact
  entry point. Tooling: flinspect --find (NID->slot). Skill +1
  (cookie-placement reveals guest type sizes). Commits `9a27361`,
  `0c957ef`, `312bd94`.

- **2026-11-29 (session 13):** the mutexattr assert resolved end-to-end and
  the boot advanced into thread spawn. Chain: `flinspect --slot` (new;
  `elf::FindImportBySlot`, tested) resolved the asserted call's GOT slots to
  unnamed libScePosix NIDs, and the VERIFIED NID derivation matched the
  assert-named functions exactly (SHA1(name||suffix)): `dQHWEsJtoE4` =
  pthread_mutexattr_init, `mDmgMOGVUqg` = pthread_mutexattr_settype � names
  as FACTS. Implemented (+tests) and the game's Havok assert passes.
  Then: (a) crash-filter self-fault fixed (the TP-heal dereferenced a NULL
  Rip from a call-through-null and masked the real crash with a nested
  fault � now all rip-derefs are guarded); (b) per-thread TLS blocks
  (`loader/tls_template`: BuildThreadTls with layout parity pinned to
  BuildTlsBlock, MakeTlsEntry wired through scePthreadCreate) � workers
  ran with fsbase=0 (FACT from crash evidence). Commits `55dbc10`,
  `7c86661`. OPEN (next): the work-dispatch crash = the game spawns a
  worker whose work function slot is NULL � the spawn-site disassembly
  pins the object {threadHandle, workFn, workArg, name} and workFn is an
  ARGUMENT to the spawn function; trace one level up to see who passes
  null (hypotheses: stale table read vs. stub-returned null vs. game race).

- **2026-11-29 (session 12):** AGENTS.md compliance audit + wake-up
  protocol fix: the catch-up reading list now includes the smart-debugging
  skill as a mandatory every-wake-up read (continuation turns had skipped
  it and paid for it � repetitive inspection before the discriminating
  experiment, unvalidated disassembly treated as evidence, a hypothesis
  asserted as fact). One skill revision-log entry: �7.4 disassembly-anchor
  rule (a decode at a computed address is untrusted until anchored).
  Also this session's audit. Extracted the
  flboot crash forensics into `tools/flboot/crash_diag` and the TP-heal
  policy into testable `src/host/tp_heal` (+tests), fixing the untested
  heal logic and the >250-line tool file. Regression caught during the
  split (the filter was registered BOTH vectored and unhandled; dropping
  the vectored pass silenced crash forensics) � restored, behavior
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
  Fixed-address `AddressSpace::Commit` (host pages AT guest vaddrs —
  non-PIE absolute-addressing contract; Windows 64KB-granule reserve +
  exact page commit; unmappable low addresses fail honestly),
  `loader/self_bringup` (`BringUpSelf` maps LOADs via the SELF segment
  chain at exact vaddrs with recorded low holes; `PatchSceImports`
  patches import slots at moduleBase+rel_offset — ID packing: lib id ==
  lib char index, module id == module char index + 1). Debug findings
  consolidated into smart-debugging §7.4 (raise-site errors carry
  values; synthetic-fixture construction pitfalls: 64-bit shifts,
  explicit NULs, spec-order of encoded fields) + 2 revision-log entries.
  167 tests. Commits 7f9add0, 11742bb, and this docs commit.

- **2026-11-29 (session 8):** P2.2 process-bootstrap core. Research-first
  (shadPS4 GPL): the kernel-style entry contract (EntryParams {argc, pad,
  argv[33], entry_addr}; pushes its first two qwords; rdi=params,
  rsi=exit fn; deliberate 8-byte stack misalignment), the FreeBSD TCB
  shape (fs:[0] self-pointer — corroborated by `mov rax, fs:[0x0]`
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
  by derivation — pthread_mutex_*, clock_gettime, gettimeofday, __error):
  worklist 483/510 named (94.7%). Phase 2 HLE plan written
  (docs/plans/, worklist-driven, stub-policy triage, P2.1–P2.9). P2.1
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
  1-based) — fixed the lib attribution (memcpy → (libc, libc); libkernel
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
  RESULT documented — no plain hash truncation (SHA-1/256/512, MD5 ×
  name-form variants × encodings) matches known community pairs; names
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
  image (eboot.bin SHA-256 693dc185… matches). Debug notes: a use-after-
  move null deref in PfscReader::Open (caught by instrumented bracketing)
  and a test-data collision with the length-driven chunk rules (deflate
  payload must be < blockSize) — neither rose to smart-debugging-skill
  level per its improvement bar (noted here, not in the skill). Synthetic
  fixture builders added (tests/pfs_synth.h, tests/pfs_image_builder.h).

- **2026-11-29 (session 3, tooling):** Adopted the user-supplied
  `smart-debugging` skill as the project's debugging methodology of record
  (`project-skills/smart-debugging/SKILL.md`); AGENTS.md now requires it for
  any non-trivial debugging, with a verified-improvement-only self-improvement
  cycle (Revision log in the skill, evidence required).

- **2026-11-29 (session 3):** Crypto + extraction marathon. Built and
  KAT-verified the crypto stack (SHA-256, HMAC, AES-128 + XTS per IEEE
  P1619, RSA-2048 private decrypt on BCrypt — the BCrypt blob quirks
  (`RSA3` magic, PrivateExponent-last layout) were caught by roundtrip
  tests). Public homebrew keysets generated from LibOrbisPkg Keys.cs
  (provenance documented, ADR-007). Then solved the real EKPFS chain by
  cross-reading flatz pkg_pfs_tool + LibOrbisPkg (chain: dk3 RSA-PKCS1 →
  SHA256(meta||dk3) AES-CBC → RSA-PKCS1 → EKPFS, digest-oracle verified).
  A misplaced PKCS#1 shape gate (checked on the RSA *ciphertext* instead
  of the plaintext) cost a long debug detour — documented in code.
  PFS XTS layer (4 KiB sectors, tweak=LE64 sector index, plaintext first
  64 KiB) decrypts the 2.5 GB update image in 31 s (batched ECB XTS).
  Extracted pfs_image.dat (PFSC v2: raw/zero/2+deflate chunk rules),
  parsed the inner PFS (unsigned-32), and pulled **eboot.bin** (18.1 MB
  fake SELF → ELF @0x160, SCE_DYNLIBDATA imports at 0xf0e9e0). All layouts
  recorded VERIFIED in docs/formats.md. ~60 tests green on both toolchains.

- **2026-11-29 (session 2):** User delivered both pkgs (CUSA00575 USA base
  9.3 GB + update v1.04 2.5 GB). flinspect learned 64-bit file offsets +
  windowed reads (9.3 GB files). Reverse-engineered and VERIFIED the PKG
  layout against both files (big-endian header, 0x20 file entries, name
  table = NUL+cstrings with byte-offset names, param.sfo id 0x1000,
  image key id 0x0020 key-index-3). Built flpkg (blob-source abstraction:
  range reads for 10 GB files, in-memory for tests) + param.sfo reader +
  synthetic PKG fixture generator. Decoded real metadata: TITLE=inFAMOUS
  First Light™, TITLE_ID=CUSA00575, APP_VER=01.04. Located game data:
  outer PFS image at body_offset+body_size in both pkgs (superblock
  unencrypted, seed at +0x370). SHA-256 pin recorded. TDD caught 3 bugs
  (dangling table pointer, SFO key_off semantics, generator miscount).

- **2026-11-29 (session 1):** Project founded. Design spec + Phase 1 plan
  written and approved by user. Decisions: GPL (ADR-001), Windows-first,
  tooling-only + bring-your-own-dump, clang-cl for Phase 2+ (SysV ABI).
  Phase 1 fully implemented and tested:
  - ELF64 parser (segments, sections, bounds-checked, hostile-input safe) +
    deterministic Python fixture generator (checked-in fixtures).
  - Address space (RWX pages, overlap refusal) — TDD caught a real
    WriteBytes past-mapping underflow bug (fixed in dfdce3f).
  - NID import registry (strict resolve-or-null) + JSON worklist (master
    HLE task list, ADR-006).
  - Loader bring-up: maps segments, resolves `.flimports`→`.flgot` GOT
    patches, executes fixture entry in-process; unresolved imports fail
    loudly into the worklist.
  - `flinspect` CLI (container identify: ELF/SELF/PKG/ISO + full report) with
    sniffing logic unit-tested in-library.
  - HLE stub framework seed (`FL_STUB`, SysV ABI).
  - Toolchains verified: MSVC 14.x AND clang-cl (LLVM installed);
    `build.bat` + `build-clang.bat` both fully green.
- **2026-11-29 (pre-session):** Repo, AGENTS.md, docs (architecture,
  decisions, roadmap, testing, formats), LICENSE (GPL-3.0), dump/ scaffold.
