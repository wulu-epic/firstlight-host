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
#include "gpu/compute_dispatch.h"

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
    auto plan = PlanWithPs(0x16da9f100ull, ud);
    plan.color0.info = 0x8828;
    plan.colorTargetMask = 0xf;
    const auto route = RouteChainPass(plan);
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
    auto plan = PlanWithPs(0x16da98f00ull, ud);
    plan.mrtBasePage = 0x187ec00;
    const auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kAtlas);
    CHECK_EQ(route.targetPage, 0x187ec00ull);
    CHECK_EQ(route.texAddr, 0x16007f100ull);
    CHECK_EQ(route.texWidth, 1u);
    CHECK_EQ(route.texHeight, 1u);
    CHECK_EQ(route.texDataFormat, 35u);
    CHECK_EQ(route.texNumberFormat, 0u);
    CHECK_EQ(route.texTileMode, 13u);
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

TEST(chain_route_produce9_names_entry_image_scalars_and_descriptor_pointer) {
    // The upstream producer PS (16da8c900, G12-104/112/129): the entry
    // inline T# ud0..7 names page eb2000 (1920x1080, pitch 2048, data
    // format 4 = 32, number 7 = float, tile mode 0); ud8..11 is the
    // s8:s11 V# (stride 16, 2 records = 32 bytes); ud12/13 is the
    // s12:s13 pointer whose descriptor blocks the SMRD reloads read.
    uint32_t ud[16] = {};
    ud[0] = 0x00eb2000;
    ud[1] = (4u << 20) | (7u << 26);
    ud[2] = 0x010dc77f;   // 1920x1080 minus one
    ud[3] = 0x90000f2e;   // type 9, tile mode 0
    ud[4] = 2047u << 13;  // pitch 2048, depth 1
    ud[8] = 0xc8ed39c0;
    ud[9] = 0x00100000;
    ud[10] = 2;           // stride 16, records 2 = 32 bytes
    ud[11] = 0x20077fac;
    ud[12] = 0xe9e082b0;
    ud[13] = 0;
    auto plan = PlanWithPs(0x16da8c900ull, ud);
    plan.color0.width = 960;
    plan.color0.height = 540;
    plan.color0.info = (12u << 2) | (7u << 8);
    plan.mrtBasePage = 0x184b100;
    const auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kProduce);
    CHECK_EQ(route.inputPage, 0xeb2000ull);
    CHECK_EQ(route.scalarAddr, 0xc8ed39c0ull);
    CHECK_EQ(route.scalarBytes, size_t{32});
    CHECK_EQ(route.descPtrAddr, 0xe9e082b0ull);
    CHECK_EQ(route.targetPage, 0x184b100ull);
}

