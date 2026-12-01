// libSceNetCtl stub contract tests - pinned from the eboot call sites
// (guest 0x6cf9a8 / 0x6cf9d4; PROGRESS.md E53c/E54).
#include "hle/libnetctl.h"

#include "hle/kernel_errors.h"
#include "test_harness.h"

namespace fl::tests {
namespace {

TEST(netctl_get_state_writes_ipo_obtained_and_returns_zero) {
    hle::ResetNetctlState();
    int state = -1;
    const int64_t rc = hle::NetctlGetState(reinterpret_cast<int64_t>(&state));
    CHECK_EQ(rc, 0);
    CHECK_EQ(state, 3);  // IPObtained - the engine compares to 3 at 0x6cf9b5
}

TEST(netctl_get_state_rejects_null_pointer) {
    hle::ResetNetctlState();
    CHECK_EQ(hle::NetctlGetState(0), static_cast<int64_t>(hle::kErrorEinval));
}

TEST(netctl_register_callback_assigns_ids_and_records) {
    hle::ResetNetctlState();
    int id1 = -1, id2 = -1;
    CHECK_EQ(hle::NetctlRegisterCallback(0x1000, 0x2000,
                                         reinterpret_cast<int64_t>(&id1)),
             0);
    CHECK_EQ(hle::NetctlRegisterCallback(0x1001, 0x2001,
                                         reinterpret_cast<int64_t>(&id2)),
             0);
    CHECK_EQ(id1, 1);
    CHECK_EQ(id2, 2);
    const hle::NetctlState& st = hle::NetctlStateInstance();
    CHECK_EQ(st.callbacks.size(), 2u);
    CHECK_EQ(st.callbacks[0].handler, 0x1000u);
    CHECK_EQ(st.callbacks[0].arg, 0x2000u);
    CHECK_EQ(st.callbacks[1].id, 2);
}

TEST(netctl_register_callback_rejects_null_id_pointer) {
    hle::ResetNetctlState();
    CHECK_EQ(hle::NetctlRegisterCallback(0x1000, 0x2000, 0),
             static_cast<int64_t>(hle::kErrorEinval));
}

}  // namespace
}  // namespace fl::tests
