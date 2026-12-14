// Tests for hle/libkernel_time.h — host-side behavior + registration
// against the pinned worklist keys (synthetic/host calls only; the NID
// values are hashes from docs/worklists/CUSA00575-v1.04.json, which the
// project tracks as identifiers, not game data — Hard Rule 1).
#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>
#include <thread>

#include "hle/kernel_errors.h"
#include "hle/fios2_completion.h"
#include "hle/libkernel_time.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {

// Derivation <-> worklist cross-check: these values pin the exact import
// keys the loader must resolve (docs/worklists/CUSA00575-v1.04.json).
TEST(libkernel_time_nid_keys_match_worklist) {
    CHECK_EQ(fl::nids::NidValue("sceKernelUsleep"), 0xc78a73152dd737d6ull);
    CHECK_EQ(fl::nids::NidValue("sceKernelGettimeofday"), 0xad3650a371a4377aull);
    CHECK_EQ(fl::nids::NidValue("sceKernelGetTscFrequency"), 0x6e4ded7fded23dd6ull);
    CHECK_EQ(fl::nids::NidValue("sceKernelIsNeoMode"), 0x627050512b5cc95aull);
}

TEST(libkernel_usleep_sleeps) {
    const auto t0 = std::chrono::steady_clock::now();
    CHECK_EQ(fl::hle::sceKernelUsleep(2000), 0);
    const auto elapsed = std::chrono::steady_clock::now() - t0;
    CHECK(elapsed >= std::chrono::microseconds(1500));  // scheduling slack
}

TEST(libkernel_gettimeofday_fills_fields) {
    fl::hle::SceKernelTimeval tv{0, 0};
    CHECK_EQ(fl::hle::sceKernelGettimeofday(&tv), 0);
    CHECK(tv.tvUsec >= 0 && tv.tvUsec < 1000000);
    const auto now = static_cast<int64_t>(std::time(nullptr));
    CHECK(tv.tvSec >= now - 5 && tv.tvSec <= now + 5);
}

TEST(libkernel_gettimeofday_rejects_null) {
    CHECK_EQ(fl::hle::sceKernelGettimeofday(nullptr), fl::hle::kErrorEinval);
}

TEST(libkernel_tsc_frequency_nonzero_and_stable) {
    const uint64_t f = fl::hle::sceKernelGetTscFrequency();
    CHECK(f > 0);
    CHECK_EQ(f, fl::hle::sceKernelGetTscFrequency());
}

TEST(libkernel_is_neo_mode_is_base_console) {
    CHECK_EQ(fl::hle::sceKernelIsNeoMode(), 0);
}

TEST(libkernel_time_registers_resolvable_stubs) {
    fl::nids::Registry reg;
    fl::hle::registerLibkernelTime(reg);
    CHECK_EQ(reg.Count(), 4u);
    const fl::nids::ImportKey key{"libkernel", "libkernel",
                                  fl::nids::NidValue("sceKernelUsleep")};
    auto fn = reg.Resolve(key);
    CHECK(fn != nullptr);
    // Call through the resolved pointer with the true signature.
    using UsleepFn = int32_t(FL_SYSV_ABI*)(uint32_t);
    CHECK_EQ(reinterpret_cast<UsleepFn>(fn)(100), 0);
    // Unregistered keys stay unresolved (ADR-006).
    CHECK(reg.Resolve({"libkernel", "libkernel", fl::nids::NidValue("sceKernelNope")}) ==
          nullptr);
}

// G6-20: the non-frame delivery pump. The engine's frame loop stops
// flipping while it waits for an archive completion, so the tick-probe
// delivery trigger goes quiet exactly when a delivery is needed. The
// guest-thread HLE entries (sleep/cond back-off) are the pump points:
// GuestPumpTick fires the registered hook once per tick and is safe
// with no hook, and a re-entering hook (guest code the hook itself
// calls a sleep entry again) must not recurse. NOTE (session-28
// contract): completions are NEVER pumped here - only the external
// engine-op hook runs.
TEST(guest_pump_tick_null_hook_is_noop) {
    fl::hle::SetGuestPumpHook(nullptr);
    fl::hle::SetGuestPumpThrottleMs(0);
    fl::hle::GuestPumpTick();  // no hook installed: must not crash
}

TEST(guest_pump_tick_fires_once_and_guards_reentry) {
    static int calls = 0;
    static int inside = 0;
    fl::hle::SetGuestPumpThrottleMs(0);  // deterministic ticks
    fl::hle::SetGuestPumpHook([]() {
        ++calls;
        if (inside != 0) return;
        inside = 1;
        fl::hle::GuestPumpTick();  // the re-entering nested tick
    });
    calls = 0;
    inside = 0;
    fl::hle::GuestPumpTick();
    CHECK_EQ(calls, 1);  // the nested tick must not recurse into the hook
    fl::hle::GuestPumpTick();
    CHECK_EQ(calls, 2);  // a later tick fires again (guard is per-tick)
    inside = 0;
    fl::hle::SetGuestPumpHook(nullptr);
}

