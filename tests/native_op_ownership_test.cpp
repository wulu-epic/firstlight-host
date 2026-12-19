#include "native_op_ownership.h"
#include "test_harness.h"
#ifdef _WIN32
#include <windows.h>
#include "windows_thread_entry.h"
#include "base/sysv.h"

static void* FL_SYSV_ABI RecordThreadArg(void* arg) {
    *static_cast<int*>(arg) = 42;
    return nullptr;
}

TEST(windows_thread_entry_passes_argument_to_sysv_function) {
    int result = 0;
    auto* ctx = new fl::opdeliver::WindowsThreadEntry{&RecordThreadArg, &result};
    HANDLE thread = CreateThread(nullptr, 0, &fl::opdeliver::RunWindowsThreadEntry,
                                 ctx, 0, nullptr);
    CHECK(thread != nullptr);
    CHECK_EQ(WaitForSingleObject(thread, 10000), WAIT_OBJECT_0);
    CloseHandle(thread);
    CHECK_EQ(result, 42);
}
#endif

TEST(native_op_claim_is_visible_to_ownership_check) {
    fl::opdeliver::NativeOpOwnership ownership;
    CHECK(!ownership.IsOwned(0));
    CHECK(!ownership.IsOwned(0x1234));
    CHECK(ownership.TryClaim(0x1234));
    CHECK(ownership.IsOwned(0x1234));
    CHECK(!ownership.TryClaim(0x1234));
    CHECK(!ownership.IsOwned(0x5678));
    CHECK(!ownership.TryClaim(0));
}

TEST(native_op_running_phase_is_not_a_failure) {
    CHECK(!fl::opdeliver::NativeOpSettled(2, 0));
    CHECK(!fl::opdeliver::NativeOpSettled(0, 0));
    CHECK(!fl::opdeliver::NativeOpSettled(0xffffffffu, 0));
    CHECK(fl::opdeliver::NativeOpSettled(2, 0x80820005u));
    CHECK(fl::opdeliver::NativeOpSettled(7, 0));
}

TEST(native_owned_operation_does_not_force_read_block_drained) {
    fl::opdeliver::NativeOpOwnership ownership;
    CHECK(ownership.TryClaim(0x1234));
    CHECK(!fl::opdeliver::MayForceBlockDrain(ownership, 0x1234));
    CHECK(fl::opdeliver::MayForceBlockDrain(ownership, 0x5678));
}

TEST(native_op_waits_for_open_before_pumping_session) {
    CHECK(!fl::opdeliver::NativeMayPump(0));
    CHECK(!fl::opdeliver::NativeMayPump(1));
    CHECK(!fl::opdeliver::NativeMayPump(0xffffffffu));
    CHECK(fl::opdeliver::NativeMayPump(2));
}

TEST(native_lock_context_uses_session_mutex) {
    CHECK_EQ(fl::opdeliver::NativeSessionMutex(0xfbe158), 0xfbe148ull);
}

TEST(workload_stage7_waits_until_child_or_asset_exists) {
    CHECK(!fl::opdeliver::CanAdvanceWorkload(7, 0, 0, 0));
    CHECK(!fl::opdeliver::CanAdvanceWorkload(7, 1, 0, 0));
    CHECK(fl::opdeliver::CanAdvanceWorkload(7, 1, 2, 0));
    CHECK(fl::opdeliver::CanAdvanceWorkload(7, 1, 0, 3));
    CHECK(fl::opdeliver::CanAdvanceWorkload(6, 0, 0, 0));
}

TEST(native_queue_detects_existing_request_and_stops_on_cycle) {
    auto next = [](uint64_t node) { return node == 10 ? 20ull : node == 20 ? 20ull : 0ull; };
    CHECK(fl::opdeliver::NativeQueueContains(10, 20, next));
    CHECK(!fl::opdeliver::NativeQueueContains(10, 30, next));
    CHECK(!fl::opdeliver::NativeQueueContains(0, 10, next));
}

TEST(native_op_ownership_releases_finished_operation_for_reuse) {
    fl::opdeliver::NativeOpOwnership ownership;
    CHECK(ownership.TryClaim(0x1234));
    ownership.Release(0x1234);
    CHECK(!ownership.IsOwned(0x1234));
    CHECK(ownership.TryClaim(0x1234));
}

TEST(workload_initial_state_waits_for_bound_item) {
    CHECK(!fl::opdeliver::CanAdvanceUnboundWorkload(2, 0));
    CHECK(fl::opdeliver::CanAdvanceUnboundWorkload(2, 0x1234));
    CHECK(fl::opdeliver::CanAdvanceUnboundWorkload(6, 0));
}

TEST(movie_work_requires_valid_release_target_before_manual_submission) {
    CHECK(!fl::opdeliver::HasValidMovieRelease(0, 0));
    CHECK(!fl::opdeliver::HasValidMovieRelease(0x100000, 0));
    CHECK(fl::opdeliver::HasValidMovieRelease(0x100000, 0x200000));
}
