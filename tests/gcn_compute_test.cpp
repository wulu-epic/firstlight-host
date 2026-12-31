#include "shaders/gcn_compute.h"
#include "gpu/compute_packet_trace.h"
#include "test_harness.h"

#include <array>

namespace {
class Memory final : public fl::shaders::ComputeMemory {
public:
    bool Read(uint64_t address, std::span<uint32_t> words) override {
        if (address < 0x1000 || address % 4 || address + words.size_bytes() > 0x1010) return false;
        for (auto& word : words) { word = data[(address - 0x1000) / 4]; address += 4; }
        return true;
    }
    bool Commit(std::span<const fl::shaders::ComputeWrite> writes) override {
        for (const auto& w : writes) if (w.address < 0x1000 || w.address >= 0x1010) return false;
        for (const auto& w : writes) data[(w.address - 0x1000) / 4] = w.value;
        return true;
    }
    bool ReadImageTexel(std::span<const uint32_t, 8>, fl::shaders::ImageTexelCoord coord,
                        std::span<uint32_t, 4> texel) override {
        if (coord.y != 0 || coord.layer != 0 || coord.lod != 0) return false;
        texel[0] = coord.x + 10;
        texel[1] = coord.x + 20;
        texel[2] = coord.x + 30;
        texel[3] = coord.x + 40;
        return true;
    }
    std::array<uint32_t, 4> data{};
};

fl::gpu::ComputeDispatchPlan Plan() {
    fl::gpu::ComputeDispatchPlan p{};
    p.groups = {1, 1, 1};
    p.localSize = {4, 1, 1};
    p.resources = {0, 8}; // four user SGPRs
    p.userData = {0x1000, 0x00040000, 4, 0x18027204};
    p.initiator = 1;
    return p;
}
}  // namespace

TEST(gcn_compute_stores_real_lane_values_in_a_dispatch) {
    // buffer_store_dword v0, v0, s[0:3], 0 idxen; s_endpgm
    const uint32_t code[] = {0xe0702000, 0x80000000, 0xbf810000};
    Memory memory;
    const auto result = fl::shaders::ExecuteGcnCompute(code, Plan(), memory);
    CHECK(result.failure == nullptr);
    CHECK_EQ(result.writes, 4u);
    CHECK_EQ(memory.data[0], 0u);
    CHECK_EQ(memory.data[1], 1u);
    CHECK_EQ(memory.data[3], 3u);
}

TEST(gcn_compute_seeds_group_and_local_y_across_waves) {
    const uint32_t code[] = {
        0x7e040204,             // v_mov_b32 v2, s4 (group Y)
        0xe0702000, 0x80000102, // buffer_store_dword v1, v2, s[0:3], 0 idxen
        0xbf810000,
    };
    auto plan = Plan();
    plan.groups = {1, 2, 1};
    plan.localSize = {16, 8, 1};
    plan.resources[1] |= 0x900; // group Y and two local ID components
    Memory memory;
    memory.data.fill(99);
    const auto result = fl::shaders::ExecuteGcnCompute(code, plan, memory);
    CHECK(result.failure == nullptr);
    CHECK_EQ(result.writes, 2u);
    CHECK_EQ(memory.data[0], 7u);
    CHECK_EQ(memory.data[1], 7u);
    CHECK_EQ(memory.data[2], 99u);
}

TEST(gcn_compute_barrier_waits_for_the_other_wave_lds_write) {
    const uint32_t code[] = {
        0xbefc03ff, 128,         // s_mov_b32 m0, 128
        0x34040282,             // v_lshlrev_b32 v2, 2, v1
        0xd8340000, 0x00000102, // ds_write_b32 v2, v1
        0xbf8a0000,             // s_barrier
        0x7e060280,             // v_mov_b32 v3, 0
        0xd8d80004, 0x04000003, // ds_read_b32 v4, v3 offset:4
        0xe0702000, 0x80000401, // buffer_store_dword v4, v1, s[0:3], 0 idxen
        0xbf810000,
    };
    auto plan = Plan();
    plan.localSize = {64, 2, 1};
    plan.resources[1] |= 0x8800; // 512 bytes of LDS and two local IDs
    Memory memory;
    const auto result = fl::shaders::ExecuteGcnCompute(code, plan, memory);
    CHECK(result.failure == nullptr);
    CHECK_EQ(memory.data[0], 1u);
    CHECK_EQ(memory.data[1], 1u);
}

