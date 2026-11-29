# First Light Host — Phase 1 (Loader + Stub Runtime Scaffold) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the ELF loader, process memory model, NID import registry, and stub-dispatch runtime that will host the game — fully unit-tested against synthetic fixtures, with zero game data required.

**Architecture:** A static library (`fl_host`) providing ELF64 parsing, an address space, and an import registry that resolves (module, library, NID) tuples to stub functions and logs unresolved imports as a JSON worklist. A CLI (`flinspect`) inspects ELF/SELF files. The loader integration test executes a generated x86-64 fixture binary through the full load → resolve → run pipeline.

**Tech Stack:** C++20, clang/clang-cl (hard requirement — `sysv_abi` stubs), CMake ≥ 3.24, CTest. No external dependencies in this phase.

**Spec:** `docs/superpowers/specs/2026-11-29-first-light-native-port-design.md`

## Global Constraints

- clang/clang-cl toolchain only on Windows (`FL_SYSV_ABI` macro required for all stubs).
- No game data in the repo, ever. Tests use synthetic fixtures generated/checked into `tests/fixtures/`.
- All names: files `snake_case`, types `PascalCase`, functions/vars `camelCase`, macros `UPPER_SNAKE`.
- Conventional commits (`feat:`, `fix:`, `test:`, `chore:`). Every task ends in a commit.
- Platforms: Windows 10/11 x86-64 and Linux x86-64 only.
- Silent stubs returning success are forbidden (spec: Error handling). Unresolved imports go to the worklist.

## Phase Map (context — this plan covers Phase 1 only)

| Phase | Sub-project | Own plan written when |
|---|---|---|
| 1 | Loader + stub runtime scaffold | **this document** |
| 2 | HLE core: libkernel, FS/PFS, saves, video out, pad | after real dump available |
| 3 | GPU: GNM→Vulkan + GCN→SPIR-V | after Phase 2 boots to main loop |
| 4 | Audio (ATRAC9) + full input | after Phase 3 first frame |
| 5 | Engine correctness + performance | continuous, formalized after Phase 4 |
| 6 | Ship polish: launcher, settings, packaging | before first release |

Each later phase gets its own plan document. Do not implement Phase 2+ from this file.

## File Structure

```
CMakeLists.txt                      — root build: fl_host lib + tools + tests
src/base/log.h                      — minimal logging macros (FL_LOG/FL_FATAL)
src/base/sysv.h                     — FL_SYSV_ABI macro (sysv_abi attribute)
src/elf/elf_image.h / .cpp          — ELF64 container parsing
src/mem/address_space.h / .cpp      — process address space (VirtualAlloc/mmap)
src/nids/import_registry.h / .cpp   — (module, library, NID) → stub resolution
src/nids/worklist.h / .cpp          — unresolved-import JSON worklist
src/loader/process_image.h / .cpp   — bring-up: map + resolve + entry
tools/flinspect/main.cpp            — dump inspection CLI
tests/test_harness.h                — ~30-line CHECK/CHECK_EQ + registry
tests/fixtures/make_fixture_elf.py  — generates fixture byte arrays + metadata
tests/fixtures/fixture_min.h        — generated: minimal ELF, 2 imports, 2 GOT slots
tests/elf_image_test.cpp
tests/address_space_test.cpp
tests/import_registry_test.cpp
tests/worklist_test.cpp
tests/loader_integration_test.cpp
```

---

### Task 1: Project skeleton and test harness

**Files:**
- Create: `CMakeLists.txt`, `src/base/sysv.h`, `src/base/log.h`, `tests/test_harness.h`, `tests/smoke_test.cpp`

**Interfaces:**
- Produces: `FL_SYSV_ABI` macro (used by all stubs in Tasks 4–6); `CHECK(expr)`, `CHECK_EQ(a,b)` test macros; CMake targets `fl_host` (static lib) and `fl_tests`.

- [ ] **Step 1: Write the failing smoke test**

`tests/smoke_test.cpp`:
```cpp
#include "test_harness.h"
TEST(smoke_arithmetic) { CHECK_EQ(2 + 2, 4); }
```

- [ ] **Step 2: Write the test harness**

