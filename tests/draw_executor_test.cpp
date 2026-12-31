// G5 slice 2: the frame executor's state model. The fixtures encode
// the live-measured register laws (E127: the PM4 opcode law is the
// AMD/shadPS4 map - IT_SET_SH_REG = 0x76, IT_SET_CONTEXT_REG = 0x69,
// SH rel = abs-0x2C00, CTX rel = abs-0xA000) with synthetic values -
// no game data.
#include "gpu/draw_executor.h"
#include "gpu/compute_dispatch.h"
#include "gpu/pm4_decode.h"
#include "gpu/pm4_recorder.h"
#include "gpu/title_stencil.h"

#include <string_view>
#include <vector>

#include "test_harness.h"

using fl::gpu::DrawKind;
using fl::gpu::DrawPlan;
using fl::gpu::FrameExecutor;

TEST(draw_executor_admits_the_direct_ui_glyph_quad_family) {
    DrawPlan plan{};
    plan.primitiveType = 0x13;
    plan.vsProgramAddress = 0x16da8f400ull;
    plan.psProgramAddress = fl::gpu::kUiGlyphPs;
    plan.mrtBasePage = 0xebd700;
    plan.color0.info = 0x8828;
    plan.vertexCount = 28;
    CHECK(fl::gpu::IsUiGlyphDraw(plan));
    plan.vertexCount = 27;
    CHECK(!fl::gpu::IsUiGlyphDraw(plan));
    plan.vertexCount = 28;
    plan.kind = DrawKind::Indirect;
    CHECK(!fl::gpu::IsUiGlyphDraw(plan));
}
using fl::gpu::IsTitleChainPass;
using fl::gpu::IsTitleProducerPass;
using fl::gpu::Pm4DecodeBuffer;
using fl::gpu::Pm4OpcodeName;
using fl::gpu::Pm4Recorder;

namespace {

uint32_t Type3Header(uint32_t count, uint32_t opcode) {
    return 0xC0000000u | (count << 16) | (opcode << 8);
}

// SET_SH_REG burst (op 0x76): {relBase, values...} (count = #values).
void SetSh(std::vector<uint32_t>& cb, uint32_t relBase,
           std::vector<uint32_t> values) {
    cb.push_back(Type3Header(static_cast<uint32_t>(values.size()), 0x76));
    cb.push_back(relBase);
    for (uint32_t v : values) cb.push_back(v);
}

// SET_CONTEXT_REG burst (op 0x69): {relBase, values...}.
void SetContext(std::vector<uint32_t>& cb, uint32_t relBase,
                std::vector<uint32_t> values) {
    cb.push_back(Type3Header(static_cast<uint32_t>(values.size()), 0x69));
    cb.push_back(relBase);
    for (uint32_t v : values) cb.push_back(v);
}

void DrawIndexAuto(std::vector<uint32_t>& cb, uint32_t indexCount) {
    // E-G5.3: {index_count, draw_initiator=2}.
    cb.push_back(Type3Header(1, 0x2D));
    cb.push_back(indexCount);
    cb.push_back(2);
}

void Run(const std::vector<uint32_t>& cb, FrameExecutor& exec,
         Pm4Recorder& rec) {
    Pm4DecodeBuffer(cb.data(), cb.size(), rec);
    for (const auto& r : rec.records()) {
        fl::gpu::Pm4Packet p{};
        p.header = r.header;
        p.opcode = r.opcode;
        p.type = r.type;
        p.dwords = r.payload.data();
        p.count = static_cast<uint32_t>(r.payload.size());
        exec.Packet(p);
    }
}

}  // namespace

TEST(draw_executor_snapshots_pixel_input_linkage_per_draw) {
    std::vector<uint32_t> cb;
    SetContext(cb, 0x191, {2, 0, 4, 0x401});
    DrawIndexAuto(cb, 4);
    SetContext(cb, 0x194, {0x402});
    SetContext(cb, 0x197, {6, 7});
    DrawIndexAuto(cb, 4);
    Pm4Recorder recorder;
    FrameExecutor executor;
    Run(cb, executor, recorder);
    CHECK_EQ(executor.plans().size(), 2u);
    CHECK_EQ(executor.plans()[0].psInputControlMask, 0xfu);
    CHECK_EQ(executor.plans()[0].psInputControl[0], 2u);
    CHECK_EQ(executor.plans()[0].psInputControl[1], 0u);
    CHECK_EQ(executor.plans()[0].psInputControl[3], 0x401u);
    CHECK_EQ(executor.plans()[1].psInputControl[3], 0x402u);
    CHECK_EQ(executor.plans()[1].psInputControlMask, 0xcfu);
    CHECK_EQ(executor.plans()[1].psInputControl[6], 6u);
    CHECK_EQ(executor.plans()[1].psInputControl[7], 7u);
}