TEST(gcn_compute_image_load_packs_masked_components) {
    const uint32_t code[] = {
        0xf0040200, 0x00000200, // image_load_mip v2, v[0:2], s[0:7] dmask:2
        0xe0702000, 0x80000200, // buffer_store_dword v2, v0, s[0:3], 0 idxen
        0xbf810000,
    };
    Memory memory;
    const auto result = fl::shaders::ExecuteGcnCompute(code, Plan(), memory);
    CHECK(result.failure == nullptr);
    CHECK_EQ(memory.data[0], 20u);
    CHECK_EQ(memory.data[3], 23u);
}

TEST(gcn_compute_converts_int32_to_the_full_f64_pair) {
    // v_mov_b32 v1, s2 (4); v_mov_b32 v6, s2; v_cvt_f64_i32 v10, v6;
    // store v10 at [v0], v11 at [v1]
    const uint32_t code[] = {
        0x7e020281,             // v_mov_b32 v1, 1
        0x7e0c0202,             // v_mov_b32 v6, s2
        0x7e140906,             // v_cvt_f64_i32 v10, v6
        0xe0702000, 0x80000a00, // buffer_store_dword v10, v0, s[0:3], 0 idxen
        0xe0702000, 0x80000b01, // buffer_store_dword v11, v1, s[0:3], 0 idxen
        0xbf810000,
    };
    Memory memory;
    const auto result = fl::shaders::ExecuteGcnCompute(code, Plan(), memory);
    CHECK(result.failure == nullptr);
    CHECK_EQ(memory.data[0], 0u);          // low dword of double(4.0)
    CHECK_EQ(memory.data[1], 0x40100000u); // high dword
}

TEST(gcn_compute_converts_f16_to_f32_bits) {
    // v_cvt_f32_f16 v12, s2 (0x3c00 = f16 1.0); store v12
    auto plan = Plan();
    plan.userData[2] = 0x3c00;
    const uint32_t code[] = {
        0x7e182002,             // v_cvt_f32_f16 v12, s2
        0xe0702000, 0x80000c00, // buffer_store_dword v12, v0, s[0:3], 0 idxen
        0xbf810000,
    };
    Memory memory;
    const auto result = fl::shaders::ExecuteGcnCompute(code, plan, memory);
    CHECK(result.failure == nullptr);
    CHECK_EQ(memory.data[0], 0x3f800000u);
}

TEST(gcn_compute_stores_adjacent_uint16_lighting_indices) {
    const uint32_t code[] = {0xe0102000, 0x80000000, 0xbf810000};
    auto plan = Plan();
    plan.userData[1] = 0x00020000;
    plan.userData[3] = 0x18014004;
    Memory memory;
    memory.data.fill(0xaaaaaaaau);
    const auto result = fl::shaders::ExecuteGcnCompute(code, plan, memory);
    CHECK(result.failure == nullptr);
    CHECK_EQ(memory.data[0], 0x00010000u);
    CHECK_EQ(memory.data[1], 0x00030002u);
    CHECK_EQ(memory.data[2], 0xaaaaaaaau);
}

TEST(gcn_compute_rounds_float16_storage_values_to_even) {
    using fl::shaders::RoundFloat16;
    CHECK_EQ(RoundFloat16(0x3f800000u), 0x3c00u);
    CHECK_EQ(RoundFloat16(0x3f801000u), 0x3c00u);
    CHECK_EQ(RoundFloat16(0x3f803000u), 0x3c02u);
    CHECK_EQ(RoundFloat16(0x33800000u), 1u);
    CHECK_EQ(RoundFloat16(0x33000000u), 0u);
    CHECK_EQ(RoundFloat16(0x80000000u), 0x8000u);
    CHECK_EQ(RoundFloat16(0xff800000u), 0xfc00u);
}

