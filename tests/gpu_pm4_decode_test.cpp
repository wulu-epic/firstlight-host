// G1 acceptance: the PM4 decoder turns synthetic command buffers into
// the expected recorded packets. Fixture shapes mirror the live g203
// hand-decode (alignment law: type-3 payload = count+1) with synthetic
// payload values - no game data.
#include "gpu/pm4_decode.h"
#include "gpu/pm4_recorder.h"

#include <string_view>
#include <vector>

#include "test_harness.h"

using fl::gpu::Pm4DecodeBuffer;
using fl::gpu::Pm4OpcodeName;
using fl::gpu::Pm4Recorder;

namespace {

uint32_t Type3Header(uint32_t count, uint32_t opcode, uint32_t tail) {
    return 0xC0000000u | (count << 16) | (opcode << 8) | tail;
}

}  // namespace

TEST(pm4_decode_reg_bursts_align_on_count_plus_one) {
    // The g203 shape: NOP pad pairs, then SET_CONTEXT_REG (0x69) and
    // SET_SH_REG (0x76) bursts. payload = count+1 must keep the walk on
    // every header.
    std::vector<uint32_t> cb;
    auto nop = [&]() {
        cb.push_back(Type3Header(0, 0x10, 0));  // 0xC0001000 + 1 pad dword
        cb.push_back(0);
    };
    nop();
    nop();
    cb.push_back(Type3Header(1, 0x69, 0));  // SET_CONTEXT_REG, 2 payload
    cb.push_back(0x0007);
    cb.push_back(0x01ff);
    cb.push_back(Type3Header(1, 0x76, 0));  // SET_SH_REG, 2 payload
    cb.push_back(0x0205);
    cb.push_back(0x0242);

    Pm4Recorder rec;
    CHECK_EQ(Pm4DecodeBuffer(cb.data(), cb.size(), rec), 4);
    CHECK_EQ(rec.records().size(), static_cast<size_t>(4));
    // The walks stayed on headers: every record decodes as its opcode.
    CHECK_EQ(rec.records()[0].opcode, 0x10u);
    CHECK_EQ(rec.records()[2].opcode, 0x69u);
    CHECK_EQ(rec.records()[2].payload.size(), static_cast<size_t>(2));
    CHECK_EQ(rec.records()[2].payload[0], 0x0007u);
    CHECK_EQ(rec.records()[3].opcode, 0x76u);
    CHECK_EQ(rec.records()[3].payload[1], 0x0242u);
}

TEST(pm4_decode_names_the_validated_families) {
    // E127: the names follow the AMD PM4 opcode table (shadPS4
    // AmdGpu::PM4ItOpcode); 0x69 = SET_CONTEXT_REG, 0x76 = SET_SH_REG.
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x47)), "EVENT_WRITE_EOP");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x50)), "DMA_DATA");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x58)), "ACQUIRE_MEM");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x3C)), "WAIT_REG_MEM");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x49)), "RELEASE_MEM");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x37)), "WRITE_DATA");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x69)), "SET_CONTEXT_REG");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x76)), "SET_SH_REG");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x3F)), "INDIRECT_BUFFER");
    CHECK_EQ(std::string_view(Pm4OpcodeName(0x99)), "unk-0x99");
}

TEST(pm4_decode_truncated_tail_stops_cleanly) {
    // The g203 tail: the CB ends with a pred packet whose payload
    // overruns the buffer - the walk stops, nothing is fabricated.
    std::vector<uint32_t> cb = {
        Type3Header(1, 0x69, 0), 0x0205, 0x0242,
        0xcbe82000u,  // pred type-3, count far beyond the end
        0x80000000u,
    };
    Pm4Recorder rec;
    CHECK_EQ(Pm4DecodeBuffer(cb.data(), cb.size(), rec), 1);
    CHECK_EQ(rec.records().size(), static_cast<size_t>(1));
    CHECK_EQ(rec.records()[0].opcode, 0x69u);
}

TEST(pm4_decode_does_not_read_payload_past_a_trailing_nop_header) {
    const uint32_t cb[] = {0xc0001000u, 0, 0xc0001000u};
    Pm4Recorder rec;
    CHECK_EQ(Pm4DecodeBuffer(cb, 3, rec), 1);
    CHECK_EQ(rec.records().size(), 1u);
}

TEST(pm4_decode_histogram_counts_every_opcode) {
    std::vector<uint32_t> cb;
    for (int i = 0; i < 3; ++i) {
        cb.push_back(Type3Header(1, 0x76, 0));
        cb.push_back(0x47 + static_cast<uint32_t>(i));
        cb.push_back(0);
    }
    cb.push_back(Type3Header(0, 0x10, 0));  // NOP + pad
    cb.push_back(0);
    Pm4Recorder rec;
    CHECK_EQ(Pm4DecodeBuffer(cb.data(), cb.size(), rec), 4);
    CHECK_EQ(rec.histogram().size(), static_cast<size_t>(2));
    CHECK_EQ(rec.histogram()[0].first, 0x76u);
    CHECK_EQ(rec.histogram()[0].second, 3u);
    CHECK_EQ(rec.histogram()[1].first, 0x10u);
    CHECK_EQ(rec.histogram()[1].second, 1u);
}

TEST(pm4_decode_ring_capacity_keeps_the_histogram_truthful) {
    std::vector<uint32_t> cb;
    for (int i = 0; i < 5; ++i) {
        cb.push_back(Type3Header(0, 0x69, 0));  // 1 payload dword each
        cb.push_back(0x1000u + static_cast<uint32_t>(i));
    }
    Pm4Recorder rec(3);  // ring of 3: 2 dropped, all 5 counted
    CHECK_EQ(Pm4DecodeBuffer(cb.data(), cb.size(), rec), 5);
    CHECK_EQ(rec.records().size(), static_cast<size_t>(3));
    CHECK_EQ(rec.dropped(), static_cast<size_t>(2));
    CHECK_EQ(rec.histogram()[0].second, 5u);
}