TEST(compute_dispatch_snapshots_partial_register_writes_in_packet_order) {
    std::vector<uint32_t> cb;
    SetSh(cb, 0x48, {0x12345});  // graphics program must not bind compute
    SetSh(cb, 0x20c, {0x23456, 1});
    SetSh(cb, 0x207, {64, 1, 1});
    SetSh(cb, 0x212, {0x123, 0x456});
    SetSh(cb, 0x248, {0x876000, 0x00100000, 1, 0x18027204});
    cb.insert(cb.end(), {Type3Header(3, 0x15), 11, 1, 1, 1});
    SetSh(cb, 0x248, {0x987000});
    cb.insert(cb.end(), {Type3Header(3, 0x15), 3, 2, 1, 3});
    Pm4Recorder rec;
    Pm4DecodeBuffer(cb.data(), cb.size(), rec);
    fl::gpu::ComputeRegisterState state;
    std::vector<fl::gpu::ComputeDispatchPlan> plans;
    for (const auto& p : rec.records()) {
        const auto plan = state.Packet({p.header, p.opcode, p.type, p.payload.data(),
                                        static_cast<uint32_t>(p.payload.size())});
        if (plan) plans.push_back(*plan);
    }
    CHECK_EQ(plans.size(), 2u);
    CHECK_EQ(plans[0].programAddress, 0x10002345600ull);
    CHECK_EQ(plans[0].localSize[0], 64u);
    CHECK_EQ(plans[0].resources[1], 0x456u);
    CHECK_EQ(plans[0].groups[0], 11u);
    CHECK_EQ(plans[0].userData[8], 0x876000u);
    CHECK_EQ(plans[1].groups[1], 2u);
    CHECK_EQ(plans[1].userData[8], 0x987000u);
    CHECK_EQ(plans[1].userData[9], 0x00100000u);
    CHECK_EQ(plans[1].initiator, 3u);
}

TEST(title_skin_dispatch_requires_native_program_and_workgroup_shape) {
    fl::gpu::ComputeDispatchPlan plan{};
    plan.programAddress = 0x16dabb300;
    plan.groups = {193, 1, 1};
    plan.localSize = {64, 1, 1};
    plan.initiator = 1;
    CHECK_TRUE(fl::gpu::IsTitleSkinDispatch(plan));
    plan.programAddress = 0x16da8a800;
    plan.groups[0] = 1;
    CHECK_TRUE(fl::gpu::IsTitleSkinDispatch(plan));
    plan.programAddress = 0x16da8fc00;
    CHECK_TRUE(!fl::gpu::IsTitleSkinDispatch(plan));
    plan.programAddress = 0x16da8a800;
    plan.groups[0] = 0;
    CHECK_TRUE(!fl::gpu::IsTitleSkinDispatch(plan));
    plan.groups = {1, 1, 2};
    CHECK_TRUE(!fl::gpu::IsTitleSkinDispatch(plan));
    plan.groups = {1, 1, 1};
    plan.localSize[0] = 32;
    CHECK_TRUE(!fl::gpu::IsTitleSkinDispatch(plan));
}

