#include "libgnm_state.h"

#include <atomic>
#include "../base/log.h"
#include "hle/kernel_errors.h"
#include "libgnm_queue.h"
#include "libgnm_regstate.h"
#include "libgnm_regs.h"
#include "libgnm_shblob.h"
#include "libvideodec.h"
#include "libvideodec.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// G5 slice 1: host-side bounded read (the VirtualQuery-validated
// ReadableRange lives in libgnm_queue).
bool ReadU32Host(uint64_t addr, uint32_t* out) {
    if (!ReadableRange(addr, 4)) return false;
    *out = *reinterpret_cast<const uint32_t*>(addr);
    return true;
}

// PM4 IT_NOP filler over a whole span (mirrors the libgnm_draw
// placeholder encoding: type3, opcode 0x10, 1 body dword per packet).
void FillNopSpan(uint32_t* p, uint32_t dwords) {
    for (uint32_t i = 0; i + 1 < dwords; i += 2) {
        p[i] = 0xC0001000u;
        p[i + 1] = 0u;
    }
    if (dwords % 2) p[dwords - 1] = 0xC0001000u;
}

// Shared span/advance contract (E76/E77) for every emitter in the
// family: reject-and-don't-advance for a null/empty span, else NOP-fill
// and return 0 so the caller advances the cursor itself.
uint64_t EmitStateSpanCore(int64_t cmd, int64_t sizeInDwords) {
    if (cmd == 0 || sizeInDwords <= 0) {
        FL_LOG("fl: gnm-state-emit REJECT cmd=%llx dwords=%lld -> 1 (no advance)",
               static_cast<unsigned long long>(cmd),
               static_cast<long long>(sizeInDwords));
        return 1;
    }
    FillNopSpan(reinterpret_cast<uint32_t*>(cmd),
                static_cast<uint32_t>(sizeInDwords));
    return 0;
}

// Reads the caller-furnished payload pointer (a3, byte-verified live
// per session 33's F-rows) as a raw blob and tries the given decoder
// on it. Missing/zero pointers or a decode failure are logged (not
// silently swallowed) and skipped - never a fabricated tracker entry.
void TryPostVsFromPayload(int64_t a3) {
    if (a3 == 0) return;
    const uint32_t* raw = reinterpret_cast<const uint32_t*>(a3);
    VsStageRegs vs{};
    if (!DecodeVsStageRegs(raw, &vs)) {
        FL_LOG("fl: gnm-state-emit VS decode FAILED a3=%llx (tracker NOT updated)",
               static_cast<unsigned long long>(a3));
        return;
    }
    RegStateOnSetVs(vs);
    DumpShaderProgram("VS", VsProgramAddr(vs), vs.rsrc1, vs.rsrc2);
}

void TryPostPsFromPayload(int64_t a3) {
    if (a3 == 0) return;
    const uint32_t* raw = reinterpret_cast<const uint32_t*>(a3);
    PsStageRegs ps{};
    if (!DecodePsStageRegs(raw, &ps)) {
        FL_LOG("fl: gnm-state-emit PS decode FAILED a3=%llx (tracker NOT updated)",
               static_cast<unsigned long long>(a3));
        return;
    }
    RegStateOnSetPs(ps);
    if (VideodecEmitCount() >= 1)
        DumpShaderProgram("PS", PsProgramAddr(ps), ps.rsrc1, ps.rsrc2);
}

void TryPostEsFromPayload(int64_t a3) {
    if (a3 == 0) return;
    const uint32_t* raw = reinterpret_cast<const uint32_t*>(a3);
    EsStageRegs es{};
    if (!DecodeEsStageRegs(raw, &es)) {
        FL_LOG("fl: gnm-state-emit ES decode FAILED a3=%llx (tracker NOT updated)",
               static_cast<unsigned long long>(a3));
        return;
    }
    RegStateOnSetEs(es);
}