TEST(gcn_compute_does_not_commit_a_partially_executed_dispatch) {
    const uint32_t code[] = {0xe0702000, 0x80000000, 0xfa000000, 0, 0xbf810000};
    Memory memory;
    memory.data.fill(9);
    const auto result = fl::shaders::ExecuteGcnCompute(code, Plan(), memory);
    CHECK(result.failure != nullptr);
    CHECK_EQ(result.dword, 2u);
    CHECK_EQ(memory.data[0], 9u);
    CHECK_EQ(memory.data[3], 9u);
}

TEST(gcn_compute_readfirstlane_can_write_vcc_low) {
    const uint32_t code[] = {
        0xbefe0484,             // s_mov_b64 exec, 4 (only lane two)
        0x7ed40500,             // v_readfirstlane_b32 vcc_lo, v0
        0xbefe048f,             // s_mov_b64 exec, 15
        0x7e02026a,             // v_mov_b32 v1, vcc_lo
        0xe0702000, 0x80000100, // buffer_store_dword v1, v0, s[0:3], 0 idxen
        0xbf810000
    };
    Memory memory;
    const auto result = fl::shaders::ExecuteGcnCompute(code, Plan(), memory);
    CHECK(result.failure == nullptr);
    for (uint32_t value : memory.data) CHECK_EQ(value, 2u);
}

TEST(gcn_compute_gds_append_uses_the_active_lane_count_and_rolls_back) {
    auto plan = Plan();
    plan.groups[0] = 2;
    plan.resources[1] = 10;
    plan.userData[4] = 0x00040010; // M0 base 4, span 16 bytes
    const uint32_t code[] = {
        0xbefc0304,             // s_mov_b32 m0, s4
        0xbefe0485,             // s_mov_b64 exec, 5 (lanes zero and two)
        0xd8fa000c, 0x01000000, // ds_append v1 offset:12 gds
        0xe0702000, 0x80000100, // buffer_store_dword v1, v0, s[0:3], 0 idxen
        0xbf810000
    };
    Memory memory;
    std::array<std::optional<uint32_t>, 8> gds{};
    CHECK(fl::shaders::ExecuteGcnCompute(code, plan, memory, gds).failure != nullptr);
    gds[4] = 7;
    CHECK(fl::shaders::ExecuteGcnCompute(std::span(code).first(6), plan, memory, gds).failure != nullptr);
    CHECK_EQ(*gds[4], 7u);
    CHECK(fl::shaders::ExecuteGcnCompute(code, plan, memory, gds).failure == nullptr);
    CHECK_EQ(*gds[4], 11u);
    CHECK_EQ(memory.data[0], 9u);
    CHECK_EQ(memory.data[1], 0u);
    CHECK_EQ(memory.data[2], 9u);
}

TEST(gcn_vertex_exports_follow_the_indirect_first_vertex_across_waves) {
    const uint32_t code[] = {
        0xf80008cf, 0x00000000, // exp pos0, v0, v0, v0, v0
        0xf800020f, 0x00000000, // exp param0, v0, v0, v0, v0
        0xbf810000
    };
    const auto plan = Plan();
    Memory memory;
    std::array<fl::shaders::VertexExports, 69> vertices{};
    CHECK(fl::shaders::ExecuteGcnVertex(code, plan.userData, 5, vertices, memory).failure == nullptr);
    for (uint32_t i = 0; i < vertices.size(); ++i) {
        CHECK_EQ(vertices[i].written, 3u);
        CHECK_EQ(vertices[i].position[3], i + 5);
        CHECK_EQ(vertices[i].parameters[0][0], i + 5);
    }
}

TEST(gcn_vertex_max_clamps_its_result_before_export) {
    const uint32_t code[] = {0xd2200801, 0x0001e880,  // max v1, 0, 2.0 clamp
                             0xf80008cf, 0x01010101, 0xbf810000};
    Memory memory;
    std::array<fl::shaders::VertexExports, 1> vertices{};
    CHECK(fl::shaders::ExecuteGcnVertex(code, Plan().userData, 0, vertices, memory).failure == nullptr);
    CHECK_EQ(vertices[0].position[0], 0x3f800000u);
}