`tests/test_harness.h`:
```cpp
#pragma once
#include <cstdio>
#include <vector>
#include <functional>
inline std::vector<std::pair<const char*, std::function<void()>>>& tests() {
    static std::vector<std::pair<const char*, std::function<void()>>> t; return t;
}
struct Reg { Reg(const char* n, std::function<void()> f) { tests().push_back({n, f}); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()
#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); std::exit(1); } } while (0)
#define CHECK_EQ(a, b) CHECK((a) == (b))
```

- [ ] **Step 3: Write root CMakeLists.txt**

```cmake
cmake_minimum_required(VERSION 3.24)
project(firstlight_host CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/clang:-fasm-blocks)
endif()
add_library(fl_host STATIC
  src/elf/elf_image.cpp
  src/mem/address_space.cpp
  src/nids/import_registry.cpp
  src/nids/worklist.cpp
  src/loader/process_image.cpp)
target_include_directories(fl_host PUBLIC src)
enable_testing()
add_executable(fl_tests tests/smoke_test.cpp)
target_link_libraries(fl_tests PRIVATE fl_host)
add_test(NAME all COMMAND fl_tests)
```

(Files listed in `fl_host` don't exist yet — that's Task 2 onward. For this task, create empty stubs for each listed `.cpp` with just `// filled in by task N` comments so the build succeeds.)

- [ ] **Step 4: Write `src/base/sysv.h` and `src/base/log.h`**

`src/base/sysv.h`:
```cpp
#pragma once
#if defined(_WIN32)
#define FL_SYSV_ABI __attribute__((sysv_abi))
#else
#define FL_SYSV_ABI
#endif
```

`src/base/log.h`:
```cpp
#pragma once
#include <cstdio>
#define FL_LOG(...) (std::fprintf(stderr, "[fl] " __VA_ARGS__), std::fprintf(stderr, "\n"))
#define FL_FATAL(...) (FL_LOG(__VA_ARGS__), std::abort())
```

- [ ] **Step 5: Build and run — verify green**

Run:
```bash
cmake -B build -G Ninja && cmake --build build && ctest --test-dir build --output-on-failure
```
Expected: PASS (`fl_tests` runs `smoke_arithmetic`).

- [ ] **Step 6: Commit**

```bash
git add -A && git commit -m "chore: project skeleton, test harness, sysv/log base"
```

---

### Task 2: ELF64 container parsing

**Files:**
- Create: `src/elf/elf_image.h`, `src/elf/elf_image.cpp`, `tests/elf_image_test.cpp`
- Create: `tests/fixtures/make_fixture_elf.py`, `tests/fixtures/fixture_min.h` (generated)

**Interfaces:**
- Consumes: none.
- Produces:
```cpp
namespace fl::elf {
struct Segment { uint64_t vaddr, fileOff, fileSize, memSize; uint32_t flags; };
struct Image {
    uint64_t entry = 0;
    std::vector<Segment> segments;
    std::vector<uint8_t> bytes;
    std::span<const uint8_t> FileSlice(uint64_t off, uint64_t len) const; // empty span if out of range
};
bool ParseElf64(std::span<const uint8_t> data, Image* out, std::string* err);
}
```

- [ ] **Step 1: Write the fixture generator**

`tests/fixtures/make_fixture_elf.py` — writes a valid little-endian ELF64 ET_EXEC: `e_ident`, one program-header table with two `PT_LOAD` segments (vaddr `0x10000` file size 0x80 mem size 0x100; vaddr `0x20000`), `e_entry = 0x10000`. Emits `tests/fixtures/fixture_min.h` containing `inline const uint8_t kFixtureElf[] = {...};` plus `kFixtureEntry`, `kFixtureSegCount`. (The x86-64 code bytes and import table are added in Tasks 4–6; the generator exposes `add_import(nid, got_offset)` and `add_code(bytes)` hooks from the start.)

- [ ] **Step 2: Write the failing parse test**

```cpp
#include "test_harness.h"
#include "elf/elf_image.h"
#include "fixtures/fixture_min.h"
TEST(elf_parses_fixture) {
    fl::elf::Image img;
    std::string err;
    bool ok = fl::elf::ParseElf64({kFixtureElf, sizeof(kFixtureElf)}, &img, &err);
    CHECK(ok);
    CHECK_EQ(img.entry, kFixtureEntry);
    CHECK_EQ(img.segments.size(), kFixtureSegCount);
    CHECK_EQ(img.segments[0].memSize, 0x100u); // zero-fill gap is visible to Task 6
}
```

