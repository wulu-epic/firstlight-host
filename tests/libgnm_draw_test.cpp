#include "hle/libgnm_draw.h"
#include "nids/nid_derive.h"

#include "test_harness.h"

using fl::hle::GnmDrawInitDefaultHardwareState350;

TEST(gnm_indexed_title_draw_preserves_the_index_address_and_packet_span) {
    fl::nids::Registry reg;
    fl::hle::InstallLibgnmDraw(&reg);
    using Fn = int32_t(FL_SYSV_ABI*)(uint32_t*, uint32_t, uint32_t,
                                     uint64_t, uint32_t, uint32_t);
    const auto draw = reinterpret_cast<Fn>(reg.Resolve(
        {"libSceGnmDriver", "libSceGnmDriver", fl::nids::NidValue("sceGnmDrawIndex")}));
    CHECK(draw != nullptr);
    uint32_t words[11]{};
    words[10] = 0xfeedface;
    CHECK_EQ(draw(words, 10, 6, 0x1799eb851ull, 0, 1), -1);
    CHECK_EQ(words[0], 0u);
    CHECK_EQ(draw(words, 10, 6, 0x1799eb850ull, 0, 1), 0);
    CHECK_EQ(words[0], 0xc0042700u);
    CHECK_EQ(words[1], 6u);
    CHECK_EQ(words[2], 0x799eb850u);
    CHECK_EQ(words[3], 1u);
    CHECK_EQ(words[4], 6u);
    CHECK_EQ(words[5], 0u);
    CHECK_EQ(words[6], 0xc0021000u);
    CHECK_EQ(words[10], 0xfeedfaceu);
}

TEST(gnm_indirect_title_draw_encodes_stage_offsets_and_stack_flags) {
    fl::nids::Registry reg;
    fl::hle::InstallLibgnmDraw(&reg);
    using Fn = int32_t(FL_SYSV_ABI*)(uint32_t*, uint32_t, uint32_t, uint32_t,
                                     uint32_t, uint32_t, uint32_t);
    const auto draw = reinterpret_cast<Fn>(reg.Resolve(
        {"libSceGnmDriver", "libSceGnmDriver", fl::nids::NidValue("sceGnmDrawIndirect")}));
    CHECK(draw != nullptr);
    uint32_t words[10]{};
    words[9] = 0xfeedface;
    CHECK_EQ(draw(words, 9, 32, 7, 2, 0, 1), -1);
    CHECK_EQ(words[0], 0u);
    CHECK_EQ(draw(words, 9, 32, 2, 2, 0, 1), 0);
    CHECK_EQ(words[0], 0xc0032401u);
    CHECK_EQ(words[1], 32u);
    CHECK_EQ(words[2], 0x4eu);
    CHECK_EQ(words[3], 0u);
    CHECK_EQ(words[4], 2u);
    CHECK_EQ(words[5], 0xc0021000u);
    CHECK_EQ(words[9], 0xfeedfaceu);
}
using fl::hle::kGnmPlaceholderStateDwords;

TEST(gnm_draw_init_default_state_returns_dword_count) {
    uint32_t buf[64] = {};
    const int64_t ret = GnmDrawInitDefaultHardwareState350(
        reinterpret_cast<int64_t>(buf), 64);
    CHECK_EQ(static_cast<int>(ret), static_cast<int>(kGnmPlaceholderStateDwords));
    // PM4 IT_NOP headers in the written region.
    CHECK_EQ(buf[0], 0xC0001000u);
    // Nothing written past the returned count.
    CHECK_EQ(buf[kGnmPlaceholderStateDwords], 0u);
}

TEST(gnm_draw_init_default_state_caps_to_capacity) {
    uint32_t buf[4] = {};
    const int64_t ret = GnmDrawInitDefaultHardwareState350(
        reinterpret_cast<int64_t>(buf), 4);
    CHECK_EQ(static_cast<int>(ret), 4);
    CHECK_EQ(buf[3], 0u);  // paired NOP payload
}

TEST(gnm_draw_init_default_state_rejects_bad_args) {
    CHECK_EQ(static_cast<int>(GnmDrawInitDefaultHardwareState350(0, 64)), 0);
    uint32_t buf[4] = {};
    CHECK_EQ(static_cast<int>(GnmDrawInitDefaultHardwareState350(
                 reinterpret_cast<int64_t>(buf), 0)),
             0);
}
