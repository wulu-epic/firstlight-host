#include "gpu/draw_executor.h"

#include "base/log.h"

namespace fl::gpu {
namespace {

// E127 law (AMD PM4 opcode table / shadPS4 AmdGpu::PM4ItOpcode, and
// the gfx8 SPI register map): IT_SET_SH_REG = 0x76 with
// rel = abs - 0x2C00; IT_SET_CONTEXT_REG = 0x69 with rel = abs - 0xA000.
// The project's earlier map had the two opcodes swapped - every
// "SH"/"CTX" verdict measured before E127 is affected.
constexpr uint32_t kPsUserBase = 0x0C;  // SH rel: ud_PS_0..7 (T# = 0..3,
                                        // S# = 4..7), 16 slots total
constexpr uint32_t kVsUserBase = 0x4C;  // SH rel: ud_VS_0..7 (V# = 0..3)
constexpr uint32_t kPsProgramBase = 0x08;
constexpr uint32_t kVsProgramBase = 0x48;
constexpr uint32_t kOpSetBase = 0x11;
constexpr uint32_t kOpDrawIndirect = 0x24;
constexpr uint32_t kOpDrawIndex = 0x27;
constexpr uint32_t kOpIndexType = 0x2A;
constexpr uint32_t kOpDrawIndexAuto = 0x2D;
constexpr uint32_t kOpSetSh = 0x76;
constexpr uint32_t kOpSetContext = 0x69;

void WriteProgramAddress(uint64_t& address, uint32_t part, uint32_t value) {
    // The 32-bit low and 8-bit high registers encode 256-byte pages.
    if (part == 0) {
        address = (address & 0xff0000000000ull) | (uint64_t{value} << 8);
    } else {
        address = (address & 0x00ffffffff00ull) | (uint64_t{value & 0xffu} << 40);
    }
}

uint64_t PacketAddress(uint32_t lo, uint32_t hi) {
    return (uint64_t{hi & 0xffffu} << 32) | lo;
}

}  // namespace

void FrameExecutor::Packet(const Pm4Packet& packet) {
    if (packet.dwords == nullptr || packet.count == 0) return;
    if (packet.opcode == kOpSetSh || packet.opcode == kOpSetContext) {
        const uint32_t base = packet.dwords[0];
        for (uint32_t i = 1; i < packet.count; ++i) {
            const uint32_t rel = base + i - 1;
            const uint32_t v = packet.dwords[i];
            if (packet.opcode == kOpSetSh) {
                if (rel >= kPsUserBase && rel < kPsUserBase + 16) {
                    state_.userDataPs[rel - kPsUserBase] = v;
                    if (rel == kPsUserBase) {
                        // ud_PS_0 = the T# dword0 (the sampled image's
                        // base, 256B-page form) - the render target of
                        // the decode walk reads it back for the YUV
                        // binding (E-G5.4's law, now with its true
                        // carrier).
                        state_.sampledSurfacePage = v;
                    }
                } else if (rel >= kVsUserBase && rel < kVsUserBase + 16) {
                    state_.userDataVs[rel - kVsUserBase] = v;
                } else if (rel == kPsProgramBase || rel == kPsProgramBase + 1) {
                    WriteProgramAddress(state_.psProgramAddress, rel - kPsProgramBase, v);
                } else if (rel == kVsProgramBase || rel == kVsProgramBase + 1) {
                    WriteProgramAddress(state_.vsProgramAddress, rel - kVsProgramBase, v);
                }
            } else {
                if (rel == 0x318) state_.mrtBasePage = v;
            }
        }
        return;
    }
    if (packet.opcode == kOpIndexType) {
        state_.indexType = packet.dwords[0];
        return;
    }
    if (packet.opcode == kOpSetBase && packet.count == 3) {
        if ((packet.dwords[0] & 0xfu) == 1) {
            indirectBaseAddress_ = PacketAddress(packet.dwords[1], packet.dwords[2]);
        }
        return;
    }
    if (packet.opcode == kOpDrawIndex && packet.count == 5) {
        DrawPlan plan = state_;
        plan.kind = DrawKind::Indexed;
        plan.maxIndexCount = packet.dwords[0];
        plan.indexAddress = PacketAddress(packet.dwords[1], packet.dwords[2]);
        plan.vertexCount = packet.dwords[3];
        plan.drawInitiator = packet.dwords[4];
        plans_.push_back(plan);
        return;
    }
    if (packet.opcode == kOpDrawIndirect && packet.count == 4) {
        DrawPlan plan = state_;
        plan.kind = DrawKind::Indirect;
        if (indirectBaseAddress_ != 0) {
            plan.indirectArgumentsAddress = indirectBaseAddress_ + packet.dwords[0];
        }
        plan.indirectBaseVertexSgpr = packet.dwords[1] & 0xffffu;
        plan.indirectStartInstanceSgpr = packet.dwords[2] & 0xffffu;
        plan.drawInitiator = packet.dwords[3];
        plans_.push_back(plan);
        return;
    }
    if (packet.opcode == kOpDrawIndexAuto && packet.count == 2) {
        // Payload = {index_count, draw_initiator} (the PS4 emitter
        // law, E-G5.3). Snapshot the whole state per draw.
        DrawPlan plan = state_;
        plan.vertexCount = packet.dwords[0];
        plan.drawInitiator = packet.dwords[1];
        plans_.push_back(plan);
        FL_LOG("[g5-exec] draw #%zu count=%u init=%x yuv=%x mrt=%x "
               "ps0=%x ps5=%x vs0=%x vs1=%x vs2=%x",
               plans_.size() - 1, plan.vertexCount, plan.drawInitiator,
               plan.sampledSurfacePage, plan.mrtBasePage,
               plan.userDataPs[0], plan.userDataPs[5],
               plan.userDataVs[0], plan.userDataVs[1],
               plan.userDataVs[2]);
        return;
    }
}

void FrameExecutor::Reset() {
    state_ = DrawPlan{};
    plans_.clear();
    indirectBaseAddress_ = 0;
}

}  // namespace fl::gpu
