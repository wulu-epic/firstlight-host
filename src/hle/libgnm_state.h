// libSceGnmDriver state-emitter + draw command contract stubs.
// Contracts pinned from the eboot's emit sites (guest 0x7057xx..0x70a4xx,
// ADR-006). The game's command-stream writer drives a WHOLE FAMILY of
// emitters with one shape:
//
// int fn(uint32_t* cmd, uint32_t sizeInDwords, ...)
//
// rdi = the writer cursor ([obj+0x10]), rsi = the packet span in dwords.
// Return 0 = success and the CALLER advances the cursor by
// sizeInDwords*4 itself (observed `add [rbx+0x10], imm`); nonzero = the
// caller leaves the cursor alone. Observed spans (site-verified):
//
// sceGnmSetVsShader 29 dw -> 0x74 (0x7070e9 family site 0x707009)
// sceGnmUpdateVsShader 29 dw -> 0x74 (0x7070e9)
// sceGnmUpdatePsShader350 29 dw -> 0x74 (0x707079)
// sceGnmSetPsShader350 40 dw -> 0xa0 (0x706ee0)
// sceGnmSetEmbeddedPsShader 40 dw -> 0xa0 (0x706f40)
// sceGnmSetEmbeddedVsShader 40 dw -> 0xa0 (0x706fa0)
// sceGnmSetEsShader 20 dw -> 0x50 (0x707159)
// sceGnmSetHsShader 30 dw -> 0x78 (0x7071c9/0x707275)
// sceGnmUpdateHsShader 30 dw -> 0x78 (0x7072f9)
// sceGnmSetLsShader 23 dw -> 0x5c (0x707489)
// sceGnmSetCsShaderWithModifier 25 dw (0x7074f9)
// sceGnmDrawIndexAuto 7 dw -> 0x1c (0x7057c6/0x705836)
// sceGnmInsertWaitFlipDone 7 dw -> 0x1c (0x70a429)
//
// CONTENT NOTE (honest, ADR-006/ADR-015): the emitted bytes here are a
// PM4 IT_NOP placeholder over exactly the caller's span - the real
// shader-register context blobs ship with Phase 3 (ADR-001,
// shadPS4-derived). The stream bookkeeping is exact either way. Session
// 34 additionally routes the NID-name-unambiguous VS/PS subset through
// the real register-state decoder (libgnm_shblob) into the
// command-processor tracker (libgnm_regstate) - the decoded blob is
// read from the caller's `a3` payload pointer (byte-verified live,
// PROGRESS F-rows). ES/HS/LS/CS and the draw/wait emitters do not yet
// have decoders and are routed unchanged (no guesswork, no fabricated
// stage attribution from the ambiguous shared dword-count span).
#ifndef FL_HLE_LIBGNM_STATE_H_
#define FL_HLE_LIBGNM_STATE_H_

#include <cstdint>

#include "nids/import_registry.h"

namespace fl::hle {

// Fills the span at cmd with PM4 IT_NOP padding and returns 0
// (success -> the caller advances by sizeInDwords*4). Returns 1 for a
// null buffer or zero span so the caller does not advance. Extra args
// at the call sites (reg pointers, shader ids, index counts) are not
// consumed yet: their interpretation belongs to the Phase 3 blobs.
uint64_t FL_SYSV_ABI GnmEmitStatePlaceholder(int64_t cmd, int64_t sizeInDwords,
                                             int64_t a3 = 0, int64_t a4 = 0,
                                             int64_t a5 = 0, int64_t a6 = 0);

// G1: the draw-command export's naming handler - sceGnmDrawIndexAuto
// (nid GGsn7jMTxw4) routes here: the DRAW COMMAND flows through this
// EXPORT, so the handler names every draw + its args (bounded) while
// keeping the placeholder span/advance contract.
uint64_t FL_SYSV_ABI GnmDrawIndexAuto(int64_t cmd, int64_t sizeInDwords,
                                      int64_t a3 = 0, int64_t a4 = 0,
                                      int64_t a5 = 0, int64_t a6 = 0);

// Same span/advance contract as placeholder, but additionally decodes
// a3's payload as GnmVsStageRegisters and records it as "the current
// VS stage state" (libgnm_regstate) - routed by NID NAME only
// (SetVsShader/UpdateVsShader/SetEmbeddedVsShader), never guessed from
// the shared dword count. Missing/undecodable payloads are logged and
// skipped, not invented.
uint64_t FL_SYSV_ABI GnmEmitVsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3 = 0, int64_t a4 = 0,
                                    int64_t a5 = 0, int64_t a6 = 0);

// Same, routing through GnmPsStageRegisters -> "current PS stage state"
// (SetPsShader350/UpdatePsShader350/SetEmbeddedPsShader routes).
uint64_t FL_SYSV_ABI GnmEmitPsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3 = 0, int64_t a4 = 0,
                                    int64_t a5 = 0, int64_t a6 = 0);

// Same contract, routing through the remaining stage decoders
// (Es/Hs/Ls/Cs) - each routed by NID NAME only, same discipline.
uint64_t FL_SYSV_ABI GnmEmitEsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3 = 0, int64_t a4 = 0,
                                    int64_t a5 = 0, int64_t a6 = 0);
uint64_t FL_SYSV_ABI GnmEmitHsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3 = 0, int64_t a4 = 0,
                                    int64_t a5 = 0, int64_t a6 = 0);
uint64_t FL_SYSV_ABI GnmEmitLsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3 = 0, int64_t a4 = 0,
                                    int64_t a5 = 0, int64_t a6 = 0);
uint64_t FL_SYSV_ABI GnmEmitCsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3 = 0, int64_t a4 = 0,
                                    int64_t a5 = 0, int64_t a6 = 0);

// sceGnmRequestFlipAndSubmitDone: flip + submit-done request (name-
// and-sibling-derived semantics - it queues the completed-flip advance
// through VideoOutService like the SubmitAndFlip path). Args logged
// until a call site pins them; returns 0 (accepted).
uint64_t FL_SYSV_ABI GnmRequestFlipAndSubmitDone(int64_t a0, int64_t a1,
                                                 int64_t a2, int64_t a3);

// sceGnmSubmitAndFlipCommandBuffersForWorkload: workload-prefixed
// submit variant. NOT yet call-site pinned (no static caller; flip
// path observed only through runtime traps), so it returns a
// deterministic kErrorEinval instead of trap garbage (ADR-006/018
// rule 2) and logs its capture for the contract hunt.
uint64_t FL_SYSV_ABI GnmSubmitAndFlipCommandBuffersForWorkload(
    int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5);

void InstallLibgnmState(nids::Registry* reg);

} // namespace fl::hle

#endif // FL_HLE_LIBGNM_STATE_H_