TEST(draw_executor_user_data_lands_in_the_stage_slots) {
    // E127 law: PS user data = SH rel 0x0C..0x13 (ud_PS_0..7; 0..3 =
    // the T#, 4..7 = the S#), VS user data = SH rel 0x4C..0x53. The
    // SET_SH opcode = 0x76 (AMD PM4 / shadPS4 enum).
    std::vector<uint32_t> cb;
    SetSh(cb, 0x0C, {0x01799e77u, 0x001d0c41u});
    SetSh(cb, 0x10, {0xa0000003u, 0x20000001u, 0x00eb2000u, 0x00ebb000u});
    SetSh(cb, 0x4C, {0xc8e9a190u});
    SetSh(cb, 0x53, {0x87654321u});
    Pm4Recorder rec;
    FrameExecutor exec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.state().userDataPs[0], 0x01799e77u);
    CHECK_EQ(exec.state().userDataPs[1], 0x001d0c41u);
    CHECK_EQ(exec.state().userDataPs[4], 0xa0000003u);
    CHECK_EQ(exec.state().userDataPs[7], 0x00ebb000u);
    CHECK_EQ(exec.state().userDataVs[0], 0xc8e9a190u);
    CHECK_EQ(exec.state().userDataVs[7], 0x87654321u);
    CHECK_TRUE(exec.plans().empty());
}

TEST(draw_executor_draw_snapshots_the_state) {
    // State, then a draw, then MORE state, then another draw: each
    // plan must hold the state AT ITS draw (no cross-talk).
    std::vector<uint32_t> cb;
    SetSh(cb, 0x0C, {0x00d10000});        // ud_PS_0 = the T# base (page)
    SetContext(cb, 0x318, {0x00ebd700});  // CB_COLOR0_BASE (the MRT)
    DrawIndexAuto(cb, 4);
    SetSh(cb, 0x0C, {0x00d14000});        // the frame-2 T# base
    DrawIndexAuto(cb, 3);
    Pm4Recorder rec;
    FrameExecutor exec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), static_cast<size_t>(2));
    const DrawPlan& d0 = exec.plans()[0];
    CHECK_EQ(d0.vertexCount, 4u);
    CHECK_EQ(d0.drawInitiator, 2u);
    CHECK_EQ(d0.sampledSurfacePage, 0x00d10000u);
    CHECK_EQ(d0.mrtBasePage, 0x00ebd700u);
    CHECK_EQ(d0.userDataPs[0], 0x00d10000u);
    const DrawPlan& d1 = exec.plans()[1];
    CHECK_EQ(d1.vertexCount, 3u);
    CHECK_EQ(d1.sampledSurfacePage, 0x00d14000u);
    CHECK_EQ(d1.mrtBasePage, 0x00ebd700u);
}

TEST(draw_executor_snapshots_stencil_state_per_draw) {
    std::vector<uint32_t> cb;
    SetContext(cb, 0x12, {0x2500, 0x2600, 0x2500, 0x2600});
    SetContext(cb, 0x10b, {0x40, 0x33bfff00});
    DrawIndexAuto(cb, 3);
    SetContext(cb, 0x10b, {0, 0x901});
    DrawIndexAuto(cb, 3);
    Pm4Recorder recorder;
    FrameExecutor executor;
    Run(cb, executor, recorder);
    CHECK_EQ(executor.plans().size(), 2u);
    CHECK_EQ(executor.plans()[0].stencilReadPage, 0x2600u);
    CHECK_EQ(executor.plans()[0].stencilWritePage, 0x2600u);
    CHECK_EQ(executor.plans()[0].stencilControl, 0x40u);
    CHECK_EQ(executor.plans()[0].stencilReferenceMask, 0x33bfff00u);
    CHECK_EQ(executor.plans()[1].stencilControl, 0u);
    CHECK_EQ(executor.plans()[1].stencilReferenceMask, 0x901u);
}

TEST(title_stencil_replacement_uses_the_operation_value_and_write_mask) {
    DrawPlan plan;
    plan.stencilReadPage = plan.stencilWritePage = fl::gpu::kTitleStencilPage;
    plan.depthControl = 0x767;
    plan.stencilControl = 0x40;
    plan.stencilReferenceMask = 0x73bfff01;
    const auto replacement = fl::gpu::TitleGBufferStencilReplacement(plan);
    CHECK_TRUE(replacement.has_value());
    CHECK_EQ(*replacement, uint8_t{0x33});
    plan.stencilReferenceMask = 0x0808ff00;
    CHECK_TRUE(!fl::gpu::TitleGBufferStencilReplacement(plan));
    plan.stencilReferenceMask = 0x33bfff00;
    plan.stencilControl = 0x30;
    CHECK_TRUE(!fl::gpu::TitleGBufferStencilReplacement(plan));
}

