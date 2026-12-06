#include "gpu/pm4_recorder.h"

#include <utility>

namespace fl::gpu {

void Pm4Recorder::Packet(const Pm4Packet& packet) {
    if (max_ != 0 && records_.size() >= max_) {
        ++dropped_;
        // The histogram still counts (the summary stays truthful even
        // when the ring is full).
        for (auto& e : histogram_) {
            if (e.first == packet.opcode) {
                ++e.second;
                return;
            }
        }
        histogram_.emplace_back(packet.opcode, 1u);
        return;
    }
    Record r{};
    r.header = packet.header;
    r.opcode = packet.opcode;
    r.type = packet.type;
    r.payload.assign(packet.dwords, packet.dwords + packet.count);
    records_.push_back(std::move(r));
    for (auto& e : histogram_) {
        if (e.first == packet.opcode) {
            ++e.second;
            return;
        }
    }
    histogram_.emplace_back(packet.opcode, 1u);
}

void Pm4Recorder::Reset() {
    records_.clear();
    histogram_.clear();
    dropped_ = 0;
}

}  // namespace fl::gpu
