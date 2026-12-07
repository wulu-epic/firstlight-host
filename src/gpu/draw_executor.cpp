#include "gpu/draw_executor.h"

#include "base/log.h"

namespace fl::gpu {
namespace {

constexpr uint32_t kPsUserBase = 0x00;  // SH rel: PS user data, 8 slots
constexpr uint32_t kVsUserBase = 0x40;  // SH rel: VS user data, 8 slots
constexpr uint32_t kDisplayRel = 0x318;  // SH rel 0x318 = 0x2F18 law
constexpr uint32_t kSampledRel = 0x0C;   // CTX rel 0x0C = the YUV frame
constexpr uint32_t kMrtRel = 0x318;      // CTX rel 0x318 = CB_COLOR0_BASE
constexpr uint32_t kOpIndexType = 0x2A;
constexpr uint32_t kOpDrawIndexAuto = 0x2D;
constexpr uint32_t kOpSetSh = 0x69;
constexpr uint32_t kOpSetContext = 0x76;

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
                } else if (rel >= kVsUserBase && rel < kVsUserBase + 8) {
                    state_.userDataVs[rel - kVsUserBase] = v;
                } else if (rel == kDisplayRel) {
                    state_.displayBasePage = v;
                }
            } else {
                if (rel == kSampledRel) state_.sampledSurfacePage = v;
                if (rel == kMrtRel) state_.mrtBasePage = v;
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
        FL_LOG("[g5-exec] draw #%zu count=%u init=%x sampled=%x mrt=%x "
               "disp=%x ps0=%x ps5=%x",
               plans_.size() - 1, plan.vertexCount, plan.drawInitiator,
               plan.sampledSurfacePage, plan.mrtBasePage,
               plan.displayBasePage, plan.userDataPs[0],
               plan.userDataPs[5]);
        return;
    }
}

void FrameExecutor::Reset() {
    state_ = DrawPlan{};
    plans_.clear();
}

}  // namespace fl::gpu
