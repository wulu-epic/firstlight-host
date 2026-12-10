# testing.md - Test Conventions

## The rules

1. **TDD, always.** Write the failing test first (red), implement minimally
   (green), refactor. Commits show the test landing with the behavior.
2. **Zero game data.** All tests run on synthetic fixtures from
   `tests/fixtures/`. A fresh clone must build and pass with no `dump/` present.
3. **Deterministic.** No network, no clocks, no randomness, no shared state
   between tests. A test that passes "usually" is a broken test. Where a
   module owns a process global (the fios2 handle table, the deferred
   completion queue), the fixture RESETS it at setup and teardown - the
   isolation is by convention and the reset is part of the test's contract.
4. **One test file per source file:** `src/foo/bar.cpp` -> `tests/bar_test.cpp`.
5. **Every task in a plan** ends with `ctest --test-dir build --output-on-failure`
   fully green, then a commit.

## Harness

`tests/test_harness.h` - a ~30-line registry: `TEST(name) { CHECK(expr);
CHECK_EQ(a,b); }`, auto-registered, run by `tests/main.cpp`. No external
frameworks (deliberate: zero deps, instant builds).

`tests/main.cpp` also installs a crash-context filter (Windows): a test
crash prints the faulting test's name and the exception context to stderr
before the normal crash path (a segfault under CTest otherwise loses the
buffered context - skill §7: instrument for truth). Ops that must run
under hazardous conditions (a fake thread pointer) go through
`tests/seh_op_runner.h` so a fault is recorded, not fatal; its
`RunOpTpCheck` is the shared TP-preservation doctrine (guilty only on a
triple clobber with restoration between AND a clean no-op control
window - the residual Windows APC-noise flake and its candidate fixes
are documented in the header). Current suite: **567 tests (clang) / 566
tests (MSVC)** (MSVC is second-class per ADR-003).
The Vulkan loader tests (G2) exercise the three-tier resolution
contract against the live runtime and the honest missing-runtime
fallback, and skip cleanly on hosts without the runtime.
The G4 driver-acceptance test (L156) creates a real instance/device
and calls vkCreateShaderModule on the trivial control and both
synthetic movie modules - the driver must accept the emitted SPIR-V,
not merely parse it structurally (it skips on hosts without the
runtime/WSI).
The shader cache tests (L157) pin the hash stability, the
layout-hash sensitivity (a dfmt change hashes differently; a
literal-only change does not), the FIFO eviction, and the
cache-hit/no-per-frame-recompile counters.
G5 tests check compressed MRT color export, Position Y orientation, and
BGRA aspect fit on wider and taller swapchains. The submit suite also
exercises renderer shutdown through the CTest process exit status.
The readback allocation test checks cached coherent memory preference,
allowed memory indices, and the coherent fallback.
The G7 draw-topology tests pin the observed guest values (4 = triangle
list, 6 = triangle strip), reject unsupported values for title draws, and
preserve the movie path's legacy triangle strip. A regression verifies full
pipeline identity comparison for shader addresses, input kind and topology.
Media tests (8) cover the I420->BGRA
converter, the splash player's pacing with fakes, and real H.264
decode of the synthetic `tests/fixtures/tiny_splash.h264` (compiled
only when the vendored ffmpeg is present - FL_HAVE_FFMPEG; the
libvideodec AuInfo fixture pins the live-measured engine layout
the g201-measured layout: tag@+0, ptr@+8, SIZE@+0x10, pts/dts@+0x18/+0x20 = -1, L144). GNM
state-emitter contracts (8) pin every Set*/Update* span/advance pair;
service contracts pin the one-shot login event and the status
eventNum answer; math pins __isfinitef. libvideodec (4) pins the six movie-decoder
pump contracts over fake backends - included regardless of the
vendored ffmpeg (FL_HAVE_FFMPEG only gates flboot's factory).
libgnm_pm4_census (4) pins the unknown-family census; libgnm_relmem
(3) pins the RELEASE_MEM counter-write + WAIT_REG_MEM completion
contracts. gcn_decode (5) pins the GCN3 encoding cascade + opcode
fields + the OrbShdr binary-info tail walk; gcn_inst (13) pins the
operand-level decode (the shadPS4 operand-field code space, the
per-encoding operand/control extraction, the literal-dword rule, the
HasAdditionalLiteral rule - v_madak_f32/v_madmk_f32/s_setreg_imm32_b32
carry an extra literal dword, shadPS4 decodeLiteralConstant - and the
literal-aware s_endpgm walk); gcn_names (3) pins the shadPS4
opcode-name tables over the movie pair's (encoding, opcode) surface
plus the complete SOPP/VINTRP families - all live-anchored to the
movie shader streams (L148/L149/L151), synthetic fixtures only.
spirv_writer (6) pins the SPIR-V word-stream structure (the module
header, the (wordcount<<16)|opcode packing, the id bound, string
words, memoized types/constants) - the SPIR-V numbers are pinned
against the SPIRV-Headers grammars, not memory (L152);
gcn_spirv (6) pins the movie-PS translation (the straight-line op
mapping, the interface declarations, the VOP3 canonicalization, and
the unsupported-opcode rejection) - live-validated on the real movie
PS (L154); the VS translator (2) pins the movie-VS shape (the texel
fetches, the sad index bump, the Position/param exports) -
live-validated on the real movie VS (L155).
## Fixtures

`tests/fixtures/make_fixture_elf.py` (Python 3, stdlib only) generates
deterministic synthetic ELFs and their expected metadata:

- `fixture_min.h` - byte array + constants (entry, import NIDs, GOT vaddrs)
  for in-process tests; **checked in** so clones build immediately.
- `fixture_min.bin` - same bytes on disk, for CLI tests (flinspect).

Regenerate after changing the generator:
```bash
python tests/fixtures/make_fixture_elf.py
```
The generator is the single source of truth; if `fixture_min.h` and the
generator disagree, regenerate and commit both.

## PM4 counter lanes (session 33)

- `libgnm_regs_test`: the register-file miniature, exact-key
  wait satisfaction - no fabricated cross-family keys.
- `libgnm_regwrite_test`: the 0xC0034800 producer feeds the file;
  the write+wait pair resolves end to end.
- `libgnm_waitctrl_test`: the WAIT emitter ctrl-word pack
  (flag = bit 8) and the live ctrl 0x13 = flag-0 variant.
- `libgnm_relmem_test`: the RELEASE_MEM/eop_write_data contract
  - 6-dword layout, strtoul-backed addresses.
- `libgnm_boot_test`: the direct-dispatch import emits the compute
  packet and trailing NOP in exactly nine dwords. The fixture checks
  invalid arguments leave the command buffer untouched.
- `libgnm_draw_test`: indexed and indirect draw emission preserves
  command-span boundaries, index addresses, stage offsets, and the
  indirect draw's seventh argument.
- `libgnm_queue_test`: the 32-bit release and end-of-pipe selectors
  preserve the adjacent dword.
## The integration bar

`tests/loader_integration_test.cpp` executes generated x86-64 code in-process
through the full load -> resolve -> run path (fixture code calls resolved stubs
via rip-relative calls into patched GOT slots). This is the template for all
future "real behavior" tests: generate the input, run the real pipeline,
assert observable effects.

## Oracle comparisons (phase 3+)

Frame/state diffs against shadPS4 output and real PS4 captures live in
`tests/oracle/` (planned) and are driven by `tools/framediff` (planned).
They need user-supplied captures but never game code.

### Engine splash regression

In a clang-cl boot with the v1.04 layered game mount and `--no-splash`,
check that `[g5-draw] RENDERED` is followed by changing, nonblack
`[gate0-flip]` samples during the movie. This exercises the guest
decoder and Vulkan draw path with the host splash disabled. The
synthetic counter-walker test checks that a DMA_DATA packet preserves
its source bytes and that the following EVENT_WRITE_EOP still runs.

### G7 offscreen title draw probe

Set `FL_G7_TITLE_PROBE=1` and run the clang-cl boot with the v1.04
layered mount and `--no-splash`. The probe activates after decoder
teardown and tries a bounded subset of scalar-buffer and sampled
draws. A successful `[g7-title-probe]` or `[g7-title-chain]` reports
an offscreen submission. Track display acceptance separately in the
actual window.

Set `FL_G7_TITLE_PROBE=hdr` to restrict the probe to the RGBA16
float title attachment. The probe reports eight bytes per pixel.

### G12 park-probe command-buffer dump (revert-marked)

Set `FL_G12_CBDUMP=1` to retain the walk-entry bytes of every command
buffer submitted after the video decoder is deleted and hex-dump the
last four at the first unknown-family hit (`[g12-cbdump]` lines). This
is investigation 12's evidence probe: the dump caught the post-video
park's command buffer mid-walk mutation (the entry bytes hand-decode
clean while the live walk desynced - the game rewrites its ring while
the instant-GPU consumer walks it). Remove with the arc.

### Chain routing unit tests

`tests/chain_route_test.cpp` pins the four title pass classes by PS
program (video-present, buffer-fill, composite, atlas) with the
measured descriptor words, and the fail-closed behavior on unparseable
descriptors. `chain_route` has no Vulkan dependency and runs on both
toolchains.