TEST(gcn_vertex_keeps_nine_parameters_for_indexed_meshes) {
    const uint32_t code[] = {
        0xf800000fu | (12u << 4), 0,  // position from v0
        0xf800000fu | (38u << 4), 0,  // PARAM6 from v0
        0xf800000fu | (39u << 4), 0,  // PARAM7 from v0
        0xf800000fu | (40u << 4), 0,  // PARAM8 from v0
        0xbf810000,
    };
    Memory memory;
    std::array<fl::shaders::VertexExports, 1> vertices{};
    const auto result = fl::shaders::ExecuteGcnVertex(code, Plan().userData, 17, vertices, memory);
    CHECK(result.failure == nullptr);
    CHECK_EQ(vertices[0].written, 0x381u);
    const uint32_t indices[] = {0};
    const auto packed = fl::shaders::PackIndexedExports(vertices, indices, vertices[0].written, 9);
    CHECK_EQ(packed.size(), 10u);
    CHECK_EQ(packed[7][0], 17u);
    CHECK_EQ(packed[8][3], 17u);
    CHECK_EQ(packed[9][3], 17u);
}

TEST(gcn_quad_expansion_keeps_the_provoking_corner_and_export_words) {
    std::array<fl::shaders::VertexExports, 4> vertices{};
    for (unsigned i = 0; i < vertices.size(); ++i) {
        vertices[i].written = 0x3f;
        vertices[i].position = {i, 0x3f800000, 0, 0x3f800000};
        vertices[i].parameters[3][0] = i + 10;
    }
    const auto texels = fl::shaders::ExpandQuadExports(vertices);
    CHECK_EQ(texels.size(), 36u);
    constexpr std::array<unsigned, 6> corner{0, 1, 2, 0, 2, 3};
    for (unsigned i = 0; i < corner.size(); ++i) {
        CHECK_EQ(texels[i * 6][0], corner[i]);
        CHECK_EQ(texels[i * 6][1], 0xbf800000u);
        CHECK_EQ(texels[i * 6 + 4][0], corner[i] + 10);
    }
    vertices[3].written = 0;
    CHECK(fl::shaders::ExpandQuadExports(vertices).empty());
}

TEST(compute_queue_cursor_tracks_growth_wrap_and_fence_rewrites) {
    fl::gpu::ComputeQueueCursor cursor;
    std::array<uint32_t, 8> ring{};
    CHECK_EQ(cursor.Update(ring.data(), 3), 0u);
    ring[1] = 0xc0001000; // existing fence was consumed and replaced by NOP
    CHECK_EQ(cursor.Update(ring.data(), 3), 3u);
    CHECK_EQ(cursor.Update(ring.data(), 8), 3u);
    CHECK_EQ(cursor.Update(ring.data(), 2), 0u); // ring wrapped
    CHECK_EQ(cursor.Update(ring.data() + 2, 3), 0u); // fresh base
}

TEST(gcn_vertex_fetch_expands_packed_half_and_normalized_bytes) {
    const uint32_t code[] = {
        0xe0042000, 0x80000100, // buffer_load_format_xy v[1:2], v0, s[0:3], 0 idxen
        0xf80008cf, 0x02010201,
        0xbf810000,
    };
    auto plan = Plan();
    plan.userData[2] = 1;
    Memory memory;
    std::array<fl::shaders::VertexExports, 1> vertices{};
    plan.userData[3] = 0x0002f22c; // float16x2
    memory.data[0] = 0xc0003c00;
    CHECK(fl::shaders::ExecuteGcnVertex(code, plan.userData, 0, vertices, memory).failure == nullptr);
    CHECK_EQ(vertices[0].position[0], 0x3f800000u);
    CHECK_EQ(vertices[0].position[1], 0xc0000000u);
    plan.userData[3] = 0x00050fac; // unorm8x4
    memory.data[0] = 0x00ff00ff;
    CHECK(fl::shaders::ExecuteGcnVertex(code, plan.userData, 0, vertices, memory).failure == nullptr);
    CHECK_EQ(vertices[0].position[0], 0x3f800000u);
    CHECK_EQ(vertices[0].position[1], 0u);
}

