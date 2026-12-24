// TDD for the GNM state-emitter contract family (libgnm_state):
// return 0 on a filled span (the CALLER advances size*4), nonzero on
// refusal, and PM4 IT_NOP placeholder content shaped over exactly the
// requested span. Contracts pinned at the guest emit sites (each
// site's advance = sizeInDwords*4, test-eax zero = success).
#include <cstring>
#include <vector>

#include "gpu/draw_executor.h"
#include "gpu/pm4_decode.h"
#include "gpu/pm4_recorder.h"
#include "hle/libgnm_state.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

using fl::hle::GnmEmitStatePlaceholder;

TEST(gnm_state_emit_fills_span_and_returns_success) {
    std::vector<uint32_t> buf(29, 0xDEADBEEFu);
    CHECK_EQ(GnmEmitStatePlaceholder(reinterpret_cast<int64_t>(buf.data()), 29), 0u);
    for (uint32_t word : buf) {
        CHECK(word != 0xDEADBEEFu);  // every dword replaced by placeholder
    }
    CHECK_EQ(buf[0], 0xC0001000u);  // PM4 IT_NOP header
}

TEST(gnm_state_emit_span_matches_each_site) {
    // The call sites advance exactly sizeInDwords*4 bytes on a 0
    // return; the fill must cover that same span. Site values:
    // 29 (SetVs/UpdateVs/UpdatePs350), 40 (SetPs350/Embedded*),
    // 20 (SetEs), 30 (SetHs/UpdateHs), 23 (SetLs), 25 (SetCsMod),
    // 7 (DrawIndexAuto/InsertWaitFlipDone).
    const int spans[] = {7, 20, 23, 25, 29, 30, 40};
    for (int n : spans) {
        std::vector<uint32_t> buf(static_cast<size_t>(n), 0);
        CHECK_EQ(GnmEmitStatePlaceholder(reinterpret_cast<int64_t>(buf.data()), n),
                 0u);
        CHECK_EQ(static_cast<int>(buf.size()), n);  // write stays in span
    }
}

TEST(gnm_state_emit_refuses_without_advancing) {
    // Nonzero return = the caller leaves the cursor alone; null or
    // empty spans must refuse rather than fake success.
    CHECK_EQ(GnmEmitStatePlaceholder(0, 29), 1u);
    uint32_t buf[4] = {0, 0, 0, 0};
    CHECK_EQ(GnmEmitStatePlaceholder(reinterpret_cast<int64_t>(buf), 0), 1u);
    CHECK_EQ(buf[0], 0u);  // nothing written on refusal
}

TEST(gnm_graphics_shader_emitters_bind_programs_in_command_stream_order) {
    const uint32_t vs[7] = {0x1234567, 0, 0, 0, 1, 2, 3};
    const uint32_t ps[12] = {0x765432, 0, 0, 0, 4, 5, 6, 7, 8, 9, 10, 11};
    constexpr size_t kVsWords = 29;
    constexpr size_t kPsWords = 40;
    uint32_t commands[kVsWords + kPsWords + 3]{};
    CHECK_EQ(fl::hle::GnmEmitVsState(reinterpret_cast<int64_t>(commands), kVsWords,
                                    reinterpret_cast<int64_t>(vs)), 0u);
    CHECK_EQ(fl::hle::GnmEmitPsState(reinterpret_cast<int64_t>(commands + kVsWords),
                                    kPsWords, reinterpret_cast<int64_t>(ps)), 0u);
    const size_t draw = kVsWords + kPsWords;
    commands[draw] = 0xc0012d00u;
    commands[draw + 1] = 3;
    commands[draw + 2] = 2;
    fl::gpu::FrameExecutor executor;
    fl::gpu::Pm4DecodeBuffer(commands, draw + 3, executor);
    CHECK_EQ(executor.plans().size(), 1u);
    CHECK_EQ(executor.plans().front().vsProgramAddress, 0x123456700ull);
    CHECK_EQ(executor.plans().front().psProgramAddress, 0x76543200ull);
}

TEST(gnm_state_names_derive_to_pinned_nids) {
    // Registration uses these exact NIDs (import records); a name
    // silently failing to derive would leave the NID trapping.
    struct { const char* name; const char* nid11; } expect[] = {
        {"sceGnmSetVsShader", "gAhCn6UiU4Y"},
        {"sceGnmSetPsShader350", "5uFKckiJYRM"},
        {"sceGnmDrawIndexAuto", "GGsn7jMTxw4"},
        {"sceGnmInsertWaitFlipDone", "1qXLHIpROPE"},
        {"sceGnmUpdateVsShader", "V31V01UiScY"},
    };
    for (const auto& e : expect) {
        uint64_t byName = fl::nids::NidValue(e.name);
        uint64_t by11 = 0;
        CHECK(fl::nids::NidValueFrom11(e.nid11, &by11));
        CHECK_EQ(byName, by11);
    }
}

