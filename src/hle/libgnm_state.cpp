#include "libgnm_state.h"
#include <cstdio>

#include "../base/log.h"
#include "hle/kernel_errors.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// PM4 IT_NOP filler over a whole span (mirrors the libgnm_draw
// placeholder encoding: type3, opcode 0x10, 1 body dword per packet).
void FillNopSpan(uint32_t* p, uint32_t dwords) {
    for (uint32_t i = 0; i + 1 < dwords; i += 2) {
        p[i] = 0xC0001000u;
        p[i + 1] = 0u;
    }
    if (dwords % 2) p[dwords - 1] = 0xC0001000u;
}

} // namespace

uint64_t FL_SYSV_ABI GnmEmitStatePlaceholder(int64_t cmd, int64_t sizeInDwords,
                                            int64_t a3, int64_t a4, int64_t a5,
                                            int64_t a6) {
    // a3..a6 are the caller-furnished payload (shader object pointer,
    // modifier, etc.) exposed per NID for the M3 register-state decoder
    // (see libgnm_shblob). Currently discarded; the PM4 NOP-span contract
    // (E76/E77) is unchanged.
    (void)a3;
    (void)a4;
    (void)a5;
    (void)a6;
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
    // The emitter family shares one stub: the contract is the
    // call-site-pinned span/advance pair, not the payload.
    const char* emitters[] = {
        "gAhCn6UiU4Y",  // sceGnmSetVsShader
        "X9Omw9dwv5M",  // sceGnmSetEmbeddedPsShader
        "+AFvOEXrKJk",  // sceGnmSetEmbeddedVsShader
        "FUHG8sQ3R58",  // sceGnmSetEsShader
        "VJNjFtqiF5w",  // sceGnmSetHsShader
        "vckdzbQ46SI",  // sceGnmSetLsShader
        "5uFKckiJYRM",  // sceGnmSetPsShader350
        "GNlx+y7xPdE",  // sceGnmUpdateHsShader
        "mLVL7N7BVBg",  // sceGnmUpdatePsShader350
        "V31V01UiScY",  // sceGnmUpdateVsShader
        "Kx-h-nWQJ8A",  // sceGnmSetCsShaderWithModifier
        "GGsn7jMTxw4",  // sceGnmDrawIndexAuto
        "1qXLHIpROPE",  // sceGnmInsertWaitFlipDone
    };
    for (const char* nid11 : emitters) {
        uint64_t nid = 0;
        if (nids::NidValueFrom11(nid11, &nid)) {
            reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                            &GnmEmitStatePlaceholder);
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