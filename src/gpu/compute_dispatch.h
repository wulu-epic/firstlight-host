#pragma once

#include <array>
#include <optional>

#include "gpu/command_sink.h"

namespace fl::gpu {

struct ComputeDispatchPlan {
    uint64_t programAddress = 0;
    std::array<uint32_t, 3> groups{};
    std::array<uint32_t, 3> localSize{};
    std::array<uint32_t, 2> resources{};
    std::array<uint32_t, 16> userData{};
    uint32_t initiator = 0;
};

class ComputeRegisterState {
public:
    std::optional<ComputeDispatchPlan> Packet(const Pm4Packet& packet);

private:
    std::array<uint32_t, 2> program_{};
    ComputeDispatchPlan state_{};
};

}  // namespace fl::gpu