TEST(gcn_indexed_exports_preserve_guest_index_order_and_reject_missing_exports) {
    std::array<fl::shaders::VertexExports, 3> vertices{};
    for (size_t i = 0; i < vertices.size(); ++i) {
        vertices[i].written = 7;
        vertices[i].position[0] = static_cast<uint32_t>(i);
    }
    const std::array<uint32_t, 3> indices{2, 0, 0};
    const auto packed = fl::shaders::PackIndexedExports(vertices, indices, 7);
    CHECK_EQ(packed.size(), 18u);
    CHECK_EQ(packed[0][0], 2u);
    CHECK_EQ(packed[6][0], 0u);
    CHECK_EQ(packed[12][0], 0u);
    vertices[2].parameters[5][0] = 0x80;
    const auto sixParameters = fl::shaders::PackIndexedExports(vertices, indices, 7, 6);
    CHECK_EQ(sixParameters.size(), 21u);
    CHECK_EQ(sixParameters[6][0], 0x80u);
    CHECK_EQ(sixParameters[7][0], 0u);
    vertices[2].written = 3;
    CHECK(fl::shaders::PackIndexedExports(vertices, indices, 7).empty());
}

TEST(gcn_vertex_fetch_decodes_title_packed_attributes_and_selectors) {
    const uint32_t program[] = {
        0xe0002000, 0x80000100, // buffer_load_format_x v1, v0, s[0:3]
        0xe0082000, 0x80010200, // buffer_load_format_xyz v[2:4], v0, s[4:7]
        0xf80008cf, 0x04030201,
        0xbf810000,
    };
    auto plan = Plan();
    plan.userData = {0x1002, 0x00040000, 1, 0x00017204,
                     0x1004, 0x00040000, 1, 0x000493ac};
    Memory memory;
    memory.data = {0xc0000000, 0x2007fdff};
    std::array<fl::shaders::VertexExports, 1> vertices{};
    CHECK(fl::shaders::ExecuteGcnVertex(program, plan.userData, 0, vertices, memory).failure == nullptr);
    CHECK_EQ(vertices[0].position[0], 0xc0000000u);
    CHECK_EQ(vertices[0].position[1], 0x3f800000u);
    CHECK_EQ(vertices[0].position[2], 0x3f800000u);
    CHECK_EQ(vertices[0].position[3], 0xbf800000u);
}

TEST(gcn_vertex_fetch_sign_extends_packed_16bit_indices) {
    const uint32_t program[] = {
        0xe00c2000, 0x80000100, // buffer_load_format_xyzw v[1:4], v0, s[0:3]
        0xf80008cf, 0x04030201,
        0xbf810000,
    };
    auto plan = Plan();
    plan.userData = {0x1000, 0x00080000, 1, 0x00065fac}; // 16_16_16_16 SINT
    Memory memory;
    memory.data = {0x80007fff, 0x0001ffff};
    std::array<fl::shaders::VertexExports, 1> vertices{};
    CHECK(fl::shaders::ExecuteGcnVertex(program, plan.userData, 0, vertices, memory).failure == nullptr);
    CHECK_EQ(vertices[0].position[0], 0x00007fffu);
    CHECK_EQ(vertices[0].position[1], 0xffff8000u);
    CHECK_EQ(vertices[0].position[2], 0xffffffffu);
    CHECK_EQ(vertices[0].position[3], 1u);
}

TEST(gcn_vertex_fetch_zero_extends_packed_16bit_indices) {
    const uint32_t program[] = {
        0xe00c2000, 0x80000100, // buffer_load_format_xyzw v[1:4], v0, s[0:3]
        0xf80008cf, 0x04030201,
        0xbf810000,
    };
    auto plan = Plan();
    plan.userData = {0x1000, 0x00080000, 1, 0x00064fac}; // 16_16_16_16 UINT
    Memory memory;
    memory.data = {0x80007fff, 0x0001ffff};
    std::array<fl::shaders::VertexExports, 1> vertices{};
    CHECK(fl::shaders::ExecuteGcnVertex(program, plan.userData, 0, vertices, memory).failure == nullptr);
    CHECK_EQ(vertices[0].position[0], 0x00007fffu);
    CHECK_EQ(vertices[0].position[1], 0x00008000u);
    CHECK_EQ(vertices[0].position[2], 0x0000ffffu);
    CHECK_EQ(vertices[0].position[3], 1u);
}
