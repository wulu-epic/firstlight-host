#include "gpu/compute_dispatch.h"

namespace fl::gpu {

bool IsTitleSkinDispatch(const ComputeDispatchPlan& plan) {
    return (plan.programAddress == 0x16dabb300ull || plan.programAddress == 0x16da8a800ull) &&
        plan.groups[0] != 0 && plan.groups[1] == 1 && plan.groups[2] == 1 &&
        plan.localSize == std::array<uint32_t, 3>{64, 1, 1} && plan.initiator == 1;
}

std::optional<ComputeDispatchPlan> ComputeRegisterState::Packet(const Pm4Packet& packet) {
    if (packet.type != 3 || !packet.dwords || packet.count == 0) return std::nullopt;
    if (packet.opcode == 0x76) {
        const uint32_t base = (packet.dwords[0] & 0xffffu) + 0x2c00;
        const auto snapshot = [&](uint32_t first, auto& words) {
            for (uint32_t i = 0; i < words.size(); ++i) {
                const uint32_t reg = first + i;
                if (reg >= base && reg - base < packet.count - 1)
                    words[i] = packet.dwords[reg - base + 1];
            }
        };
        snapshot(0x2e07, state_.localSize);
        snapshot(0x2e0c, program_);
        snapshot(0x2e12, state_.resources);
        snapshot(0x2e40, state_.userData);
        return std::nullopt;
    }
    if (packet.opcode != 0x15 || packet.count != 4) return std::nullopt;
    auto plan = state_;
    plan.programAddress = (uint64_t{program_[1] & 0xffu} << 40) | (uint64_t{program_[0]} << 8);
    plan.groups = {packet.dwords[0], packet.dwords[1], packet.dwords[2]};
    plan.initiator = packet.dwords[3];
    return plan;
}

}  // namespace fl::gpu