- [ ] **Step 3: Run test — verify it fails**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: FAIL — `ParseElf64` returns false (unimplemented).

- [ ] **Step 4: Implement `elf_image.cpp`**

Parse `Elf64_Ehdr` (validate `0x7F 'E' 'L' 'F'`, `ELFCLASS64`, `ELFDATA2LSB`), iterate `e_phnum` `Elf64_Phdr`s, keep `PT_LOAD` as `Segment`. `FileSlice` bounds-checks and returns an empty span on violation. Reject malformed offsets with `*err` set, never crash on hostile input (the real dump is trusted-ish, but tooling parses it too).

- [ ] **Step 5: Run test — verify passes, then commit**

```bash
ctest --test-dir build --output-on-failure && git add -A && git commit -m "feat: ELF64 container parsing with fixture-driven tests"
```

---

### Task 3: Process address space

**Files:**
- Create: `src/mem/address_space.h`, `src/mem/address_space.cpp`, `tests/address_space_test.cpp`

**Interfaces:**
- Consumes: none.
- Produces:
```cpp
namespace fl::mem {
enum class Prot { ReadWrite, ReadWriteExecute };
class AddressSpace {
public:
    bool Commit(uint64_t vaddr, uint64_t size, Prot prot);  // false if overlap
    uint8_t* Translate(uint64_t vaddr);                      // nullptr if unmapped
    bool WriteBytes(uint64_t vaddr, std::span<const uint8_t> src);
    uint64_t Size() const;                                   // total committed bytes
};
}
```

- [ ] **Step 1: Write the failing test**

```cpp
#include "test_harness.h"
#include "mem/address_space.h"
TEST(address_space_roundtrip) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x10000, 0x1000, fl::mem::Prot::ReadWriteExecute));
    CHECK(!as.Commit(0x10800, 0x1000, fl::mem::Prot::ReadWrite)); // overlap refused
    uint8_t buf[4] = {1, 2, 3, 4};
    CHECK(as.WriteBytes(0x10000, buf));
    CHECK_EQ(*as.Translate(0x10002), 3);
    CHECK(as.Translate(0x99999) == nullptr);
    CHECK_EQ(as.Size(), 0x1000u);
}
```

- [ ] **Step 2: Run — verify fails**

Expected: FAIL — `Commit` unimplemented.

- [ ] **Step 3: Implement**

Host allocation: `VirtualAlloc(nullptr, size, MEM_RESERVE|MEM_COMMIT, PAGE_EXECUTE_READWRITE)` on Windows, `mmap(nullptr, size, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0)` on Linux. Track ranges in a sorted `std::map<uint64_t, Mapping>`; `Translate` walks it; `Commit` refuses overlaps. vaddr is recorded, not enforced — host pointers are relocated (the mapping is what the loader and stubs use).

- [ ] **Step 4: Run — verify passes, commit**

```bash
ctest --test-dir build --output-on-failure && git add -A && git commit -m "feat: process address space with native executable pages"
```

---

### Task 4: NID import registry

**Files:**
- Create: `src/nids/import_registry.h`, `src/nids/import_registry.cpp`, `tests/import_registry_test.cpp`

**Interfaces:**
- Consumes: `FL_SYSV_ABI` from Task 1.
- Produces:
```cpp
namespace fl::nids {
using StubFn = void (FL_SYSV_ABI *)();
struct ImportKey { std::string module, library; uint64_t nid; };
class Registry {
public:
    void Register(const ImportKey& key, StubFn fn);
    StubFn Resolve(const ImportKey& key) const;   // nullptr if unknown
    std::vector<ImportKey> Registered() const;    // sorted, for tooling
};
}
```

- [ ] **Step 1: Write the failing test**

```cpp
#include "test_harness.h"
#include "nids/import_registry.h"
static int g_calls = 0;
static void FL_SYSV_ABI stubA() { g_calls++; }
TEST(registry_resolve) {
    fl::nids::Registry reg;
    fl::nids::ImportKey k{"libkernel", "libkernel", 0x1122334455667788ull};
    reg.Register(k, stubA);
    CHECK(reg.Resolve(k) == &stubA);
    fl::nids::ImportKey unknown = k; unknown.nid = 0x999;
    CHECK(reg.Resolve(unknown) == nullptr); // unknown must NOT resolve — no silent stubs
    CHECK_EQ(reg.Registered().size(), 1u);
}
```

