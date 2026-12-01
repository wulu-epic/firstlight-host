#include "libgnm_draw.h"

#include "../base/log.h"
#include "nids/nid_derive.h"

namespace fl::hle {

uint64_t FL_SYSV_ABI GnmDrawInitDefaultHardwareState350(int64_t cmdBuffer,
                                                        int64_t sizeInDwords) {
    if (cmdBuffer == 0 || sizeInDwords <= 0) {
        FL_LOG("fl: sceGnmDrawInitDefaultHardwareState350 REJECT buf=%llx "
               "size=%lld -> 0",
               static_cast<unsigned long long>(cmdBuffer),
               static_cast<long long>(sizeInDwords));
        return 0;
    }
    const uint32_t capacity = static_cast<uint32_t>(sizeInDwords);
    uint32_t n = kGnmPlaceholderStateDwords;
    if (n > capacity) n = capacity;
    auto* p = reinterpret_cast<uint32_t*>(cmdBuffer);
    // PM4 IT_NOP (type 3, opcode 0x10) filler - keeps the stream shaped
    // like a packet sequence without asserting any register state.
    for (uint32_t i = 0; i + 1 < n; i += 2) {
        p[i] = 0xC0001000u;  // header: type3, IT_NOP, 1 body dword
        p[i + 1] = 0u;
    }
    if (n % 2) p[n - 1] = 0xC0001000u;
    FL_LOG("fl: sceGnmDrawInitDefaultHardwareState350 buf=%llx cap=%u -> %u "
           "(placeholder state content - Phase 3 emits the real 350 blob)",
           static_cast<unsigned long long>(cmdBuffer), capacity, n);
    return n;
}

void InstallLibgnmDraw(nids::Registry* reg) {
    // nid yb2cRhagD1I = the slot-0xe97da8 import record.  The name is an
    // inferred label; the count-return contract is call-site-pinned.
    uint64_t nid = 0;
    if (nids::NidValueFrom11("yb2cRhagD1I", &nid)) {
        reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                        &GnmDrawInitDefaultHardwareState350);
    }
}

}  // namespace fl::hle