TEST(chain_route_produce9_rejects_wrong_target_format) {
    // The producer's target feeds #10's float16 route: a non-12/7
    // target is not the measured shape - fail closed.
    uint32_t ud[16] = {};
    ud[0] = 0x00eb2000;
    ud[1] = (4u << 20) | (7u << 26);
    ud[2] = 0x010dc77f;
    ud[3] = 0x90000f2e;
    ud[4] = 2047u << 13;
    ud[8] = 0xc8ed39c0;
    ud[9] = 0x00100000;
    ud[10] = 2;
    ud[11] = 0x20077fac;
    ud[12] = 0xe9e082b0;
    auto plan = PlanWithPs(0x16da8c900ull, ud);
    plan.color0.width = 960;
    plan.color0.height = 540;
    plan.color0.info = (10u << 2) | (0u << 8);
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.color0.info = (12u << 2) | (7u << 8);
    plan.userDataPs[10] = 0;  // the s8 V# loses its record count
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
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
TEST(chain_route_hdr_producer_requires_float_image_and_scalar_buffer) {
    uint32_t ud[16] = {};
    ud[0] = 0x00123400;
    ud[1] = (12u << 20) | (7u << 26);
    ud[2] = (63u << 14) | 127u;
    ud[3] = 0x90000fac;
    ud[4] = 127u << 13;
    ud[8] = 0x12340000;
    ud[9] = 16u << 16;
    ud[10] = 2;
    ud[11] = 0;
    auto plan = PlanWithPs(0x16da8d500ull, ud);
    plan.color0.info = (12u << 2) | (7u << 8);
    const auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kHdrComposite);
    CHECK_EQ(route.inputPage, 0x00123400ull);
    plan.mrtBasePage = 0x00123400u;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.mrtBasePage = 0;
    CHECK_EQ(route.scalarAddr, 0x12340000ull);
    CHECK_EQ(route.scalarBytes, size_t{32});
    CHECK_EQ(route.texWidth, 128u);
    CHECK_EQ(route.texHeight, 64u);
    CHECK(!route.texSwapRedBlue);
    plan.userDataPs[3] = (plan.userDataPs[3] & ~0xfffu) | 0xf2eu;
    CHECK(RouteChainPass(plan).texSwapRedBlue);
    plan.userDataPs[3] = (plan.userDataPs[3] & ~0xfffu) | 0xf24u;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.userDataPs[3] = ud[3];
    plan.userDataPs[1] = 10u << 20;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.userDataPs[1] = ud[1];
    plan.userDataPs[10] = 0;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_menu11_requires_expected_entry_and_descriptor_pointer) {
    uint32_t ud[16]{};
    ud[0] = 0x00123400;
    ud[1] = 12u << 20;
    ud[2] = (63u << 14) | 127u;
    ud[3] = 0x90e00f2eu;
    ud[4] = 127u << 13;
    ud[12] = 0x12340000;
    auto plan = PlanWithPs(0x16dab7100ull, ud);
    plan.color0.info = (12u << 2) | (7u << 8);
    plan.mrtBasePage = 0x234500;
    auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kMenuProducer);
    CHECK_EQ(route.inputPage, 0x00123400ull);
    CHECK_EQ(route.descPtrAddr, 0x12340000ull);
    plan.userDataPs[12] = 0;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.userDataPs[12] = ud[12];
    plan.color0.info = 10u << 2;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.color0.info = (12u << 2) | (7u << 8);
    plan.mrtBasePage = ud[0];
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_atlas_float_reader_uses_host_target) {
    using namespace fl::gpu;
    uint32_t ud[16]{};
    ud[0] = 0x00234000;
    ud[1] = (12u << 20) | (7u << 26);
    ud[2] = (31u << 14) | 63u;
    ud[3] = 0x90e00f2e;
    ud[4] = 63u << 13;
    ud[8] = 0x892;
    ud[9] = 0xfff000;
    ud[10] = 0x05500000;
    auto plan = PlanWithPs(0x16da98f00ull, ud);
    plan.color0.info = (12u << 2) | (7u << 8);
    plan.mrtBasePage = 0x00345000;
    auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kAtlasHdr);
    CHECK_EQ(route.inputPage, 0x234000ull);
    CHECK_EQ(route.targetPage, 0x345000ull);
    CHECK_EQ(route.texWidth, 64u);
    CHECK(route.texSwapRedBlue);
    plan.color0.width = 240;
    plan.color0.height = 135;
    plan.vertexCount = 3;
    plan.primitiveType = 4;
    CHECK(CanExecuteHdrAtlasDraw(plan, true));
    CHECK(!CanExecuteHdrAtlasDraw(plan, false));
    plan.primitiveType = 0x13;
    CHECK(!CanExecuteHdrAtlasDraw(plan, true));
    plan.vertexCount = 4;
    plan.primitiveType = 6;
    CHECK(CanExecuteHdrAtlasDraw(plan, true));
    plan.userDataPs[10] = 0x05000000;
    route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kAtlasHdr);
    CHECK(route.texPointSampler);
    plan.userDataPs[10] = ud[10];
    CHECK(!RouteChainPass(plan).texPointSampler);
    plan.mrtBasePage = ud[0];
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.mrtBasePage = 0x00345000;
    plan.userDataPs[3] = (plan.userDataPs[3] & ~0xfffu) | 0xf24u;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_isolates_the_r16_display_writer_color1) {
    using namespace fl::gpu;
    const uint32_t ud[16]{};
    auto plan = PlanWithPs(kDisplayWriterPsA, ud);
    plan.primitiveType = 4;
    plan.vertexCount = 3;
    plan.mrtBasePage = 0x234000;
    plan.mrt1BasePage = 0x345000;
    plan.color0 = {.width = 1920, .height = 1080};
    plan.color1 = {.info = 0x40708, .width = 1920, .height = 1080};
    plan.colorTargetMask = 0x1f;
    ChainRoute route{.cls = ChainPassClass::kDisplayWriter, .inputPage = 0x123000};
    const auto secondary = IsolateDisplayWriterColor1(plan, route);
    CHECK(secondary.has_value());
    CHECK_EQ(secondary->mrtBasePage, plan.mrt1BasePage);
    CHECK_EQ(secondary->color0.info, plan.color1.info);
    CHECK_EQ(secondary->colorExportTarget, 1u);
    plan.colorTargetMask = 0xf;
    CHECK(!IsolateDisplayWriterColor1(plan, route));
    plan.colorTargetMask = 0x1f;
    plan.blendControl1 = 0x40000000;
    CHECK(!IsolateDisplayWriterColor1(plan, route));
    plan.blendControl1 = 0;
    route.inputPage = plan.mrt1BasePage;
    CHECK(!IsolateDisplayWriterColor1(plan, route));
}

