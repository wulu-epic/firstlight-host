#include "libgnm_draw.h"

#include "../base/log.h"
#include "nids/nid_derive.h"

#include <array>

namespace fl::hle {
namespace {

void WriteDrawPadding(uint32_t* packet) {
    packet[0] = 0xc0021000u;  // type-3 NOP with a three-word payload
    packet[1] = 0;
}

int32_t FL_SYSV_ABI GnmDrawIndex(uint32_t* buffer, uint32_t size,
                                uint32_t count, uint64_t indices,
                                uint32_t flags, uint32_t /*type*/) {
    if (buffer == nullptr || size != 10 || indices == 0 || (indices & 1u) ||
        (flags & 0x1ffffffeu)) return -1;

    buffer[0] = 0xc0042700u;  // DRAW_INDEX_2
    buffer[1] = count;
    buffer[2] = static_cast<uint32_t>(indices);
    buffer[3] = static_cast<uint32_t>(indices >> 32);
    buffer[4] = count;
    buffer[5] = 0;  // DMA index source on the base console
    WriteDrawPadding(buffer + 6);
    return 0;
}

int32_t FL_SYSV_ABI GnmDrawIndirect(uint32_t* buffer, uint32_t size,
                                   uint32_t offset, uint32_t stage,
                                   uint32_t vertexSgpr, uint32_t instanceSgpr,
                                   [[maybe_unused]] uint32_t directFlags) {
    // CS, PS, VS, GS, ES, HS, LS user-data register bases.
    constexpr std::array<uint32_t, 7> kStageBase{0, 0, 0x4c, 0, 0xcc, 0, 0x14c};
    if (buffer == nullptr || size != 9 || stage >= kStageBase.size() ||
        vertexSgpr >= 16 || instanceSgpr >= 16) return -1;

#if defined(_MSC_VER) && !defined(__clang__)
    const uint32_t flags = directFlags;  // MSVC supports direct host tests only.
#else
    const auto flags = static_cast<uint32_t>(fl::sysv::GuestStackArg(FL_RET_SLOT(), 0));
#endif
    const uint32_t base = kStageBase[stage];
    buffer[0] = 0xc0032400u | (flags & 1u);  // DRAW_INDIRECT
    buffer[1] = offset;
    buffer[2] = vertexSgpr == 0 ? 0 : base + vertexSgpr;
    buffer[3] = instanceSgpr == 0 ? 0 : base + instanceSgpr;
    buffer[4] = 2;  // auto-index draw
    WriteDrawPadding(buffer + 5);
    return 0;
}

}  // namespace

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
    constexpr auto kDriver = "libSceGnmDriver";
    reg->RegisterFn({kDriver, kDriver, nids::NidValue("sceGnmDrawIndex")},
                    &GnmDrawIndex);
    reg->RegisterFn({kDriver, kDriver, nids::NidValue("sceGnmDrawIndirect")},
                    &GnmDrawIndirect);
    // nid yb2cRhagD1I = the slot-0xe97da8 import record.  The name is an
    // inferred label; the count-return contract is call-site-pinned.
    uint64_t nid = 0;
    if (nids::NidValueFrom11("yb2cRhagD1I", &nid)) {
        reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                        &GnmDrawInitDefaultHardwareState350);
    }
}

}  // namespace fl::hle
