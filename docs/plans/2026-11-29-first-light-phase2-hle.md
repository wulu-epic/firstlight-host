# First Light Host — Phase 2 (HLE Core Runtime) Implementation Plan

> **For agentic workers:** implement task-by-task with heavy TDD (red →
> green → refactor). Steps use checkbox (`- [ ]`) syntax for tracking.
> Read `AGENTS.md` first — the Hard Rules (no god files, no game data, no
> silent stubs) apply to every task.

**Goal:** Run the CUSA00575 v1.04 `eboot.bin` natively up to its first
graphics submission: real code executes on the host, every non-Gnm import
resolves to a host implementation, and the game's init sequence completes
through video-out and pad bring-up.

**Architecture:** HLE libraries under `src/hle/`, one file per Orbis
library, each exposing `registerXxx(Registry&)` (no static-init magic).
Every stub is declared `FL_SYSV_ABI` with its real Orbis signature — game
code calls it directly. Import keys are exactly the
`(module, library, nid)` triples in `docs/worklists/CUSA00575-v1.04.json`
(510 unique imports; 483 named; generated-table coverage independently
rechecked against these names in `docs/formats.md`).

**Tech Stack:** C++20, clang-cl **required from this phase** (SysV-ABI
stubs; `FL_SYSV_ABI` is a no-op on MSVC — ADR-003). MSVC stays green as a
compile smoke only; correctness builds and all ABI-sensitive tests run
under clang-cl. CMake ≥ 3.24, CTest. Win32/POSIX host backends behind
small `src/host/` wrappers where the standard library is insufficient.

**Spec:** `docs/specs/2026-11-29-first-light-native-port-design.md`
**Worklist:** `docs/worklists/CUSA00575-v1.04.json` (master task list)

## Global Constraints

- Hard Rules 1–6 from `AGENTS.md` (no game data; no god files ≤250 target
  / 400 hard ceiling; TDD; small conventional commits; clean code;
  docs-with-code). Evidence citations use commit hashes only.
- **Stub policy (ADR-006), in priority order:**
  1. Real host implementation (preferred).
  2. **Documented-error return** for services that cannot exist on a
     host (network, NP, DRM): return the library's documented failure
     code, log once per NID, and record the call in the worklist. A
     failure return is honest; a fabricated success is forbidden.
  3. Leave unregistered: the import lands in the runtime worklist.
- Every stub takes its real Orbis signature (source: OpenOrbis-PS4-
  Toolchain headers, GPL-3.0 — same policy as the NID name table) and is
  `FL_SYSV_ABI`. Struct layouts are pinned to those headers and recorded
  in `docs/formats.md` as they land.
- Tests use synthetic fixtures and host-side calls only — zero game data
  (Hard Rule 1). NID keys in tests come from `fl::nids::DeriveNid`, never
  copied out of the dump.

## Worklist sizing (target surface, 510 unique imports)

| Library | Count | Phase 2 task |
|---|---|---|
| libc | 99 | P2.6 |
| libSceGnmDriver | 85 | **Phase 3** (excluded here) |
| libkernel | 58 | P2.1, P2.3, P2.4, P2.5 |
| libSceFios2 | 41 | P2.7 |
| libSceNet | 30 | P2.9 (error-stub policy) |
| libSceHttp | 18 | P2.9 (error-stub policy) |
| libSceJson2 | 15 | P2.6 |
| libScePosix | 15 | P2.4, P2.6 |
| libSceVideoOut / Pad / others | 75 | P2.8, P2.9 |
| unnamed | 27 | resolve as encountered (ps4libdoc input) |

## File Structure (new in Phase 2)