TEST(chain_route_routes_r16_prefilter_through_the_live_target_path) {
    using namespace fl::gpu;
    const uint32_t ud[16] = {0x234000, 0x1c200000, 0x710dc77f, 0x94e00204,
        0x00efe000, 0, 0, 0, 0x892, 0xfff000, 0x05000000, 0};
    auto plan = PlanWithPs(0x16da98f00ull, ud);
    plan.mrtBasePage = 0x345000;
    plan.color0.info = 0x40708;
    const auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kAtlasHdr);
    CHECK_EQ(route.inputPage, 0x234000ull);
    CHECK_EQ(route.texDataFormat, 2u);
    CHECK(route.texPointSampler);
    plan.color0.info = 0x40730;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_menu_hdr_combine_uses_captured_resources) {
    using namespace fl::gpu;
    uint32_t ud[16] = {0x017ec300, 0x1cc00000, 0x704341df, 0x94e00f2e,
                       0x003fe000, 0, 0, 0, 0xc8ed4f40, 0x00100000,
                       6, 0x20077fac, 0xe9e08370, 0, 0x3a, 0x20077fac};
    auto plan = PlanWithPs(0x16da83100ull, ud);
    plan.color0.info = 0x40f30;
    plan.mrtBasePage = 0x017e9b00;
    auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kHdrCombine);
    CHECK_EQ(route.inputPage, 0x17ec300ull);
    CHECK_EQ(route.scalarAddr, 0xc8ed4f40ull);
    CHECK_EQ(route.scalarBytes, 96u);
    CHECK_EQ(route.descPtrAddr, 0xe9e08370ull);
    CHECK(route.texSwapRedBlue);
    plan.mrtBasePage = ud[0];
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_menu_hdr_filter_uses_captured_resources) {
    using namespace fl::gpu;
    uint32_t ud[16] = {0x017e9b00, 0x1cc00000, 0x704341df, 0x94e00f2e,
                       0x003fe000, 0, 0, 0, 0x892, 0xfff000,
                       0x05000000, 0, 0xca6d5430, 0x00100000, 6, 0x20077fac};
    auto plan = PlanWithPs(0x16da8ab00ull, ud);
    plan.color0.info = 0x40f30;
    plan.mrtBasePage = 0x017eaf00;
    auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kHdrFilter);
    CHECK_EQ(route.inputPage, 0x17e9b00ull);
    CHECK_EQ(route.scalarAddr, 0xca6d5430ull);
    CHECK_EQ(route.scalarBytes, 96u);
    CHECK(route.texPointSampler);
    plan.userDataPs[10] = 0x05500000;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.userDataPs[10] = ud[10];
    plan.mrtBasePage = ud[0];
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_ldr_combine_uses_measured_descriptor_table) {
    using namespace fl::gpu;
    // The G12-331 chain-root capture (PS16da8c000, draw=1): the entry
    // storage T#, the inline sampler, and the s12:s13 table pointer.
    uint32_t ud[16] = {0x017a1f00, 0x00c00000, 0x710dc77f, 0x94e00f2e,
                       0x00efe000, 0, 0, 0, 0x892, 0xfff000,
                       0x05000000, 0, 0xea808390, 0, 6, 0x20077fac};
    auto plan = PlanWithPs(0x16da8c000ull, ud);
    plan.color0.info = 0x40f30;
    plan.mrtBasePage = 0x017c9d00;
    auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kDisplayWriter);
    CHECK_EQ(route.inputPage, 0x17a1f00ull);
    CHECK_EQ(route.descPtrAddr, 0xea808390ull);
    CHECK(route.texSwapRedBlue);
    // The sampler signature gates the class (fail closed).
    plan.userDataPs[10] = 0x07500000;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.userDataPs[10] = ud[10];
    // Self-target sampling stays unroutable.
    plan.mrtBasePage = ud[0];
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_title_hdr_and_ldr_writers_use_distinct_targets) {
    using namespace fl::gpu;
    uint32_t fillUd[16] = {0x1000, 0x00100000, 1, 0x20077fac};
    auto fill = PlanWithPs(kLdrFillPs, fillUd);
    fill.mrtBasePage = 0x17d9c00;
    fill.color0.info = 0x40f30;
    fill.color0.width = 1920;
    fill.color0.height = 1080;
    fill.colorTargetMask = 0xf;
    const auto hdr = RouteChainPass(fill);
    CHECK(hdr.cls == ChainPassClass::kBufferFill);
    CHECK_EQ(hdr.targetPage, 0x3017d9c00ull);
    fill.color0.info = 0x8828;
    CHECK_EQ(RouteChainPass(fill).targetPage, 0x17d9c00ull);
}