TEST(draw_executor_set_context_op_writes_ctx_state_only) {
    // The op-0x69 burst is a CONTEXT write: rel 0x318 = CB_COLOR0_BASE.
    // It must NOT land in any user-data slot (rel 0x0C/0x4C of the SH
    // family is a different register file).
    std::vector<uint32_t> cb;
    SetContext(cb, 0x0C, {0xdeadbeefu});
    SetContext(cb, 0x318, {0x00ebd700u});
    Pm4Recorder rec;
    FrameExecutor exec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.state().mrtBasePage, 0x00ebd700u);
    CHECK_EQ(exec.state().userDataPs[0], 0u);
    CHECK_EQ(exec.state().userDataVs[0], 0u);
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

TEST(draw_executor_captures_indexed_and_indirect_draws_in_packet_order) {
    std::vector<uint32_t> cb;
    SetSh(cb, 0x48, {0x12345678, 1});
    SetSh(cb, 0x08, {0x01234567, 0});
    SetContext(cb, 0x318, {0x900});
    cb.insert(cb.end(), {Type3Header(4, 0x27), 8, 0x02345678, 2, 6, 0});
    cb.insert(cb.end(), {Type3Header(2, 0x11), 1, 0x02345900, 2});
    SetSh(cb, 0x08, {0x11111111});
    cb.insert(cb.end(), {Type3Header(3, 0x24), 32, 0x4e, 0x4f, 2});
    Pm4Recorder rec;
    FrameExecutor exec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), 2u);
    const auto& indexed = exec.plans()[0];
    CHECK(indexed.kind == fl::gpu::DrawKind::Indexed);
    CHECK_EQ(indexed.vsProgramAddress, 0x11234567800ull);
    CHECK_EQ(indexed.psProgramAddress, 0x123456700ull);
    CHECK_EQ(indexed.mrtBasePage, 0x900u);
    CHECK_EQ(indexed.indexAddress, 0x202345678ull);
    CHECK_EQ(indexed.vertexCount, 6u);
    const auto& indirect = exec.plans()[1];
    CHECK(indirect.kind == fl::gpu::DrawKind::Indirect);
    CHECK_EQ(indirect.psProgramAddress, 0x1111111100ull);
    CHECK_EQ(indirect.indirectArgumentsAddress, 0x202345920ull);
    CHECK_EQ(indirect.indirectBaseVertexSgpr, 0x4eu);
    CHECK_EQ(indirect.indirectStartInstanceSgpr, 0x4fu);
}

TEST(draw_executor_ignores_draw_packets_with_short_bodies) {
    std::vector<uint32_t> cb{
        Type3Header(0, 0x2d), 4,
        Type3Header(3, 0x27), 4, 0, 0, 4,
        Type3Header(2, 0x24), 0, 0, 0,
    };
    Pm4Recorder rec;
    FrameExecutor exec;
    Run(cb, exec, rec);
    CHECK_TRUE(exec.plans().empty());
}

TEST(draw_executor_reset_clears_everything) {
    std::vector<uint32_t> cb;
    SetSh(cb, 0x0C, {0x42});
    DrawIndexAuto(cb, 4);
    Pm4Recorder rec;
    FrameExecutor exec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), static_cast<size_t>(1));
    exec.Reset();
    CHECK_TRUE(exec.plans().empty());
    CHECK_EQ(exec.state().userDataPs[0], 0u);
}

TEST(draw_executor_snapshots_color_buffer_format_and_layout) {
    std::vector<uint32_t> cb;
    SetContext(cb, 0x318, {0x34500, 0x120, 0x3500, 0, 0x8828, 0x1ce});
    DrawIndexAuto(cb, 3);
    SetContext(cb, 0x31c, {0x8028});
    DrawIndexAuto(cb, 6);
    FrameExecutor exec;
    Pm4Recorder rec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), 2u);
    const auto& first = exec.plans()[0].color0;
    CHECK_EQ(first.pitch, 0x120u);
    CHECK_EQ(first.slice, 0x3500u);
    CHECK_EQ(first.info, 0x8828u);
    CHECK_EQ(first.attrib, 0x1ceu);
    CHECK_EQ(exec.plans()[1].color0.info, 0x8028u);
    CHECK_EQ(exec.plans()[1].color0.pitch, first.pitch);
}