TEST(frame_pump_shares_the_backup_pump_guard) {
    static unsigned calls = 0;
    fl::hle::SetFrameGateMs(0);
    fl::hle::SetGuestPumpThrottleMs(0);
    fl::hle::SetGuestPumpHook([]() {
        if (++calls != 1) return;
        fl::hle::GuestFramePumpTick();
        fl::hle::GuestPumpTick();
    });
    calls = 0;
    fl::hle::GuestPumpTick();
    CHECK_EQ(calls, 1u);
    calls = 0;
    fl::hle::GuestFramePumpTick();
    CHECK_EQ(calls, 1u);
    fl::hle::SetGuestPumpHook(nullptr);
}

TEST(sceKernelUsleep_pumps_guest_entry) {
    static int calls = 0;
    calls = 0;
    fl::hle::SetGuestPumpThrottleMs(0);  // deterministic ticks
    fl::hle::SetGuestPumpHook([]() { ++calls; });
    CHECK_EQ(fl::hle::sceKernelUsleep(0), 0);
    CHECK_EQ(calls, 1);
    fl::hle::SetGuestPumpHook(nullptr);
}

TEST(guest_pump_throttle_skips_within_window) {
    static int calls = 0;
    calls = 0;
    fl::hle::SetGuestPumpThrottleMs(10000);  // 10s window: second skips
    fl::hle::SetGuestPumpHook([]() { ++calls; });
    fl::hle::GuestPumpTick();
    fl::hle::GuestPumpTick();
    CHECK_EQ(calls, 1);  // the second tick landed inside the window
    fl::hle::SetGuestPumpThrottleMs(0);  // restore for later ticks
    fl::hle::GuestPumpTick();
    CHECK_EQ(calls, 2);
    fl::hle::SetGuestPumpHook(nullptr);
}

TEST(guest_pump_frame_gate_skips_when_frames_flow) {
    static int calls = 0;
    calls = 0;
    fl::hle::SetGuestPumpThrottleMs(0);
    fl::hle::SetFrameGateMs(10000);  // 10s gate: a recent frame tick silences
    fl::hle::SetGuestPumpHook([]() { ++calls; });
    fl::hle::NoteFrameTick();
    fl::hle::GuestPumpTick();
    CHECK_EQ(calls, 0);  // frames are flowing: the backup stays silent
    fl::hle::SetFrameGateMs(0);  // the gate disabled: the tick pumps again
    fl::hle::GuestPumpTick();
    CHECK_EQ(calls, 1);
    fl::hle::SetGuestPumpHook(nullptr);
}

// G6-25 / G12-146: the frame-state getter the host worker reads to
// decide whether to fire the pure host-side park wake. No hook here -
// just the gate state transition driven by NotePresentTick (the gate
// tracks PRESENTS: the terminal state proved the tick probe keeps
// firing after the last present, blinding a tick-driven gate).
TEST(frames_flowing_recently_tracks_present_tick) {
    fl::hle::SetFrameGateMs(50);
    fl::hle::NotePresentTick();
    CHECK(fl::hle::FramesFlowingRecently());  // within the 50ms window
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    CHECK_FALSE(fl::hle::FramesFlowingRecently());  // the window passed
    fl::hle::NotePresentTick();
    CHECK(fl::hle::FramesFlowingRecently());
    fl::hle::SetFrameGateMs(0);  // restore the default for later tests
}

TEST(host_wake_hook_stores_and_clears) {
    static int calls = 0;
    calls = 0;
    fl::hle::SetHostWakeHook([]() { ++calls; });
    fl::hle::SetFrameGateMs(50);
    std::this_thread::sleep_for(std::chrono::milliseconds(80));  // parked
    fl::hle::RunHostWakeHookIfParked();
    CHECK_EQ(calls, 1);
    fl::hle::NotePresentTick();  // presents flowing now
    fl::hle::RunHostWakeHookIfParked();  // flowing: must NOT fire
    CHECK_EQ(calls, 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(80));  // parked
    fl::hle::RunHostWakeHookIfParked();  // parked again: fires
    CHECK_EQ(calls, 2);
    fl::hle::SetHostWakeHook(nullptr);
    fl::hle::RunHostWakeHookIfParked();  // null hook: no crash
    CHECK_EQ(calls, 2);
    fl::hle::SetFrameGateMs(0);  // restore the default for later tests
}

}  // namespace