TEST(chain_route_display_writer_accepts_both_boot_identities) {
    using namespace fl::gpu;
    // G12-329 draw=4 (PS16da88700): the 1799f00 entry + the 06500000
    // sampler + the e9e20170 table.
    uint32_t ud[16] = {0x01799f00, 0x00a00000, 0x710dc77f, 0x94e00f2e,
                       0x00efe000, 0, 0, 0, 0x892, 0xfff000,
                       0x06500000, 0, 0xe9e20170, 0, 7, 0x20077fac};
    auto plan = PlanWithPs(0x16da88700ull, ud);
    plan.color0.info = 0x8828;
    plan.mrtBasePage = 0x017d9c00;
    auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kDisplayWriter);
    CHECK_EQ(route.inputPage, 0x1799f00ull);
    CHECK_EQ(route.descPtrAddr, 0xe9e20170ull);
    // The G12-328 identity (PS16da91000) with its measured words.
    ud[0] = 0x01855900;
    ud[1] = 0x1c500000;
    ud[2] = 0x710dc77f;
    ud[3] = 0x94e0022c;
    ud[12] = 0;
    for (int i = 0; i < 16; ++i) plan.userDataPs[i] = ud[i];
    plan.psProgramAddress = 0x16da91000ull;
    plan.mrtBasePage = 0x017d9c00;
    // No table pointer in the 12-word capture -> the s12:s13 words
    // were zero in that capture; the route fails closed without one.
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    ud[12] = 0xe9e20170;
    for (int i = 0; i < 16; ++i) plan.userDataPs[i] = ud[i];
    route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kDisplayWriter);
    CHECK_EQ(route.inputPage, 0x1855900ull);
    plan.color0.info = 0x40f30;
    plan.color0.width = 960;
    plan.color0.height = 540;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_ldr_fill_routes_through_its_family) {
    using namespace fl::gpu;
    // The fill (16da9f400): ud0..3 name the color V# (a host staging
    // pointer in the captures).
    uint32_t fill[16] = {0xc8eb2390, 0x00100000, 9, 0x20077fac,
                         0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    auto plan = PlanWithPs(0x16da9f400ull, fill);
    plan.color0.info = 0x8828;
    plan.mrtBasePage = 0x01799f00;
    plan.colorTargetMask = 0xf;
    auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kBufferFill);
    CHECK_EQ(route.scalarAddr, 0xc8eb2390ull);
    CHECK(!route.loadPreviousColor);
    plan.colorTargetMask = 7;
    CHECK(RouteChainPass(plan).loadPreviousColor);
    plan.colorTargetMask = 0;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.colorTargetMask = 0xf;
    plan.color0.info = 0;  // Stale base and dimensions, no color attachment.
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_ldr_copy_names_entry_and_descriptor_table) {
    using namespace fl::gpu;
    // The 17c9d00 -> 1799f00 copy (G12-332 slot capture, G12-348 for
    // the table pointer): the copy samples the ud entry T# (b0) plus
    // FIVE table images (words 0..7/8..15/16..23/24..31/32..39) and
    // dereferences two V#s (words 48..51, 52..55). The route names the
    // entry page and the table pointer so the executor can walk both.
    uint32_t copy[16] = {0x017c9d00, 0x00a00000, 0x710dc77f, 0x94e00f2e,
                         0x00efe000, 0, 0, 0, 0x880, 0xfff000,
                         0x05000000, 0, 0xe9e20170, 0, 0, 0};
    auto plan = PlanWithPs(0x16da80000ull, copy);
    plan.color0.info = 0x8828;
    plan.mrtBasePage = 0x01799f00;
    auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kLdrCopy);
    CHECK_EQ(route.inputPage, 0x17c9d00ull);
    CHECK_EQ(route.descPtrAddr, 0xe9e20170ull);
    // Fail closed: no table pointer, no route (the copy cannot bind
    // its five table images without it).
    plan.userDataPs[12] = 0;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.userDataPs[12] = copy[12];
    // Self-target sampling stays unroutable.
    plan.mrtBasePage = 0x017c9d00;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_display_triangle_routes_as_composite) {
    using namespace fl::gpu;
    // G12-348: the atlas program's display-triangle instance samples
    // the LDR writer's BGRA8 output (17d9c00, fmt 10/0) - a live
    // chain target, not a BC texture. It routes through the composite
    // path so the executor binds the live target's view.
    uint32_t ud[16] = {0x017d9c00, 0x00a00000, 0x710dc77f, 0x94e00f2e,
                       0x00efe000, 0, 0, 0, 0x892, 0xfff000,
                       0x05000000, 0, 0, 0, 0, 0};
    auto plan = PlanWithPs(0x16da98f00ull, ud);
    plan.color0.info = 0x8828;
    plan.mrtBasePage = 0x0ebd700;
    const auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kComposite);
    CHECK_EQ(route.inputPage, 0x17d9c00ull);
    // The BC texture instance still routes as the atlas (the
    // measured BC words: fmt 35, 1x1, type from 84d00fac).
    const uint32_t bcUd[16] = {0x016007f1, 0x02300000, 0x00000000,
                               0x84d00fac, 0, 0, 0, 0, 0x892,
                               0xfff000, 0x05500000, 0, 0, 0, 0, 0};
    for (int i = 0; i < 16; ++i) plan.userDataPs[i] = bcUd[i];
    auto bc = RouteChainPass(plan);
    CHECK(bc.cls == ChainPassClass::kAtlas);
}