```
src/hle/libkernel_time.h/.cpp     — P2.1: time & misc (usleep, gettimeofday, …)
src/host/threads.h/.cpp           — P2.4: thread create/join/yield, TLS keys
src/hle/libkernel_sync.h/.cpp     — P2.3: semaphores, event flags
src/hle/libkernel_equeue.h/.cpp   — P2.3: equeue + user events
src/hle/libkernel_pthread.h/.cpp  — P2.4: scePthread* (+ libScePosix pthreads)
src/hle/libkernel_memory.h/.cpp   — P2.5: direct memory over AddressSpace
src/hle/libc.h/.cpp               — P2.6: C library passthrough
src/hle/libjson.h/.cpp            — P2.6: sce::Json subset (as needed)
src/hle/libfios2.h/.cpp           — P2.7: FS over the extracted PFS tree
src/hle/libvideoout.h/.cpp        — P2.8: video out + flip queue
src/hle/libpad.h/.cpp             — P2.8: pad polling (XInput/SDL backend)
src/hle/libservices.h/.cpp        — P2.9: SystemService/UserService/MsgDialog
src/hle/libnet_error.h/.cpp       — P2.9: documented-error stubs (Net/Http/Np)
src/loader/bootstrap.h/.cpp       — P2.2: stack/TLS/procparam/entry invocation
docs/formats.md                   — struct layouts pinned per task
```

---

## Tasks

### P2.1 Typed stubs + libkernel time tranche

- [ ] Typed registration: `Registry::Register` accepts any
      `FL_SYSV_ABI` function pointer via a small `RegisterFn` template
      (storage cast only; call sites use real signatures). Test: register
      a typed stub, resolve, call it through the resolved pointer.
- [ ] `std::chrono` covers monotonic/wall/sleep — no host wrapper unless
      a platform gap appears.
- [ ] `src/hle/libkernel_time.{h,cpp}` + `registerLibkernelTime(Registry&)`
      for the imported surface: `sceKernelUsleep`,
      `sceKernelGettimeofday`, `sceKernelGetTscFrequency`,
      `sceKernelIsNeoMode` (returns 0 — pinned base-PS4 target, ADR-004).
- [ ] Registration keys must match the worklist triples
      (module `libkernel`, library `libkernel`, `NidValue(name)`); test
      asserts `NidValue("sceKernelUsleep") == 0xc78a73152dd737d6`
      (cross-checks derivation against the pinned worklist).
- [ ] Structs: `SceKernelTimeval` pinned to the OpenOrbis header and
      recorded in `docs/formats.md`.

### P2.2 Process bootstrap (first real-code milestone)

- [ ] `src/loader/bootstrap.{h,cpp}`: build the initial stack (argc/argv,
      envp, Orbis auxv/procparam area from PT_SCE_PROCPARAM), TLS from
      the PT_TLS template, then jump to the ELF entry with `FL_SYSV_ABI`.
- [ ] Reuse the Phase 1 fixture pipeline; extend the synthetic fixture
      with a TLS template + procparam segment (fixture generator update).
- [ ] Milestone test: fixture entry runs, reaches a stub through a
      resolved GOT slot, returns cleanly; hostile/truncated procparam →
      clean error (never crash).
- [ ] Real-eboot smoke (dev-only, not CI): entry reached, first imports
      resolving; record observations in PROGRESS.md by commit hash.

### P2.3 libkernel sync + equeue

- [ ] Semaphores: `sceKernelCreateSema/WaitSema/SignalSema/DeleteSema`.
- [ ] Event flags: `sceKernelCreateEventFlag/SetEventFlag/WaitEventFlag/
      DeleteEventFlag` (host atomics + condvar).
- [ ] Equeue: `sceKernelCreateEqueue/WaitEqueue/DeleteEqueue` +
      `sceKernelAddUserEvent/TriggerUserEvent/DeleteUserEvent`.
- [ ] Tests: producer/consumer races with multiple host threads;
      timeout paths return the documented error codes.

### P2.4 Threads (scePthread + libScePosix pthreads)