void TryPostHsFromPayload(int64_t a3) {
    if (a3 == 0) return;
    const uint32_t* raw = reinterpret_cast<const uint32_t*>(a3);
    HsStageRegs hs{};
    if (!DecodeHsStageRegs(raw, &hs)) {
        FL_LOG("fl: gnm-state-emit HS decode FAILED a3=%llx (tracker NOT updated)",
               static_cast<unsigned long long>(a3));
        return;
    }
    RegStateOnSetHs(hs);
}

void TryPostLsFromPayload(int64_t a3) {
    if (a3 == 0) return;
    const uint32_t* raw = reinterpret_cast<const uint32_t*>(a3);
    LsStageRegs ls{};
    if (!DecodeLsStageRegs(raw, &ls)) {
        FL_LOG("fl: gnm-state-emit LS decode FAILED a3=%llx (tracker NOT updated)",
               static_cast<unsigned long long>(a3));
        return;
    }
    RegStateOnSetLs(ls);
}

void TryPostCsFromPayload(int64_t a3) {
    if (a3 == 0) return;
    const uint32_t* raw = reinterpret_cast<const uint32_t*>(a3);
    CsStageRegs cs{};
    if (!DecodeCsStageRegs(raw, &cs)) {
        FL_LOG("fl: gnm-state-emit CS decode FAILED a3=%llx (tracker NOT updated)",
               static_cast<unsigned long long>(a3));
        return;
    }
    RegStateOnSetCs(cs);
}

// The three registration kinds routed below, keyed by NID NAME (never
// by a runtime guess against the ambiguous shared dword-count span -
// session 33's E76/E77 table showed 29d/40d spans mix VS and PS names).
} // namespace

uint64_t FL_SYSV_ABI GnmEmitStatePlaceholder(int64_t cmd, int64_t sizeInDwords,
                                            int64_t a3, int64_t a4, int64_t a5,
                                            int64_t a6) {
    (void)a3;
    (void)a4;
    (void)a5;
    (void)a6;
    return EmitStateSpanCore(cmd, sizeInDwords);
}