TEST(chain_route_ui_draw_covers_unknown_content_passes) {
    using namespace fl::gpu;
    // G12-349f: the engine renders several UI content passes into
    // ebd700 after the clear (the gpu-target-draw trace: ps=
    // 16dabfe00 sampling 17d9c00, 1799e9100 sampling 1797c00,
    // 16da90200 sampling cbf9d0, 16da8e400 sampling eb2000). Their
    // ud law is the composite's: ud0..7 = one T# naming a live chain
    // target, ud8..11 = the inline sampler. The generic fallthrough
    // routes them so the executor binds the target's view and draws
    // the fullscreen triangle; the rect-list passes (prim=13) and
    // anything not naming a sane T# stay unroutable (fail closed).
    uint32_t ud[16] = {0x017d9c00, 0x00a00000, 0x710dc77f, 0x94e00f2e,
                       0x00efe000, 0, 0, 0, 0x892, 0xfff000,
                       0x05000000, 0, 0, 0, 0, 0};
    auto plan = PlanWithPs(0x16dabfe00ull, ud);
    plan.color0.info = 0x8828;
    plan.mrtBasePage = 0x0ebd700;
    plan.primitiveType = 4;
    const auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kUiDraw);
    CHECK_EQ(route.inputPage, 0x17d9c00ull);
    // The live table pointer also matches the broad LDR writer signature.
    // This shader needs its dedicated UI image at binding 12.
    plan.userDataPs[12] = 0xea8381e0;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUiDraw);
    plan.psProgramAddress = kTitleDepthGatherPs;
    plan.userDataPs[0] = 0xeb2000;
    plan.userDataPs[1] = 0x1c400000;
    plan.userDataPs[3] = 0x94000924;
    plan.userDataPs[4] = 0x00ffe000;
    plan.colorTargetMask = 3;
    const auto gather = RouteChainPass(plan);
    CHECK(gather.cls == ChainPassClass::kUiDraw);
    CHECK_EQ(gather.inputPage, 0xeb2000ull);
    plan = PlanWithPs(0x16dabfe00ull, ud);
    plan.color0.info = 0x8828;
    plan.mrtBasePage = 0x0ebd700;
    plan.primitiveType = 4;
    plan.userDataPs[12] = 0;
    // A second content program routes the same way (the law is the
    // ud shape, not the program address).
    plan.psProgramAddress = 0x1799e9100ull;
    plan.userDataPs[0] = 0x01797c00;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUiDraw);
    plan.mrt1BasePage = 0x17a1f00;
    plan.color1.info = 0x8830;
    plan.colorTargetMask = 0xc37;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.colorTargetMask = 0x7;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUiDraw);
    plan.color0.info = 0;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.color0.info = 0x8828;
    // Self-target sampling stays unroutable.
    plan.mrtBasePage = 0x01797c00;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.mrtBasePage = 0x0ebd700;
    // The rect-list passes have no fullscreen-triangle expansion yet.
    plan.primitiveType = 13;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    plan.primitiveType = 4;
    // A bogus T# (undecodable) stays unroutable.
    plan.userDataPs[3] = 0;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}