TEST(draw_executor_captures_color_extent_only_after_target_setup) {
    std::vector<uint32_t> cb;
    SetContext(cb, 0x318, {0x34500, 0x120, 0x3500, 0, 0x8828,
                           0x1ce, 0, 0, 0, 0, 0});
    cb.insert(cb.end(), {0xc0001000, (1080u << 16) | 1920u});
    DrawIndexAuto(cb, 3);
    SetContext(cb, 0x318, {0x35000});
    cb.insert(cb.end(), {0xc0001000, (100u << 16) | 100u});
    DrawIndexAuto(cb, 3);
    FrameExecutor exec;
    Pm4Recorder rec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), 2u);
    CHECK_EQ(exec.plans()[0].color0.width, 1920u);
    CHECK_EQ(exec.plans()[0].color0.height, 1080u);
    CHECK_EQ(exec.plans()[1].color0.width, 0u);
    CHECK_EQ(exec.plans()[1].color0.height, 0u);
}

TEST(draw_executor_snapshots_the_secondary_color_target) {
    std::vector<uint32_t> cb;
    SetContext(cb, 0x08e, {0x1f});
    SetContext(cb, 0x318, {0x34500, 0x120, 0x3500, 0, 0x8828,
                          0x1ce, 0, 0, 0, 0, 0});
    cb.insert(cb.end(), {0xc0001000, (1080u << 16) | 1920u});
    SetContext(cb, 0x327, {0x45600, 0x121, 0x3600, 0, 0x40708,
                          0x1ce, 0, 0, 0, 0, 0, 0, 0, 0});
    cb.insert(cb.end(), {0xc0001000, (1080u << 16) | 1920u});
    DrawIndexAuto(cb, 3);
    SetContext(cb, 0x327, {0});
    SetContext(cb, 0x08e, {0xf});
    DrawIndexAuto(cb, 3);
    FrameExecutor exec;
    Pm4Recorder rec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), 2u);
    const auto& first = exec.plans()[0];
    CHECK_EQ(first.mrtBasePage, 0x34500u);
    CHECK_EQ(first.color0.width, 1920u);
    CHECK_EQ(first.mrt1BasePage, 0x45600u);
    CHECK_EQ(first.color1.width, 1920u);
    CHECK_EQ(first.color1.height, 1080u);
    CHECK_EQ(first.color1.info, 0x40708u);
    CHECK_EQ(first.colorTargetMask, 0x1fu);
    const auto& second = exec.plans()[1];
    CHECK_EQ(second.mrt1BasePage, 0u);
    CHECK_EQ(second.color1.width, 0u);
    CHECK_EQ(second.colorTargetMask, 0xfu);
}

TEST(draw_executor_snapshots_scene_color2_through_color5) {
    std::vector<uint32_t> cb;
    SetContext(cb, 0x336, {0x12300});
    SetContext(cb, 0x345, {0x23400});
    SetContext(cb, 0x349, {0x8828});
    SetContext(cb, 0x1e3, {0x40000504});
    SetContext(cb, 0x354, {0x34500});
    SetContext(cb, 0x363, {0x45600});
    SetContext(cb, 0x367, {0x40f30});
    SetContext(cb, 0x1e5, {0x40000101});
    DrawIndexAuto(cb, 3);
    SetContext(cb, 0x345, {0});
    SetContext(cb, 0x363, {0});
    DrawIndexAuto(cb, 3);
    FrameExecutor exec;
    Pm4Recorder rec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), 2u);
    CHECK_EQ(exec.plans()[0].sceneColorPages[0], 0x12300u);
    CHECK_EQ(exec.plans()[0].sceneColorPages[1], 0x23400u);
    CHECK_EQ(exec.plans()[0].sceneColorPages[2], 0x34500u);
    CHECK_EQ(exec.plans()[0].color5BasePage, 0x45600u);
    CHECK_EQ(exec.plans()[0].color5Info, 0x40f30u);
    CHECK_EQ(exec.plans()[0].blendControl5, 0x40000101u);
    CHECK_EQ(exec.plans()[0].color3Info, 0x8828u);
    CHECK_EQ(exec.plans()[0].blendControl3, 0x40000504u);
    CHECK_EQ(exec.plans()[1].sceneColorPages[1], 0u);
    CHECK_EQ(exec.plans()[1].sceneColorPages[2], 0x34500u);
    CHECK_EQ(exec.plans()[1].color5BasePage, 0u);
}

