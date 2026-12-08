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
constexpr uint32_t kOpIndexType = 0x2A;
constexpr uint32_t kOpDrawIndexAuto = 0x2D;
constexpr uint32_t kOpSetSh = 0x76;
constexpr uint32_t kOpSetContext = 0x69;

}  // namespace

void FrameExecutor::Packet(const Pm4Packet& packet) {
    if (packet.dwords == nullptr || packet.count == 0) return;
    if (packet.opcode == kOpSetSh || packet.opcode == kOpSetContext) {
        const uint32_t base = packet.dwords[0];
        for (uint32_t i = 1; i < packet.count; ++i) {
            const uint32_t rel = base + i - 1;
            const uint32_t v = packet.dwords[i];
            if (packet.opcode == kOpSetSh) {
                if (rel >= kPsUserBase && rel < kPsUserBase + 8) {
                    state_.userDataPs[rel - kPsUserBase] = v;
                    if (rel == kPsUserBase) {
                        // ud_PS_0 = the T# dword0 (the sampled image's
                        // base, 256B-page form) - the render target of
                        // the decode walk reads it back for the YUV
                        // binding (E-G5.4's law, now with its true
                        // carrier).
                        state_.sampledSurfacePage = v;
                    }
                } else if (rel >= kVsUserBase && rel < kVsUserBase + 8) {
                    state_.userDataVs[rel - kVsUserBase] = v;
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
    if (packet.opcode == kOpDrawIndexAuto) {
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
}

}  // namespace fl::gpu
