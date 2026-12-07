// G5 slice 2: the frame executor's state model. The fixtures encode
// the live-measured register laws (E-G5.1..E-G5.4) with synthetic
// values - no game data.
#include "gpu/draw_executor.h"
#include "gpu/pm4_decode.h"
#include "gpu/pm4_recorder.h"

#include <string_view>
#include <vector>

#include "test_harness.h"

using fl::gpu::DrawPlan;
using fl::gpu::FrameExecutor;
using fl::gpu::Pm4DecodeBuffer;
using fl::gpu::Pm4Recorder;

namespace {

uint32_t Type3Header(uint32_t count, uint32_t opcode) {
    return 0xC0000000u | (count << 16) | (opcode << 8);
}

// SET_SH_REG burst: {relBase, values...} (count = #values).
void SetSh(std::vector<uint32_t>& cb, uint32_t relBase,
           std::vector<uint32_t> values) {
    cb.push_back(Type3Header(static_cast<uint32_t>(values.size()), 0x69));
    cb.push_back(relBase);
    for (uint32_t v : values) cb.push_back(v);
}

void SetContext(std::vector<uint32_t>& cb, uint32_t relBase,
                std::vector<uint32_t> values) {
    cb.push_back(Type3Header(static_cast<uint32_t>(values.size()), 0x76));
    cb.push_back(relBase);
    for (uint32_t v : values) cb.push_back(v);
}

void DrawIndexAuto(std::vector<uint32_t>& cb, uint32_t indexCount) {
    // E-G5.3: {index_count, draw_initiator=2}.
    cb.push_back(Type3Header(1, 0x2D));
    cb.push_back(indexCount);
    cb.push_back(2);
}

}  // namespace

TEST(draw_executor_user_data_lands_in_the_stage_slots) {
    // The live shapes: PS slots = SH rel 0..7 (s0 = the compare
    // threshold), VS slots = SH rel 0x40..0x47.
    std::vector<uint32_t> cb;
    SetSh(cb, 0, {0x00000000, 0x11111111});
    SetSh(cb, 5, {0x00ebd400});
    SetSh(cb, 0x40, {0x12345678});
    SetSh(cb, 0x47, {0x87654321});
    Pm4Recorder rec;
    CHECK_EQ(Pm4DecodeBuffer(cb.data(), cb.size(), rec),
             static_cast<int>(cb.size() / 3));
    FrameExecutor exec;
    for (const auto& r : rec.records()) {
        fl::gpu::Pm4Packet p{};
        p.header = r.header;
        p.opcode = r.opcode;
        p.type = r.type;
        p.dwords = r.payload.data();
        p.count = static_cast<uint32_t>(r.payload.size());
        exec.Packet(p);
    }
    CHECK_EQ(exec.state().userDataPs[0], 0x00000000u);
    CHECK_EQ(exec.state().userDataPs[1], 0x11111111u);
    CHECK_EQ(exec.state().userDataPs[5], 0x00ebd400u);
    CHECK_EQ(exec.state().userDataVs[0], 0x12345678u);
    CHECK_EQ(exec.state().userDataVs[7], 0x87654321u);
    CHECK_TRUE(exec.plans().empty());
}

TEST(draw_executor_draw_snapshots_the_state) {
    // State, then a draw, then MORE state, then another draw: each
    // plan must hold the state AT ITS draw (no cross-talk).
    std::vector<uint32_t> cb;
    SetSh(cb, 0, {0x00000000});
    SetContext(cb, 0x0C, {0x00d10000});   // the sampled surface (page)
    SetContext(cb, 0x318, {0x00ebd700});  // the MRT base (page)
    SetSh(cb, 0x318, {0x00ec5680});       // the display base (page)
    DrawIndexAuto(cb, 4);
    SetContext(cb, 0x0C, {0x00d14000});   // the frame-2 surface
    DrawIndexAuto(cb, 3);
    Pm4Recorder rec;
    Pm4DecodeBuffer(cb.data(), cb.size(), rec);
    FrameExecutor exec;
    for (const auto& r : rec.records()) {
        fl::gpu::Pm4Packet p{};
        p.header = r.header;
        p.opcode = r.opcode;
        p.type = r.type;
        p.dwords = r.payload.data();
        p.count = static_cast<uint32_t>(r.payload.size());
        exec.Packet(p);
    }
    CHECK_EQ(exec.plans().size(), static_cast<size_t>(2));
    const DrawPlan& d0 = exec.plans()[0];
    CHECK_EQ(d0.vertexCount, 4u);
    CHECK_EQ(d0.drawInitiator, 2u);
    CHECK_EQ(d0.sampledSurfacePage, 0x00d10000u);
    CHECK_EQ(d0.mrtBasePage, 0x00ebd700u);
    CHECK_EQ(d0.displayBasePage, 0x00ec5680u);
    CHECK_EQ(d0.userDataPs[0], 0x00000000u);
    const DrawPlan& d1 = exec.plans()[1];
    CHECK_EQ(d1.vertexCount, 3u);
    CHECK_EQ(d1.sampledSurfacePage, 0x00d14000u);
    CHECK_EQ(d1.mrtBasePage, 0x00ebd700u);
}

TEST(draw_executor_draw_packet_decodes_and_names) {
    // The draw packet flows through the decoder with the alignment
    // law intact (payload = count+1): the walk stays on headers.
    CHECK_EQ(std::string_view(fl::gpu::Pm4OpcodeName(0x2D)),
             "DRAW_INDEX_AUTO");
    std::vector<uint32_t> cb;
    DrawIndexAuto(cb, 4);
    DrawIndexAuto(cb, 3);
    Pm4Recorder rec;
    CHECK_EQ(Pm4DecodeBuffer(cb.data(), cb.size(), rec), 2);
    CHECK_EQ(rec.records()[0].opcode, 0x2Du);
    CHECK_EQ(rec.records()[0].payload[0], 4u);
    CHECK_EQ(rec.records()[0].payload[1], 2u);
    CHECK_EQ(rec.records()[1].opcode, 0x2Du);
    CHECK_EQ(rec.records()[1].payload[0], 3u);
}

TEST(draw_executor_reset_clears_everything) {
    std::vector<uint32_t> cb;
    SetSh(cb, 0, {0x42});
    DrawIndexAuto(cb, 4);
    Pm4Recorder rec;
    Pm4DecodeBuffer(cb.data(), cb.size(), rec);
    FrameExecutor exec;
    for (const auto& r : rec.records()) {
        fl::gpu::Pm4Packet p{};
        p.header = r.header;
        p.opcode = r.opcode;
        p.type = r.type;
        p.dwords = r.payload.data();
        p.count = static_cast<uint32_t>(r.payload.size());
        exec.Packet(p);
    }
    CHECK_EQ(exec.plans().size(), static_cast<size_t>(1));
    exec.Reset();
    CHECK_TRUE(exec.plans().empty());
    CHECK_EQ(exec.state().userDataPs[0], 0u);
}