- [ ] **Step 2: Run — verify fails.**

- [ ] **Step 3: Implement**

Hash map keyed on the exact triple (module, library, nid). No default handler, ever — `Resolve` returning nullptr is the contract Task 5 turns into worklist entries.

- [ ] **Step 4: Run — verify passes, commit.**

```bash
ctest --test-dir build --output-on-failure && git add -A && git commit -m "feat: NID import registry with strict no-default resolution"
```

---

### Task 5: Unresolved-import worklist (JSON)

**Files:**
- Create: `src/nids/worklist.h`, `src/nids/worklist.cpp`, `tests/worklist_test.cpp`

**Interfaces:**
- Consumes: `ImportKey` from Task 4.
- Produces:
```cpp
namespace fl::nids {
class Worklist {
public:
    void Record(const ImportKey& key, uint64_t callerRip); // dedupes; counts hits
    size_t Count() const;
    bool WriteJson(const std::string& path) const;         // false on IO error
};
}
```

- [ ] **Step 1: Write the failing test**

```cpp
#include "test_harness.h"
#include "nids/worklist.h"
#include <fstream>
#include <sstream>
TEST(worklist_dedupes_and_writes) {
    fl::nids::Worklist wl;
    fl::nids::ImportKey k{"libSceGnmDriver", "libSceGnmDriver", 0xABCDEF};
    wl.Record(k, 0x1000); wl.Record(k, 0x2000); // same import, two callers
    CHECK_EQ(wl.Count(), 1u);
    CHECK(wl.WriteJson("worklist_test_out.json"));
    std::ifstream f("worklist_test_out.json");
    std::stringstream ss; ss << f.rdbuf();
    CHECK(ss.str().find("\"nid\":\"0xabcdef\"") != std::string::npos);
    CHECK(ss.str().find("\"hits\":2") != std::string::npos);
}
```

- [ ] **Step 2: Run — verify fails.**

- [ ] **Step 3: Implement**

Hand-written JSON (no dependency): one object per import with `module`, `library`, `nid` (hex), `hits`, `first_rip`, `last_rip`. This file is the project's master task list — every line is an HLE function to implement in Phase 2+.

- [ ] **Step 4: Run — verify passes, commit.**

```bash
ctest --test-dir build --output-on-failure && git add -A && git commit -m "feat: deduped unresolved-import worklist with JSON export"
```

---

### Task 6: Loader bring-up — load, resolve, execute fixture

**Files:**
- Create: `src/loader/process_image.h`, `src/loader/process_image.cpp`, `tests/loader_integration_test.cpp`
- Modify: `tests/fixtures/make_fixture_elf.py` (emit import records + GOT slots + code bytes)

**Interfaces:**
- Consumes: `ParseElf64` (Task 2), `AddressSpace` (Task 3), `Registry` (Task 4), `Worklist` (Task 5).
- Produces:
```cpp
namespace fl::loader {
struct BringUpResult { bool ok; std::string error; std::vector<fl::nids::ImportKey> unresolved; };
BringUpResult BringUp(std::span<const uint8_t> elfBytes, fl::mem::AddressSpace& as,
                      const fl::nids::Registry& reg, fl::nids::Worklist& wl);
// After BringUp, the entry point has been located in `as` and the import
// table patched; the test calls the entry directly via as.Translate(entry).
}
```

- [ ] **Step 1: Extend the fixture generator**