- [ ] `src/host/threads.{h,cpp}`: create/join/detach/yield, TLS keys.
- [ ] `scePthreadCreate/Join/Detach/Self/Equal/Yield`, attr init/destroy/
      setstacksize/setdetachstate, mutex/cond family, `Get/Setaffinity`,
      `Get/Setprio` (prio as a no-op-with-log only if the host cannot
      honor it — never a silent fake).
- [ ] libScePosix pthreads (`pthread_*`, `__error`) map onto the same
      host primitives; `__error` returns a per-thread errno slot.
- [ ] Tests: thread lifecycle, mutex exclusion under contention, cond
      wake ordering, TLS isolation.

### P2.5 Direct memory

- [ ] `sceKernelGetDirectMemorySize/AllocateDirectMemory/
      ReleaseDirectMemory/MapDirectMemory`, `sceKernelMprotect`,
      `sceKernelQueryMemoryProtection`, `sceKernelGetPrtAperture`.
- [ ] Backing: `AddressSpace` regions with a simple first-fit allocator
      over the pinned direct-memory budget (budget recorded in
      `docs/formats.md` when pinned).
- [ ] Tests: allocation alignment/size rounding, exhaustion error,
      release/reuse double-free rejection, protection queries.

### P2.6 libc + libSceJson2

- [ ] `src/hle/libc.{h,cpp}`: the 99 imported C functions as thin
      `FL_SYSV_ABI` wrappers over the host C runtime (memcpy → host
      memcpy, etc.). Keep a one-line-per-function table; file stays small
      by splitting (string.h family / stdio family / stdlib family) if it
      approaches the size ceiling.
- [ ] `sce::Json` subset actually used (from the worklist's mangled
      names: Initializer, MemAllocator) — implement only what is imported.
- [ ] Tests: string/math spot checks through the registry; wrapper
      signature sanity (returns/errno behavior).

### P2.7 FS via libSceFios2

- [ ] Mount the extracted game tree (dev flow: `flpkg pfs extract`).
      Path policy: read-only overlay of the game files + a writable save
      directory outside `dump/` (Hard Rule 1).
- [ ] `sceFiosArchiveMount/GetMountBufferSize/Unmount`, DH/IO/OPS
      families the worklist lists (41 imports).
- [ ] Tests: synthetic directory trees (temp dirs), path traversal
      rejection, handle lifecycle.

### P2.8 Video out + pad

- [ ] `libSceVideoOut`: open/register/flip/update-status/submit-flip;
      presentation target decided in the task (host window; Gnm still
      renders nothing — Phase 3 owns GPU). First milestone: clear-color
      frame presented from host-side code through the same flip path the
      game uses.
- [ ] `libScePad`: init/open/read-state/close over a host gamepad
      backend; keyboard mapping for dev.
- [ ] Tests: flip queue state machine, pad state mapping, timeout paths.

### P2.9 Services + impossible-service error stubs

- [ ] `libSceSystemService`/`libSceUserService`/`libSceMsgDialog`/
      `libSceCommonDialog` minimal real behavior (params, splash,
      display-safe-area constants pinned to the target).
- [ ] `libSceNet`/`libSceHttp`/`libSceNp*`/`libSceGameLiveStreaming`:
      documented-error stubs per policy (log once per NID, worklist
      record, return the library's documented failure code).
- [ ] Tests: error codes match the pinned constants; the "no silent
      success" audit test — every registered stub is classified
      (implemented / error-stub) in a checked-in table.

## Definition of Done (Phase 2)

1. The real eboot runs natively from entry through its init sequence to
   the first Gnm submission attempt, with all non-Gnm imports resolving.
2. Both toolchains green; clang-cl is the ABI-correct build (ADR-003).
3. `docs/formats.md` carries every pinned struct layout; PROGRESS.md
   records milestones by commit hash.
4. The worklist's remaining entries are Gnm-only (→ Phase 3) or
   explicitly classified error-stubs.

Do not implement Phase 3 (GPU) from this file.