TEST(gnm_compute_shader_emitter_binds_program_resources_and_local_size) {
    const uint32_t cs[] = {0x16da100, 0, 0x2e0050, 0x18, 16, 16, 1};
    uint32_t commands[26]{};
    const auto commandAddress = reinterpret_cast<int64_t>(commands);
    const auto registerAddress = reinterpret_cast<int64_t>(cs);
    commands[25] = 0xfeedf00d;
    CHECK_EQ(fl::hle::GnmEmitCsState(commandAddress, 25, registerAddress, 0x80), 0u);
    fl::gpu::Pm4Recorder rec;
    CHECK_EQ(fl::gpu::Pm4DecodeBuffer(commands, 25, rec), 4);
    const auto& packets = rec.records();
    CHECK_EQ(packets[0].opcode, 0x76u);
    CHECK_EQ(packets[0].payload[0], 0x20cu);
    CHECK_EQ(packets[0].payload[1], cs[0]);
    CHECK_EQ(packets[1].payload[0], 0x212u);
    CHECK_EQ(packets[1].payload[1], 0x2e0090u);
    CHECK_EQ(packets[1].payload[2], cs[3]);
    CHECK_EQ(packets[2].payload[0], 0x207u);
    CHECK_EQ(packets[2].payload[1], 16u);
    CHECK_EQ(packets[2].payload[2], 16u);
    CHECK_EQ(packets[2].payload[3], 1u);
    CHECK_EQ(packets[3].opcode, 0x10u);
    CHECK_EQ(commands[25], 0xfeedf00du);
    CHECK(fl::hle::GnmEmitCsState(commandAddress, 24, registerAddress) != 0);
    CHECK(fl::hle::GnmEmitCsState(commandAddress, 25, registerAddress, 1) != 0);
    CHECK(fl::hle::GnmEmitCsState(commandAddress, 25, 0) != 0);
}

TEST(gnm_state_registration_routes_by_nid_name_not_dwords) {
    // Session 34 wiring contract: every NID-name-unambiguous shader
    // stage routes to its own typed register-state tracker feed,
    // never guessed from the ambiguous shared dword-count span
    // (session 33's E76/E77 table showed 29d/40d families MIX VS and
    // PS names, so registration must dispatch on NID NAME only).
    enum Kind { kVs, kPs, kEs, kHs, kLs, kCs, kOther, kDraw };
    struct {
        const char* name;
        Kind kind;
    } expect[] = {
        {"sceGnmSetVsShader", kVs},
        {"sceGnmUpdateVsShader", kVs},
        {"sceGnmSetEmbeddedVsShader", kVs},
        {"sceGnmSetPsShader350", kPs},
        {"sceGnmUpdatePsShader350", kPs},
        {"sceGnmSetEmbeddedPsShader", kPs},
        {"sceGnmSetEsShader", kEs},
        {"sceGnmSetHsShader", kHs},
        {"sceGnmUpdateHsShader", kHs},
        {"sceGnmSetLsShader", kLs},
        {"sceGnmSetCsShaderWithModifier", kCs},
        {"sceGnmDrawIndexAuto", kDraw},
        {"sceGnmInsertWaitFlipDone", kOther},
    };
    fl::nids::Registry reg;
    fl::hle::InstallLibgnmState(&reg);
    for (const auto& e : expect) {
        fl::nids::StubFn fn =
            reg.Resolve({"libSceGnmDriver", "libSceGnmDriver", fl::nids::NidValue(e.name)});
        CHECK(fn != nullptr);
        fl::nids::StubFn want = reinterpret_cast<fl::nids::StubFn>(
            &fl::hle::GnmEmitStatePlaceholder);
        switch (e.kind) {
        case kVs: want = reinterpret_cast<fl::nids::StubFn>(&fl::hle::GnmEmitVsState); break;
        case kPs: want = reinterpret_cast<fl::nids::StubFn>(&fl::hle::GnmEmitPsState); break;
        case kEs: want = reinterpret_cast<fl::nids::StubFn>(&fl::hle::GnmEmitEsState); break;
        case kHs: want = reinterpret_cast<fl::nids::StubFn>(&fl::hle::GnmEmitHsState); break;
        case kLs: want = reinterpret_cast<fl::nids::StubFn>(&fl::hle::GnmEmitLsState); break;
        case kCs: want = reinterpret_cast<fl::nids::StubFn>(&fl::hle::GnmEmitCsState); break;
        case kOther: want = reinterpret_cast<fl::nids::StubFn>(
            &fl::hle::GnmEmitStatePlaceholder); break;
        case kDraw: want = reinterpret_cast<fl::nids::StubFn>(
            &fl::hle::GnmDrawIndexAuto); break;
        }
        CHECK_EQ(want, fn);
    }
}

TEST(gnm_draw_index_auto_writes_the_real_pm4_packet) {
    // E-G5.3: the draw export writes DRAW_INDEX_AUTO (0x2D) with
    // {index_count, draw_initiator=2} over the 7-dword span, NOP
    // fill for the tail - the same span/advance contract, real
    // packet content so the frame executor sees the draw.
    std::vector<uint32_t> buf(7, 0xDEADBEEFu);
    CHECK_EQ(fl::hle::GnmDrawIndexAuto(reinterpret_cast<int64_t>(buf.data()),
                                       7, 4, 0),
             0u);
    CHECK_EQ(buf[0], 0xC0012D00u);  // type-3, count=1, opcode 0x2D
    CHECK_EQ(buf[1], 4u);           // index_count
    CHECK_EQ(buf[2], 2u);           // draw_initiator
    // The tail = NOP packets (0xC0001000 + pad), the walk stays clean.
    CHECK_EQ(buf[3], 0xC0001000u);
    CHECK_EQ(buf[5], 0xC0001000u);
    // The emitted span walks as ONE draw packet + 2 NOPs.
    fl::gpu::Pm4Recorder rec;
    CHECK_EQ(fl::gpu::Pm4DecodeBuffer(buf.data(), 7, rec), 3);
    CHECK_EQ(rec.records()[0].opcode, 0x2Du);
    CHECK_EQ(rec.records()[0].payload[0], 4u);
    CHECK_EQ(rec.records()[0].payload[1], 2u);
}