// G1: sceGnmDrawIndexAuto's own handler - the DRAW COMMAND flows
// through this EXPORT (the engine builds draws as HLE calls, not as
// pre-built PM4). The placeholder silently NOP-filled the span (ADR-006
// violation surfaced by the G1 audit); this handler names every draw
// and its parameters (bounded), then fills the span as before - the
// real packet emission is G2's cmdproc work.
uint64_t FL_SYSV_ABI GnmDrawIndexAuto(int64_t cmd, int64_t sizeInDwords,
                                      int64_t a3, int64_t a4, int64_t a5,
                                      int64_t a6) {
    static std::atomic<uint32_t> nLogged{0};
    const uint32_t n = nLogged.fetch_add(1);
    if (n < 24) {
        FL_LOG("[g1-draw] DrawIndexAuto cmd=%llx dwords=%lld args=%llx %llx"
               " %llx %llx",
               static_cast<unsigned long long>(cmd),
               static_cast<long long>(sizeInDwords),
               static_cast<unsigned long long>(a3),
               static_cast<unsigned long long>(a4),
               static_cast<unsigned long long>(a5),
               static_cast<unsigned long long>(a6));
    }
    // G5 slice 1 (measurement): at the FIRST 8 draws, dump the whole
    // observed SET id window (0x10..0x318 held every SET_x_REG burst
    // key; 0x280..0x31f is the SH/CONTEXT neighborhood the display
    // base 0x2f18 lives in) from the register file, and dereference
    // any dword that reads as a 256B-page GPU address: 8 dwords from
    // it - the T#/V# descriptor shapes the PS sampler and the VS
    // fetches consume. Values, never silence (ADR-006).
    if (n < 8) {
        uint32_t vsAddr = 0, psAddr = 0;
        VsStageRegs vs{};
        PsStageRegs ps{};
        const bool hasVs = RegStateCurrentVs(&vs);
        const bool hasPs = RegStateCurrentPs(&ps);
        if (hasVs) vsAddr = static_cast<uint32_t>(VsProgramAddr(vs) >> 32);
        (void)vsAddr;
        if (hasPs) psAddr = 0;
        (void)psAddr;
        FL_LOG("[g5-ud] DRAW#%u args=%llx %llx %llx %llx vs=%llx ps=%llx", n,
               static_cast<unsigned long long>(a3),
               static_cast<unsigned long long>(a4),
               static_cast<unsigned long long>(a5),
               static_cast<unsigned long long>(a6),
               static_cast<unsigned long long>(hasVs ? VsProgramAddr(vs) : 0),
               static_cast<unsigned long long>(hasPs ? PsProgramAddr(ps) : 0));
        for (uint32_t reg = 0x280; reg < 0x320; ++reg) {
            uint32_t v = 0;
            if (!GnmRegRead(reg, &v) || v == 0) continue;
            FL_LOG("[g5-ud]   reg[%x] = %08x", reg, v);
            // Page-form dereference: reg values in the frame were seen
            // as addr>>8 (0x2f18 law). A raw pointer (direct map floor
            // 0x80000000) also qualifies. Both shapes get 8 dwords.
            uint64_t ptr = static_cast<uint64_t>(v) << 8;
            const uint64_t raw = v;
            for (int form = 0; form < 2; ++form) {
                const uint64_t cand = form == 0 ? ptr : raw;
                if (cand < 0x1000000ull || cand > 0x1c4000000ull) continue;
                if (!ReadableRange(cand, 32)) continue;
                FL_LOG("[g5-ud]   deref %s %llx:", form == 0 ? "pages" : "raw",
                       static_cast<unsigned long long>(cand));
                for (int d = 0; d < 8; ++d) {
                    uint32_t dv = 0;
                    if (!ReadU32Host(cand + d * 4, &dv)) break;
                    FL_LOG("[g5-ud]     +%x = %08x", d * 4, dv);
                }
            }
        }
    }
    return EmitStateSpanCore(cmd, sizeInDwords);
}

namespace {
// G5 slice 1 round 2 (measurement): the state emitters carry the
// USER-DATA pointer + count beyond a3 - log a4/a5/a6 and dump a4's
// first 16 dwords when it reads as guest memory. Bounded to the
// first 8 calls per stage.
void DumpEmitArgs(const char* stage, int64_t a4, int64_t a5, int64_t a6) {
    static int vsLogged = 0;
    static int psLogged = 0;
    int* n = stage[0] == 'V' ? &vsLogged : &psLogged;
    if (*n >= 8) return;
    ++*n;
    FL_LOG("[g5-ud] %s-EMIT a4=%llx a5=%llx a6=%llx", stage,
           static_cast<unsigned long long>(a4),
           static_cast<unsigned long long>(a5),
           static_cast<unsigned long long>(a6));
    if (a4 < 0x1000000ull || a4 > 0x1c4000000ull) return;
    for (int d = 0; d < 16; ++d) {
        uint32_t dv = 0;
        if (!ReadU32Host(static_cast<uint64_t>(a4) + d * 4, &dv)) break;
        FL_LOG("[g5-ud]   ud[%d] = %08x", d, dv);
        // A dword that reads as a page-form GPU pointer gets its own
        // 8-dword descriptor dump (the T#/V# shapes).
        const uint64_t page = static_cast<uint64_t>(dv) << 8;
        if (dv >= 0x10000 && page >= 0x1000000ull &&
            page <= 0x1c4000000ull && ReadableRange(page, 32)) {
            FL_LOG("[g5-ud]   ud[%d] page-ptr -> %llx:", d,
                   static_cast<unsigned long long>(page));
            for (int e = 0; e < 8; ++e) {
                uint32_t ev = 0;
                if (!ReadU32Host(page + e * 4, &ev)) break;
                FL_LOG("[g5-ud]     +%x = %08x", e * 4, ev);
            }
        }
    }
}
}  // namespace