TEST(draw_executor_snapshots_guest_raster_facing_and_clip_control) {
    std::vector<uint32_t> cb;
    SetContext(cb, 0x204, {0x1080000, 0x242});
    DrawIndexAuto(cb, 3);
    SetContext(cb, 0x205, {0x1});
    DrawIndexAuto(cb, 3);
    FrameExecutor exec;
    Pm4Recorder rec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), 2u);
    CHECK_EQ(exec.plans()[0].clipControl, 0x1080000u);
    CHECK_EQ(exec.plans()[0].rasterModeControl, 0x242u);
    CHECK_EQ(exec.plans()[1].clipControl, 0x1080000u);
    CHECK_EQ(exec.plans()[1].rasterModeControl, 0x1u);
}

TEST(draw_executor_preserves_draw_topology_and_blend_across_rebinds) {
    std::vector<uint32_t> cb{Type3Header(2, 0x79), 0x241, 0, 4};
    SetContext(cb, 0x1e0, {0x40000504});
    DrawIndexAuto(cb, 24);
    cb.insert(cb.end(), {Type3Header(1, 0x79), 0x242, 6});
    SetContext(cb, 0x1e0, {0});
    DrawIndexAuto(cb, 4);
    FrameExecutor exec;
    Pm4Recorder rec;
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), 2u);
    CHECK_EQ(exec.plans()[0].primitiveType, 4u);
    CHECK_EQ(exec.plans()[0].blendControl, 0x40000504u);
    CHECK_EQ(exec.plans()[1].primitiveType, 6u);
    CHECK_EQ(exec.plans()[1].blendControl, 0u);
}

TEST(title_chain_pass_predicate_accepts_fullscreen_fan_passes) {
    DrawPlan ok{};
    ok.kind = DrawKind::Auto;
    ok.vertexCount = 3;
    ok.color0.width = 1920;
    ok.color0.height = 1080;
    ok.vsProgramAddress = 0x16da9f900;
    ok.psProgramAddress = 0x16da9f400;
    CHECK(IsTitleChainPass(ok));
    ok.vertexCount = 4;
    CHECK(IsTitleChainPass(ok));
}

TEST(title_producer_pass_predicate_accepts_triangle_list_passes) {
    // The upstream producer passes (G12-104): triangle-list draws at
    // sub-display extents (960x540 / 480x270) with both programs set.
    DrawPlan ok{};
    ok.kind = DrawKind::Auto;
    ok.vertexCount = 3;
    ok.primitiveType = 4;
    ok.color0.width = 960;
    ok.color0.height = 540;
    ok.vsProgramAddress = 0x16da9a500;
    ok.psProgramAddress = 0x16da8c900;
    CHECK(IsTitleProducerPass(ok));
    ok.color0.width = 480;
    ok.color0.height = 270;
    CHECK(IsTitleProducerPass(ok));
    CHECK(!IsTitleChainPass(ok));  // not display-sized
}

TEST(title_producer_pass_predicate_rejects_other_shapes) {
    DrawPlan bad{};
    bad.kind = DrawKind::Auto;
    bad.vertexCount = 3;
    bad.primitiveType = 4;
    bad.color0.width = 960;
    bad.color0.height = 540;
    bad.vsProgramAddress = 0x16da9a500;
    bad.psProgramAddress = 0x16da8c900;
    DrawPlan strip = bad;
    strip.primitiveType = 6;
    CHECK(!IsTitleProducerPass(strip));
    DrawPlan oversized = bad;
    oversized.color0.width = 4096;
    CHECK(!IsTitleProducerPass(oversized));
    DrawPlan noprog = bad;
    noprog.psProgramAddress = 0;
    CHECK(!IsTitleProducerPass(noprog));
    DrawPlan quad = bad;
    quad.vertexCount = 4;
    CHECK(!IsTitleProducerPass(quad));
}

TEST(title_atlas_pass_predicate_accepts_strip_quads) {
    DrawPlan ok{};
    ok.kind = DrawKind::Auto;
    ok.vertexCount = 4;
    ok.primitiveType = 6;  // triangle strip
    ok.color0.width = 64;
    ok.color0.height = 64;
    ok.vsProgramAddress = 0x16da9e300;
    ok.psProgramAddress = 0x16da98f00;
    CHECK(IsTitleAtlasPass(ok));
    CHECK(!IsTitleChainPass(ok));  // not a fullscreen pass
}