TEST(chain_route_ui_rg16f_fetch_binds_the_pixel_scalar_buffer) {
    using namespace fl::gpu;
    const uint32_t ud[16] = {0xeb2000, 0x1c400000, 0x710dc77f, 0x94000924,
                             0xffe000, 0, 0, 0, 0x892, 0xfff000, 0x05000000, 0,
                             0x10000000, 0x00100000, 7, 0x20077fac};
    auto plan = PlanWithPs(0x16da96100ull, ud);
    plan.primitiveType = 4;
    plan.color0.info = 0x40714;
    plan.mrtBasePage = 0x1855900;
    const auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kUiDraw);
    CHECK_EQ(route.scalarAddr, 0x10000000ull);
    CHECK_EQ(route.scalarBytes, 48u);
    plan.userDataPs[14] = 2;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);

    plan.psProgramAddress = kTitleLinearDepthPs;
    plan.mrtBasePage = 0x1852100;
    plan.color0.info = 0x40710;
    const auto linearDepth = RouteChainPass(plan);
    CHECK(linearDepth.cls == ChainPassClass::kUiDraw);
    CHECK_EQ(linearDepth.scalarAddr, 0x10000000ull);
    CHECK_EQ(linearDepth.scalarBytes, 8u);
    plan.userDataPs[13] = 0x00040000;
    plan.userDataPs[14] = 1;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(chain_route_preserves_only_the_sampled_quad_atlas_level) {
    fl::gpu::DrawPlan plan{};
    plan.psProgramAddress = 0x16da98f00ull;
    plan.mrtBasePage = 0xf12785;
    plan.color0.width = 64;
    plan.color0.height = 64;
    fl::gpu::ChainRoute route{};
    route.cls = fl::gpu::ChainPassClass::kAtlas;
    route.texAddr = 0x1799e7700ull;
    CHECK(fl::gpu::IsUiQuadTextureWriter(plan, route));
    ++plan.mrtBasePage;
    CHECK(!fl::gpu::IsUiQuadTextureWriter(plan, route));
}

