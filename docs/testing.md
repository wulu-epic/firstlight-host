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
are documented in the header). Current suite: **627 tests (clang-cl), all committed** (G12-185's VGPR-file
fix adds 3, the verified v_cvt_pkrtz_f16_f32 RTZ lowering adds 5 in
tests/gcn_spirv_cvt_test.cpp, and G12-201's WRITE_DATA execution adds the
upload-path test). Latest clang-cl build plus CTest verification: 5/5
passed on 2026-12-14.
The Vulkan loader tests (G2) exercise the three-tier resolution
contract against the live runtime and the honest missing-runtime
fallback, and skip cleanly on hosts without the runtime.
The G4 driver-acceptance test creates a real instance/device
and calls vkCreateShaderModule on the trivial control and both
synthetic movie modules - the driver must accept the emitted SPIR-V,
not merely parse it structurally (it skips on hosts without the
runtime/WSI).
The G4 shader-cache tests pin hash stability, the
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
libvideodec AuInfo fixture pins the measured engine layout:
tag@+0, ptr@+8, size@+0x10, pts/dts@+0x18/+0x20 = -1 (ADR-020).
GNM
state-emitter contracts (8) pin every Set*/Update* span/advance pair;
service contracts pin the one-shot login event and the status
eventNum answer; math pins __isfinitef. libvideodec (4) pins the six movie-decoder
pump contracts over fake backends - included regardless of the
vendored ffmpeg (FL_HAVE_FFMPEG only gates flboot's factory).
libgnm_pm4_census (4) pins the unknown-family census; libgnm_relmem
(3) pins the RELEASE_MEM counter-write + WAIT_REG_MEM completion
contracts. gcn_decode (5) pins the GCN3 encoding cascade + opcode
fields + the OrbShdr binary-info tail walk; gcn_inst (17) pins the
operand-level decode (the shadPS4 operand-field code space, the
per-encoding operand/control extraction, the literal-dword rule, the
HasAdditionalLiteral rule - v_madak_f32/v_madmk_f32/s_setreg_imm32_b32
carry an extra literal dword, shadPS4 decodeLiteralConstant - and the
literal-aware s_endpgm walk); gcn_names (3) pins the shadPS4
opcode-name tables over the movie pair's (encoding, opcode) surface
plus the complete SOPP/VINTRP families - live-anchored to the movie
shader streams (G4 evidence in PROGRESS.md); synthetic fixtures only.
spirv_writer (8) pins the SPIR-V word-stream structure (the module
header, the (wordcount<<16)|opcode packing, the id bound, string
words, memoized types/constants, and late arithmetic annotations) -
the SPIR-V numbers are pinned against the SPIRV-Headers grammars, not
memory (G4 evidence in PROGRESS.md);
gcn_spirv (51) pins the movie-PS/VS translation (straight-line op mapping,
interface declarations, VOP3 canonicalization, unsupported-opcode rejection,
sparse MIMG component packing, 2D IMAGE_LOAD_MIP and unsupported branch/flag rejection,
separate MAC/MAD operations with NoContraction, V_MAD's applied source
modifiers (ABS/NEG/CLAMP per G12-153) with the OMOD half still rejected,
the structured flow shapes (the synthetic loop, the selection merge, the
SOPP reject set), and the movie-VS fetch/export shape) - live-validated on the real
movie pair and the #11 menu stream where noted in G4/G12-153 evidence in PROGRESS.md.
The VGPR register file is sized from the stream's own references
(G12-185: the captured #13 PS allocates 36 VGPRs per its rsrc1 0x002c0088
and legitimately reaches v35; the old constant-32 file emitted id-0
operands). Three tests pin the law: exact stream-requirement sizing (no
blanket over-allocation), encoding-implied MIMG spans (addr+2 reads, dmask
write runs) counted without named operands, and fail-closed rejection when
a caller-pinned allocation (GcnSpirvIntr::vgprCount, from rsrc1) cannot
hold the stream. The full captured #13 stream translated with the fixed
translator passes spirv-val --target-env vulkan1.1 (G12-184's "Id is 0"
gone).
gcn_spirv_cvt (5) pins the verified v_cvt_pkrtz_f16_f32 RTZ lowering
(G12-86..88): the hand-derived f16 edge vectors (zeroes, Inf, NaN
payload rule, saturation at 65536, subnormal preservation, truncation),
the integer-bit-math module shape (no GLSL.std.450 PackHalf2x16), the
VOP3-303 and VS shared paths, and an optional spirv-val check (skips
gracefully when the tool is absent).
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

In a clang-cl boot with the v1.04 layered game mount (the host splash
is opt-in since G12-525 and defaults off),
check that `[g5-draw] RENDERED` is followed by changing, nonblack
`[gate0-flip]` samples during the movie. This exercises the guest
decoder and Vulkan draw path with the host splash disabled. The
synthetic counter-walker test checks that a DMA_DATA packet preserves
its source bytes and that the following EVENT_WRITE_EOP still runs.

### G7 offscreen title draw probe

Set `FL_G7_TITLE_PROBE=1` and run the clang-cl boot with the v1.04
layered mount (the host splash defaults off; `--host-splash` opts in).
The probe activates after decoder
teardown and tries a bounded subset of scalar-buffer and sampled
draws. A successful `[g7-title-probe]` or `[g7-title-chain]` reports
an offscreen submission. Track display acceptance separately in the
actual window.

Set `FL_G7_TITLE_PROBE=hdr` to restrict the probe to the RGBA16
float title attachment. The probe reports eight bytes per pixel.

### Investigation 12 bounded diagnostics (opt-in)

Set `FL_G12_CBDUMP=1` to enable bounded command-buffer sampling after
the video decoder is deleted (`[g12-*]` lines). Direct-buffer differences
include expected instant-GPU fence/NOP self-consumption. In the sampled
run, all 13 captured nested targets were unchanged. This is bounded
evidence only: neither harmful concurrent mutation nor a universal
no-mutation law is established. Do not change ring/fence semantics on
this evidence.

Set `FL_G12_ATLAS_ROUTE=1` to log matching atlas readers, same-frame
MRT writers and address-filtered producer shader dumps. For writer #11,
it also reads a single bounded 256-byte block at the captured `s12:s13`
user-data pointer, after a readable-range check. The option does not change
route, shader, detile, or ring behavior. Current findings and logs are in
PROGRESS.md G12-49..207. The #14 PS translation test still uses synthetic
scalar binding `{12 -> 2}`; its captured V# fits the dword-offset-18 x2
read, but the live scalar contents and compatible input-target availability
remain unverified. #11 executes live (G12-190..198, the peel workaround) and
#12's HDR atlas route needs a supervised live run (G12-180; the format
tile14 checks stay fail-closed).