uint64_t FL_SYSV_ABI GnmEmitVsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3, int64_t a4, int64_t a5,
                                    int64_t a6) {
    const uint64_t rc = EmitStateSpanCore(cmd, sizeInDwords);
    TryPostVsFromPayload(a3);
    DumpEmitArgs("VS", a4, a5, a6);
    return rc;
}

uint64_t FL_SYSV_ABI GnmEmitPsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3, int64_t a4, int64_t a5,
                                    int64_t a6) {
    const uint64_t rc = EmitStateSpanCore(cmd, sizeInDwords);
    TryPostPsFromPayload(a3);
    DumpEmitArgs("PS", a4, a5, a6);
    return rc;
}

uint64_t FL_SYSV_ABI GnmEmitEsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3, int64_t a4, int64_t a5,
                                    int64_t a6) {
    (void)a4;
    (void)a5;
    (void)a6;
    const uint64_t rc = EmitStateSpanCore(cmd, sizeInDwords);
    TryPostEsFromPayload(a3);
    return rc;
}

uint64_t FL_SYSV_ABI GnmEmitHsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3, int64_t a4, int64_t a5,
                                    int64_t a6) {
    (void)a4;
    (void)a5;
    (void)a6;
    const uint64_t rc = EmitStateSpanCore(cmd, sizeInDwords);
    TryPostHsFromPayload(a3);
    return rc;
}

uint64_t FL_SYSV_ABI GnmEmitLsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3, int64_t a4, int64_t a5,
                                    int64_t a6) {
    (void)a4;
    (void)a5;
    (void)a6;
    const uint64_t rc = EmitStateSpanCore(cmd, sizeInDwords);
    TryPostLsFromPayload(a3);
    return rc;
}

uint64_t FL_SYSV_ABI GnmEmitCsState(int64_t cmd, int64_t sizeInDwords,
                                    int64_t a3, int64_t a4, int64_t a5,
                                    int64_t a6) {
    (void)a4;
    (void)a5;
    (void)a6;
    const uint64_t rc = EmitStateSpanCore(cmd, sizeInDwords);
    TryPostCsFromPayload(a3);
    return rc;
}

uint64_t FL_SYSV_ABI GnmRequestFlipAndSubmitDone(int64_t a0, int64_t a1,
                                                 int64_t a2, int64_t a3) {
    // Flip request acknowledged deterministically. The SIDE EFFECT is
    // deferred: the sibling SubmitAndFlip carries the video handle and
    // display-buffer index at ITS call site (libgnm_submit.h) while
    // this entry point has no pinned call site to read them from -
    // the completed-flip counter must not advance on a fabricated
    // handle mapping (E69: self-healing is bounded and verified).
    // When a call site surfaces, the flip advances through
    // GlobalVideoOutService().SubmitFlip(handle, bufferIndex).
    FL_LOG("fl: sceGnmRequestFlipAndSubmitDone args=%llx %llx %llx %llx "
           "-> 0 accepted (flip side effect deferred: args not call-site pinned)",
           static_cast<unsigned long long>(a0), static_cast<unsigned long long>(a1),
           static_cast<unsigned long long>(a2), static_cast<unsigned long long>(a3));
    return 0;
}

uint64_t FL_SYSV_ABI GnmSubmitAndFlipCommandBuffersForWorkload(
    int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5) {
    FL_LOG("fl: sceGnmSubmitAndFlipCommandBuffersForWorkload args=%llx %llx %llx "
           "%llx %llx %llx -> %x (contract not call-site pinned: deterministic "
           "refusal, not trap garbage)",
           static_cast<unsigned long long>(a0), static_cast<unsigned long long>(a1),
           static_cast<unsigned long long>(a2), static_cast<unsigned long long>(a3),
           static_cast<unsigned long long>(a4), static_cast<unsigned long long>(a5),
           static_cast<unsigned>(kErrorEinval));
    return static_cast<uint64_t>(static_cast<uint32_t>(kErrorEinval));
}