TEST(chain_route_scene_compositor_admits_the_producer_shape) {
    using namespace fl::gpu;
    // The measured live ud words (G12-528 run4, [gpu-target-draw] n=25):
    // the entry T# names the shadow-compare map, ud8..11 the inline
    // sampler, ud12:13 the descriptor table.
    const uint32_t ud[16] = {0x01846000, 0x1c400000, 0x70ffc3ff, 0x94000924,
                             0x007fe000, 0, 0, 0, 0x892, 0xfff000, 0x0a500000,
                             0, 0xea800000, 0, 0x0000000d, 0x20077fac};
    auto plan = PlanWithPs(kSceneCompositePs, ud);
    plan.primitiveType = 4;
    plan.mrtBasePage = 0x1799f00;
    plan.mrt1BasePage = 0x17a1f00;
    const auto route = RouteChainPass(plan);
    CHECK(route.cls == ChainPassClass::kSceneComposite);
    CHECK_EQ(route.inputPage, 0x1846000ull);
    CHECK_EQ(route.descPtrAddr, 0xea800000ull);
    CHECK_EQ(route.scalarBytes, 384u);
    // A self-referential entry (the pass's own target) fails closed.
    plan.userDataPs[0] = 0x01799f00;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
    // A table pointer below the mapped floor fails closed.
    plan.userDataPs[0] = 0x01846000;
    plan.userDataPs[12] = 0;
    CHECK(RouteChainPass(plan).cls == ChainPassClass::kUnknown);
}

TEST(title_world_shadow_admits_only_the_measured_depth_mesh) {
    DrawPlan plan{};
    plan.kind = fl::gpu::DrawKind::Indexed;
    plan.vsProgramAddress = 0x15c688b00ull;
    plan.psProgramAddress = 0x15c68e400ull;
    plan.primitiveType = 4;
    plan.vertexCount = 30060;
    plan.maxIndexCount = plan.vertexCount;
    plan.depthReadPage = plan.depthWritePage = 0x1846000;
    plan.depthInfo = 0xa0000003;
    plan.depthControl = 0x66;
    CHECK(fl::gpu::IsTitleWorldShadowDraw(plan));
    plan.depthReadPage = plan.depthWritePage = 0x1841f00;
    CHECK(fl::gpu::IsTitleWorldShadowDraw(plan));
    plan.depthReadPage = plan.depthWritePage = 0x1800f00;
    CHECK(fl::gpu::IsTitleWorldShadowDraw(plan));
    plan.depthReadPage = plan.depthWritePage = 0xeb2000;
    CHECK(!fl::gpu::IsTitleWorldShadowDraw(plan));
    plan.depthReadPage = plan.depthWritePage = 0x1846000;
    plan.colorTargetMask = 7;
    CHECK(!fl::gpu::IsTitleWorldShadowDraw(plan));
}