### Investigation 12 fios2 diagnostics (always-on, bounded)

The fios2 completion worker runs as a real guest thread (its own TLS
block from the process template) and drives the engine-op pump through
present gaps (`[g12-fios2]` heartbeats, `[archive-ops]` pump activity).
The frame gate tracks PRESENTS (`NotePresentTick` from `PresentFrame`),
not tick-probe hits. When presents stall >100ms, the host-wake hook
fires: registry wake + a once-per-episode join-op/object dump
(`[g12-joinpark]`) + one full `DumpThreadsNow()` sample. Park evidence:
PROGRESS.md G12-143..149.

### Chain routing unit tests

`tests/chain_route_test.cpp` pins the recognized title-chain pass
classes by PS program (video-present, buffer-fill, composite, hdr-
composite, produce, atlas) with the measured descriptor words, and the
fail-closed behavior on unparseable descriptors. The tests also pin
atlas number format/tile mode, the captured sampler state and retention
of the original guest MRT page across scratch-plan substitution. Recognition
does not establish live output: #11 routes and executes live (G12-190..198 -
its loop structure was the live device-loss trigger; the body-once peel
keeps the pass alive), the chain display route is measured working end to
end (G12-202), and the movie quad joins the chain (G12-206). NOTE: none of
this puts menu pixels on screen - the presented frames are opaque black
(screenshot-verified, G12-199) because the movie never COMPLETES: the
splash video renders (348 frames, G12-210) but the loader freezes on the
splash's audio-track request registration (G12-213..215). Plans #13/#14/#22
remain unverified, and #14/#22 are still unknown routes (#9 routes as
`kProduce` and runs end to end, G12-140). `chain_route` has no Vulkan
dependency and runs on both toolchains.

### The canary execution A/Bs (G12-190..194)

The canary child (`--g5canary`) executes the real #11 modules against the
live binding shape: the env gates are diagnostic A/Bs, never shipped
behavior - `FL_G12_CANARY_EXEC=1` runs the execution cycle, `FL_G12_CANARY_CONTENT=1`
the real captured user data, `FL_G12_CANARY_AGE=1` the 32-pipeline churn +
400 draws, `FL_G12_CANARY_MIX=1` the shared-set rewrite between draws,
`FL_G12_CANARY_THREAD=1` the worker-thread shape, and `FL_G5_VALIDATE=1`
the validation layer (the child is 100% VUID-clean with all of them).
The live translator gates: `FL_G11_NO_SAMPLE=1` stubs image sampling,
`FL_G11_PEEL=1` strips the #11 loop (the device-loss workaround; its
output is known-wrong zeros).
