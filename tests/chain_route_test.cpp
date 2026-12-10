// Investigation 11: the chain-pass routing table. Each title-composite
// program declares its own resource surface (the per-program doctrine);
// the routing derives the pass class and the guest input addresses from
// the DrawPlan's user-data words alone (pure - no Vulkan, no game
// data). The descriptor shapes below are the measured live values from
// PROGRESS.md "INVESTIGATION 11" (register words / addresses, the same
// currency as the V# pinned in vulkan_draw_pipe.cpp's EnsureVbuf).
#include "test_harness.h"

#include <span>

#include "gpu/chain_route.h"

namespace {

using fl::gpu::ChainPassClass;
using fl::gpu::DrawPlan;
using fl::gpu::RouteChainPass;

DrawPlan PlanWithPs(uint64_t ps, const uint32_t ud[16]) {
    DrawPlan plan{};
    plan.kind = fl::gpu::DrawKind::Auto;
    plan.vertexCount = 3;
    plan.psProgramAddress = ps;
    plan.vsProgramAddress = 0x16da9a500ull;
    plan.color0.width = 1920;
    plan.color0.height = 1080;
    for (int i = 0; i < 16; ++i) plan.userDataPs[i] = ud[i];
    return plan;
}

}  // namespace

TEST(chain_route_video_present_decodes_y_and_scalar) {
    // The video-present PS (16da94400): the inline T# ud0..7 names the
    // Y plane (page form: base page 0xd1000 -> byte base 0xd1000000);
    // ud12 is the flat descriptor/constant block address.
    uint32_t ud[16] = {};
    ud[0] = 0x00d10000;  // T# word0: base, 256B-page form
    ud[1] = 0x00100000;  // T# word1: data format 1 (R8), no base hi
    ud[2] = 0x010dc77f;  // T# word2: 1920x1080 minus one
    ud[3] = 0x94e00f2e;  // T# word3: type 9, tile mode, selects
    ud[4] = 0x00efe000;  // T# word4: depth/pitch
    ud[12] = 0xea800000;  // the flat scalar block (measured ping-pong)
    const auto route = RouteChainPass(PlanWithPs(0x16da94400ull, ud));
    CHECK(route.cls == ChainPassClass::kVideoPresent);
    CHECK_EQ(route.yAddr, 0xd1000000ull);
    CHECK_EQ(route.scalarAddr, 0xea800000ull);
    CHECK_EQ(route.scalarBytes, size_t{256});
    CHECK_EQ(route.inputPage, 0ull);
}

TEST(chain_route_buffer_fill_decodes_vnum_descriptor) {
    // The buffer-fill PS (16da9f100): ud0..3 is a gfx8 V# (full byte
    // base, stride, record count) - measured live: stride 16, 1 record
    // = the four color dwords the program s_buffer_loads and exports.
    uint32_t ud[16] = {};
    ud[0] = 0xc8e8a290;
    ud[1] = 0x00100000;
    ud[2] = 0x00000001;
    ud[3] = 0x20077fac;
    const auto route = RouteChainPass(PlanWithPs(0x16da9f100ull, ud));
    CHECK(route.cls == ChainPassClass::kBufferFill);
    CHECK_EQ(route.scalarAddr, 0xc8e8a290ull);
    CHECK_EQ(route.scalarBytes, size_t{16});
    CHECK_EQ(route.yAddr, 0ull);
    CHECK_EQ(route.inputPage, 0ull);
}

TEST(chain_route_composite_names_prior_target) {
    // The composite PS (16da92000, the movie pair's PS in its chain
    // role): the inline T# ud0..7 samples the buffer-fill/video pass
    // target (measured: base page 0xebd700 = ebd70000, 1920x1080).
    uint32_t ud[16] = {};
    ud[0] = 0x00ebd700;
    ud[1] = 0x00a00000;
    ud[2] = 0x710dc77f;
    ud[3] = 0x94e00f2e;
    ud[4] = 0x00efe000;
    const auto route = RouteChainPass(PlanWithPs(0x16da92000ull, ud));
    CHECK(route.cls == ChainPassClass::kComposite);
    CHECK_EQ(route.inputPage, 0xebd700ull);
    CHECK_EQ(route.yAddr, 0ull);
    CHECK_EQ(route.scalarAddr, 0ull);
}

TEST(chain_route_atlas_decodes_bc_texture) {
    // The atlas PS (16da98f00): the inline T# ud0..7 names its sampled
    // texture - measured live: a 1x1 BC1 (data format 35) at base
    // 0x1607F100, tile mode 13 (one block - linear-exact at this
    // size), sampler descriptor at ud[8..11].
    uint32_t ud[16] = {};
    ud[0] = 0x016007f1;
    ud[1] = 0x02300000;
    ud[2] = 0x00000000;
    ud[3] = 0x84d00fac;
    ud[8] = 0x00000892;  // the S# the ssamp code 8 names
    ud[9] = 0x00fff000;
    ud[10] = 0x05500000;
    const auto route = RouteChainPass(PlanWithPs(0x16da98f00ull, ud));
    CHECK(route.cls == ChainPassClass::kAtlas);
    CHECK_EQ(route.texAddr, 0x16007f100ull);
    CHECK_EQ(route.texWidth, 1u);
    CHECK_EQ(route.texHeight, 1u);
    CHECK_EQ(route.texDataFormat, 35u);
    CHECK_EQ(route.yAddr, 0ull);
    CHECK_EQ(route.inputPage, 0ull);
}

TEST(chain_route_atlas_invalid_texture_fails_closed) {
    uint32_t ud[16] = {};
    ud[0] = 0x016007f1;
    ud[1] = 0x02300000;
    ud[2] = 0x00000000;
    ud[3] = 0x14d00fac;  // type nibble 1 < 8: not a T#
    CHECK(RouteChainPass(PlanWithPs(0x16da98f00ull, ud)).cls ==
          ChainPassClass::kUnknown);
}

TEST(chain_route_unknown_program_fails_closed) {
    uint32_t ud[16] = {};
    ud[0] = 0x00d10000;
    ud[1] = 0x00100000;
    ud[2] = 0x010dc77f;
    ud[3] = 0x94e00f2e;
    CHECK(RouteChainPass(PlanWithPs(0x16da99999ull, ud)).cls ==
          ChainPassClass::kUnknown);
}

TEST(chain_route_composite_invalid_descriptor_fails_closed) {
    // A composite whose ud0..7 does not decode as a T# (type < 8) is
    // not routable - never guess an input target.
    uint32_t ud[16] = {};
    ud[0] = 0x00ebd700;
    ud[1] = 0x00a00000;
    ud[2] = 0x710dc77f;
    ud[3] = 0x14e00f2e;  // type nibble 1 < 8: invalid
    CHECK(RouteChainPass(PlanWithPs(0x16da92000ull, ud)).cls ==
          ChainPassClass::kUnknown);
}

TEST(chain_route_buffer_fill_invalid_descriptor_fails_closed) {
    uint32_t ud[16] = {};
    ud[0] = 0xc8e8a290;
    ud[1] = 0x00100000;
    ud[2] = 0x00000001;
    ud[3] = 0x40077fac;  // dword3 top bits set: not a V#
    CHECK(RouteChainPass(PlanWithPs(0x16da9f100ull, ud)).cls ==
          ChainPassClass::kUnknown);
}
