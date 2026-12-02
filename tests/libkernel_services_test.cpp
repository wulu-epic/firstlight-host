// Tests for the boot-surface service stubs added to libkernel_services:
// sceUserServiceGetLoginUserIdList, sceSystemServiceParamGetString,
// sceSystemServiceGetDisplaySafeAreaInfo. Shapes are call-site-pinned from
// the target's own init function (see PROGRESS.md session 17): the game
// reads list[0] and compares it with GetInitialUser's id, so the single
// local user must be consistent across both.
#include <cstring>

#include "hle/libkernel_services.h"
#include "test_harness.h"

namespace {

using Fn1 = int32_t(FL_SYSV_ABI*)(int32_t*);
using Fn3 = int32_t(FL_SYSV_ABI*)(int32_t, char*, uint32_t);

TEST(user_service_login_list_reports_the_single_user) {
    uint32_t ids[6];
    for (auto& v : ids) v = 0xABABABAB;
    Fn1 fn = &fl::hle::SceUserServiceGetLoginUserIdList;
    CHECK_EQ(fn(reinterpret_cast<int32_t*>(ids)), 0);
    CHECK_EQ(ids[0], 1u);            // matches kDefaultUserId / GetInitialUser
    CHECK_EQ(ids[1], 0xFFFFFFFFu);   // empty slots use the -1 sentinel the
    CHECK_EQ(ids[2], 0xFFFFFFFFu);   // game tests for ("no user")
    CHECK_EQ(ids[3], 0xFFFFFFFFu);
    CHECK_EQ(ids[4], 0xABABABABu);   // extent: exactly 4 u32 (frame-pinned)
}

TEST(user_service_login_list_matches_initial_user) {
    int32_t initial = -1;
    CHECK_EQ(fl::hle::SceUserServiceGetInitialUser(&initial), 0);
    uint32_t ids[4] = {0, 0, 0, 0};
    fl::hle::SceUserServiceGetLoginUserIdList(reinterpret_cast<int32_t*>(ids));
    CHECK_EQ(ids[0], static_cast<uint32_t>(initial));
}

TEST(system_service_param_get_string_answers_language) {
    char buf[80];
    for (auto& c : buf) c = static_cast<char>(0xAB);
    Fn3 fn = &fl::hle::SceSystemServiceParamGetString;
    CHECK_EQ(fn(6, buf, 0x41), 0);
    CHECK(std::strcmp(buf, "en-US") == 0);  // NUL-terminated inside 0x41
    CHECK_EQ(static_cast<unsigned char>(buf[65]), 0xAB);  // extent: bufSize
}

TEST(system_service_param_get_string_unknown_id_is_einval) {
    char buf[16];
    for (auto& c : buf) c = static_cast<char>(0xAB);
    Fn3 fn = &fl::hle::SceSystemServiceParamGetString;
    CHECK_EQ(fn(4242, buf, sizeof(buf)), static_cast<int32_t>(0x80020016));
    CHECK_EQ(static_cast<unsigned char>(buf[0]), 0xAB);  // untouched
}

TEST(system_service_safe_area_reports_full_screen) {
    struct Safe {
        float ratio;
        uint32_t rest[7];
    } info;
    for (auto& v : info.rest) v = 0xABABABAB;
    using FnSafe = int32_t(FL_SYSV_ABI*)(void*);
    FnSafe fn = &fl::hle::SceSystemServiceGetDisplaySafeAreaInfo;
    CHECK_EQ(fn(&info), 0);
    CHECK(info.ratio > 0.99f && info.ratio <= 1.01f);
    CHECK_EQ(info.rest[0], 0u);  // zeroed through 16 bytes: no insets
    CHECK_EQ(info.rest[2], 0u);
    CHECK_EQ(info.rest[3], 0xABABABABu);  // extent: 16 bytes total
}

}  // namespace

TEST(user_service_get_event_delivers_one_login_then_drains) {
    // Pinned at guest 0x181c49: return 0 = event filled
    // (event[0]=type low dword, event[1]=userId high), nonzero = done.
    // The login type value 1 is the cmp-1 branch at 0x181c6c.
    fl::hle::ResetUserServiceEventForTest();
    int32_t ev[2] = {-1, -1};
    CHECK_EQ(fl::hle::SceUserServiceGetEvent(ev), 0);
    CHECK_EQ(ev[0], 1);
    CHECK_EQ(ev[1], fl::hle::kDefaultUserId);
    // Drained: every later poll answers "no event" (nonzero).
    CHECK(fl::hle::SceUserServiceGetEvent(ev) != 0);
    CHECK(fl::hle::SceUserServiceGetEvent(ev) != 0);
}

TEST(user_service_get_event_null_and_reset_seam) {
    fl::hle::ResetUserServiceEventForTest();
    CHECK(fl::hle::SceUserServiceGetEvent(nullptr) != 0);
    // The null rejection must NOT consume the one-shot login event.
    int32_t ev[2] = {0, 0};
    CHECK_EQ(fl::hle::SceUserServiceGetEvent(ev), 0);
    CHECK_EQ(ev[0], 1);
}

TEST(system_service_get_status_reports_no_pending_events) {
    // Pinned at 0x181d65: status[0] = eventNum; <= 0 skips the
    // receive loop and the boot keeps running (the > 0 branch drains
    // events and can trigger the 0x10000005 quit-event path - must
    // stay unreachable from our deterministic answer).
    int32_t status[32];
    for (auto& w : status) w = 0x5A5A5A5A;
    CHECK_EQ(fl::hle::SceSystemServiceGetStatus(status), 0);
    CHECK(status[0] <= 0);
    CHECK(fl::hle::SceSystemServiceGetStatus(nullptr) != 0);
}
