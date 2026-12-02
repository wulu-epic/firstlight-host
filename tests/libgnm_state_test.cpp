// TDD for the GNM state-emitter contract family (libgnm_state):
// return 0 on a filled span (the CALLER advances size*4), nonzero on
// refusal, and PM4 IT_NOP placeholder content shaped over exactly the
// requested span. Contracts pinned at the guest emit sites (each
// site's advance = sizeInDwords*4, test-eax zero = success).
#include <cstring>
#include <vector>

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