TEST(title_atlas_pass_predicate_rejects_other_shapes) {
    DrawPlan bad{};
    bad.kind = DrawKind::Auto;
    bad.vertexCount = 4;
    bad.primitiveType = 6;
    bad.color0.width = 64;
    bad.color0.height = 64;
    bad.vsProgramAddress = 0x16da9e300;
    bad.psProgramAddress = 0x16da98f00;
    DrawPlan list = bad;
    list.primitiveType = 4;  // the atlas draws are strips
    CHECK(!IsTitleAtlasPass(list));
    DrawPlan oversized = bad;
    oversized.color0.width = 4096;
    CHECK(!IsTitleAtlasPass(oversized));
    DrawPlan noprog = bad;
    noprog.psProgramAddress = 0;
    CHECK(!IsTitleAtlasPass(noprog));
}

TEST(title_chain_pass_predicate_rejects_non_display_passes) {
    DrawPlan small = {};
    small.kind = DrawKind::Auto;
    small.vertexCount = 4;
    small.color0.width = 16;
    small.color0.height = 16;
    small.vsProgramAddress = 0xc8e9fc10;
    small.psProgramAddress = 0x1621ba5;
    CHECK(!IsTitleChainPass(small));
    small.color0.width = 1920;
    small.color0.height = 1080;
    small.vertexCount = 0;
    CHECK(!IsTitleChainPass(small));
    small.vertexCount = 3;
    small.vsProgramAddress = 0;
    CHECK(!IsTitleChainPass(small));
    small.vsProgramAddress = 0xc8e9fc10;
    small.kind = DrawKind::Indexed;
    CHECK(!IsTitleChainPass(small));
}

// G12-200: the program's rsrc1 lands beside its address in the SH
// burst (rel 0x0A = SPI_SHADER_PGM_RSRC1_PS, rel 0x4A = _VS). The
// VGPR allocation the translator's fail-closed pin needs lives there
// (G12-189: VGPRS = bits[5:0], (v+1)*4 lanes).
TEST(draw_executor_captures_shader_rsrc1_registers) {
    FrameExecutor exec;
    Pm4Recorder rec;
    std::vector<uint32_t> cb;
    SetSh(cb, 0x08, {0x00000000u, 0x00000016u, 0x002c0088u});
    SetSh(cb, 0x48, {0x00000000u, 0x00000012u, 0x002c0090u});
    DrawIndexAuto(cb, 3);
    Run(cb, exec, rec);
    CHECK_EQ(exec.plans().size(), 1u);
    CHECK_EQ(exec.plans()[0].psRsrc1, 0x002c0088u);
    CHECK_EQ(exec.plans()[0].vsRsrc1, 0x002c0090u);
}

// G12-201: WRITE_DATA (0x37) is the game's texture-upload path - the
// UI atlas pages read all-zero before this executed. The packet's
// data dwords land in guest memory at the packet address.
TEST(draw_executor_write_data_lands_bytes_in_guest_memory) {
    static uint32_t backing[16] = {};
    std::memset(backing, 0, sizeof backing);
    FrameExecutor exec;
    Pm4Recorder rec;
    std::vector<uint32_t> cb;
    const uint64_t dst = reinterpret_cast<uint64_t>(backing);
    const uint32_t control = 0x00020000u;  // dst select bits [17:16] = 2
    cb.push_back(Type3Header(5, 0x37));  // 6 words follow - 1
    cb.push_back(control);
    cb.push_back(static_cast<uint32_t>(dst));
    cb.push_back(static_cast<uint32_t>(dst >> 32));
    cb.push_back(0x11111111u);
    cb.push_back(0x22222222u);
    cb.push_back(0x33333333u);
    Run(cb, exec, rec);
    CHECK_EQ(rec.records().size(), 1u);
    CHECK_EQ(rec.records()[0].opcode, 0x37u);
    CHECK_EQ(rec.records()[0].payload.size(), 6u);
    CHECK_EQ(backing[0], 0x11111111u);
    CHECK_EQ(backing[1], 0x22222222u);
    CHECK_EQ(backing[2], 0x33333333u);
    CHECK_EQ(backing[3], 0u);
}