The fixture gains a custom section `.flimports`: N records of `{uint64_t nid; uint32_t module_off; uint32_t library_off}` into its string table, and a `.flgot` array of N 8-byte slots. Its entry code is raw x86-64: for each import i — `call qword [rip + rel32]` targeting `got[i]` — then `ret`. (For an unknown-NID test, one record's NID is left unregistered.)

- [ ] **Step 2: Write the failing integration test**

```cpp
#include "test_harness.h"
#include "loader/process_image.h"
#include "fixtures/fixture_min.h"
static int g_order = 0; static int g_first = 0, g_second = 0;
static void FL_SYSV_ABI stubFirst()  { g_first  = ++g_order; }
static void FL_SYSV_ABI stubSecond() { g_second = ++g_order; }
TEST(loader_runs_fixture_entry) {
    fl::nids::Registry reg;
    reg.Register({"libA", "libA", kFixtureNid0}, stubFirst);
    reg.Register({"libB", "libB", kFixtureNid1}, stubSecond);
    fl::mem::AddressSpace as; fl::nids::Worklist wl;
    auto r = fl::loader::BringUp({kFixtureElf, sizeof(kFixtureElf)}, as, reg, wl);
    CHECK(r.ok);
    auto entry = reinterpret_cast<void (*)()>(as.Translate(kFixtureEntry));
    entry();
    CHECK_EQ(g_first, 1);   // call order preserved
    CHECK_EQ(g_second, 2);
    CHECK_EQ(wl.Count(), 0u);
}
TEST(loader_records_unresolved) {
    fl::nids::Registry reg; // registers nothing
    fl::mem::AddressSpace as; fl::nids::Worklist wl;
    auto r = fl::loader::BringUp({kFixtureElf, sizeof(kFixtureElf)}, as, reg, wl);
    CHECK(!r.ok);                        // unresolvable import must fail loudly
    CHECK_EQ(wl.Count(), 2u);            // both imports hit the worklist
    CHECK_EQ(r.unresolved.size(), 2u);
}
```

- [ ] **Step 3: Run — verify fails.**

- [ ] **Step 4: Implement `process_image.cpp`**

Sequence: `ParseElf64` → `Commit` each segment (zero the `memSize > fileSize` tail — Task 2's test already asserts that gap is visible) → copy file slices → parse `.flimports`/`.flgot` from the image → `Resolve` each record; patch resolved stub addresses into GOT slots; `Record` unresolved into the worklist with caller RIP 0 → if any unresolved, return `ok=false` with the list (spec: hard, actionable failure). Entry point handed back via `as.Translate(entry)`.

- [ ] **Step 5: Run — verify passes, commit.**

```bash
ctest --test-dir build --output-on-failure && git add -A && git commit -m "feat: loader bring-up — map, resolve imports, execute fixture entry"
```

---

### Task 7: `flinspect` CLI

**Files:**
- Create: `tools/flinspect/main.cpp`
- Modify: `CMakeLists.txt` (add `flinspect` executable)

**Interfaces:**
- Consumes: `ParseElf64`, `Worklist` JSON shape (for the `--imports` summary format).
- Produces: `flinspect <path> [--imports]` printing: ELF class/endianness/entry, segment table (vaddr/off/fileSize/memSize/flags), and with `--imports` the import records when present. Exit code 0 on success, 1 with `error: ...` on stderr for unparseable input.

- [ ] **Step 1: Write the failing CLI test**

Add to CMake: `add_test(NAME flinspect_fixture COMMAND flinspect ${CMAKE_SOURCE_DIR}/tests/fixtures/fixture_min.bin --imports)` (the generator also writes the fixture as a `.bin` for this test). Then a CMake `PASS_REGULAR_EXPRESSION` on the test expecting `entry=0x10000` and `imports: 2`.

- [ ] **Step 2: Run — verify fails (no executable).**

- [ ] **Step 3: Implement `main.cpp`**

Read file, `ParseElf64`, print the report. For real `eboot.bin` files (SELF-wrapped), detect the SELF magic and report `self container detected — unwrap step lands with Phase 2` rather than guessing the format: the exact SELF/IMPORT encoding gets recorded in `docs/formats.md` the first time this tool runs against a real dump (this is a verification gate, not a placeholder).

- [ ] **Step 4: Run all tests — verify green, commit.**

```bash
ctest --test-dir build --output-on-failure && git add -A && git commit -m "feat: flinspect CLI for dump/fixture inspection"
```

---

## Definition of Done (Phase 1)

- `ctest` green on Windows (clang-cl) and Linux (clang), zero dependencies.
- The loader executes generated x86-64 fixture code through the full
  load → resolve → run path, and unresolved imports land in
  `worklist.json`.
- `flinspect` parses the fixture; on a real dump it at least identifies the
  container and records findings in `docs/formats.md`.
- Everything above works in a repo with **no game data present**.

## Execution Notes

- Task 1 and Task 7 are independent of Tasks 2–6 after the skeleton exists;
  Tasks 2→3→4→5 are independent of each other and can run in any order;
  Task 6 consumes all of them.
- When the user's dump arrives: run `flinspect eboot.bin --imports`, commit
  the resulting worklist as `docs/worklists/<serial>-<version>.json`, and
  write Phase 2's plan against that real import surface.