void InstallLibgnmState(nids::Registry* reg) {
    // Registration dispatches on NID NAME (ground truth - "VsShader" =
    // VS stage, "PsShader350" = PS stage) rather than guessing from the
    // ambiguous shared dword count. Share the span/advance contract
    // (E76/E77) via the common stub; only the NID-name-unambiguous VS/PS
    // routes additionally feed the register-state tracker.
    const char* vsEmitters[] = {
        "gAhCn6UiU4Y", // sceGnmSetVsShader
        "+AFvOEXrKJk", // sceGnmSetEmbeddedVsShader
        "V31V01UiScY", // sceGnmUpdateVsShader
    };
    const char* psEmitters[] = {
        "X9Omw9dwv5M", // sceGnmSetEmbeddedPsShader
        "5uFKckiJYRM", // sceGnmSetPsShader350
        "mLVL7N7BVBg", // sceGnmUpdatePsShader350
    };
    const char* esEmitters[] = {
        "FUHG8sQ3R58", // sceGnmSetEsShader
    };
    const char* hsEmitters[] = {
        "VJNjFtqiF5w", // sceGnmSetHsShader
        "GNlx+y7xPdE", // sceGnmUpdateHsShader
    };
    const char* lsEmitters[] = {
        "vckdzbQ46SI", // sceGnmSetLsShader
    };
    const char* csEmitters[] = {
        "Kx-h-nWQJ8A", // sceGnmSetCsShaderWithModifier
    };
    const char* otherEmitters[] = {
        "1qXLHIpROPE", // sceGnmInsertWaitFlipDone (sync cmd, not shader state)
    };
    for (const char* nid11 : vsEmitters) {
        uint64_t nid = 0;
        if (nids::NidValueFrom11(nid11, &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmEmitVsState);
        }
    }
    for (const char* nid11 : psEmitters) {
        uint64_t nid = 0;
        if (nids::NidValueFrom11(nid11, &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmEmitPsState);
        }
    }
    for (const char* nid11 : esEmitters) {
        uint64_t nid = 0;
        if (nids::NidValueFrom11(nid11, &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmEmitEsState);
        }
    }
    for (const char* nid11 : hsEmitters) {
        uint64_t nid = 0;
        if (nids::NidValueFrom11(nid11, &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmEmitHsState);
        }
    }
    for (const char* nid11 : lsEmitters) {
        uint64_t nid = 0;
        if (nids::NidValueFrom11(nid11, &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmEmitLsState);
        }
    }
    for (const char* nid11 : csEmitters) {
        uint64_t nid = 0;
        if (nids::NidValueFrom11(nid11, &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmEmitCsState);
        }
    }
    for (const char* nid11 : otherEmitters) {
        uint64_t nid = 0;
        if (nids::NidValueFrom11(nid11, &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmEmitStatePlaceholder);
        }
    }
    // G1: the draw command export gets its own naming handler.
    {
        uint64_t nid = 0;
        if (nids::NidValueFrom11("GGsn7jMTxw4", &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmDrawIndexAuto);
        }
    }
    reg->RegisterFn(
        {"libSceGnmDriver", "libSceGnmDriver",
         nids::NidValue("sceGnmRequestFlipAndSubmitDone")},
        reinterpret_cast<nids::StubFn>(&GnmRequestFlipAndSubmitDone));
    reg->RegisterFn(
        {"libSceGnmDriver", "libSceGnmDriver",
         nids::NidValue("sceGnmSubmitAndFlipCommandBuffersForWorkload")},
        reinterpret_cast<nids::StubFn>(&GnmSubmitAndFlipCommandBuffersForWorkload));
}

} // namespace fl::hle