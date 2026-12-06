#pragma once
// G1: the test-visible recorder backend for ICommandSink. Copies each
// decoded packet (bounded ring) and exposes the summaries the goal
// ladder's acceptance criteria consume: per-opcode histogram and the
// recorded sequence.
#include <cstdint>
#include <vector>

#include "gpu/command_sink.h"

namespace fl::gpu {

class Pm4Recorder : public ICommandSink {
  public:
    struct Record {
        uint32_t header;
        uint32_t opcode;
        uint32_t type;
        std::vector<uint32_t> payload;
    };

    // maxPackets = the ring capacity (0 = unlimited; tests use small).
    explicit Pm4Recorder(size_t maxPackets = 0) : max_(maxPackets) {}

    void Packet(const Pm4Packet& packet) override;
    void Reset();

    const std::vector<Record>& records() const { return records_; }
    // Per-opcode delivered-packet counts, opcode order = first sight.
    const std::vector<std::pair<uint32_t, uint32_t>>& histogram() const {
        return histogram_;
    }
    size_t dropped() const { return dropped_; }

  private:
    size_t max_;
    std::vector<Record> records_;
    std::vector<std::pair<uint32_t, uint32_t>> histogram_;
    size_t dropped_ = 0;
};

}  // namespace fl::gpu
