// P2.3 tests: libkernel semaphores + event flags (host-backed, real
// blocking/timeout semantics). Registry-resolved typed calls only.
#include <string>
#include <thread>

#include "hle/libkernel_sync.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {
template <typename T>
T FLV1(fl::nids::StubFn f) { return reinterpret_cast<T>(f); }
}  // namespace

namespace {

fl::nids::ImportKey Key(const char* name) {
    return {"libkernel", "libkernel", fl::nids::NidValue(name)};
}

struct SyncFixture {
    fl::nids::Registry reg;
    SyncFixture() { fl::hle::InstallLibkernelSync(&reg); }
};

}  // namespace

// G6-26: kernel-handle validation. The real kernel returns an error for a
// bogus event-flag id; our stubs deref blindly, and the guest eventually
// passed a pointer INTO flboot's own .rdata (g6_pump12 L3935: image RVA
// 0xE7FBC, a one-char string literal) -> EventFlag::Set's SRW acquire
// faulted on the read-only page. The stubs must reject non-plausible
// handles.
TEST(libkernel_ef_bogus_handle_returns_error_not_crash) {
    SyncFixture f;
    using SetFn = uint32_t (FL_SYSV_ABI*)(void*, uint64_t);
    auto set = FLV1<SetFn>(f.reg.Resolve(Key("sceKernelSetEventFlag")));
    using WaitFn = uint32_t (FL_SYSV_ABI*)(void*, uint64_t, uint32_t,
                                           uint64_t*, const uint32_t*);
    auto wait = FLV1<WaitFn>(f.reg.Resolve(Key("sceKernelWaitEventFlag")));
    using DelFn = uint32_t (FL_SYSV_ABI*)(void*);
    auto del = FLV1<DelFn>(f.reg.Resolve(Key("sceKernelDeleteEventFlag")));
    CHECK(set != nullptr && wait != nullptr && del != nullptr);
    // A .rdata string literal: committed, read-only, inside this image.
    static const char* kRodata = "not an event flag";
    std::fprintf(stderr,
                 "g6-26 dbg: set=%p kRodata=%p self~%p\n",
                 reinterpret_cast<const void*>(set),
                 reinterpret_cast<const void*>(kRodata),
                 reinterpret_cast<const void*>(&kRodata));
    std::fprintf(stderr, "g6-26 step1\n");
    const uint32_t r1 = set(const_cast<char*>(kRodata), 1);
    std::fprintf(stderr, "g6-26 step1b r1=0x%x\n", r1);
    CHECK_EQ(r1, 0x80020016u);
    uint64_t result = 0;
    std::fprintf(stderr, "g6-26 step2\n");
    CHECK_EQ(wait(const_cast<char*>(kRodata), 1, 0x02, &result, nullptr),
             0x80020016u);
    std::fprintf(stderr, "g6-26 step3\n");
    CHECK_EQ(del(const_cast<char*>(kRodata)), 0x80020016u);
    // A dangling pointer into freed/never-committed space.
    std::fprintf(stderr, "g6-26 step4\n");
    CHECK_EQ(set(reinterpret_cast<void*>(0x300000000000ull), 1), 0x80020016u);
    std::fprintf(stderr, "g6-26 step5\n");
}

TEST(libkernel_ef_valid_handle_still_works_after_guard) {
    SyncFixture f;
    using CreateFn = uint32_t (FL_SYSV_ABI*)(void**, const char*, uint32_t,
                                             uint64_t, const void*);
    auto create = FLV1<CreateFn>(f.reg.Resolve(Key("sceKernelCreateEventFlag")));
    using SetFn = uint32_t (FL_SYSV_ABI*)(void*, uint64_t);
    auto set = FLV1<SetFn>(f.reg.Resolve(Key("sceKernelSetEventFlag")));
    using WaitFn = uint32_t (FL_SYSV_ABI*)(void*, uint64_t, uint32_t,
                                           uint64_t*, const uint32_t*);
    auto wait = FLV1<WaitFn>(f.reg.Resolve(Key("sceKernelWaitEventFlag")));
    void* flag = nullptr;
    const uint32_t rc = create(&flag, "g6-26", 0, 0, nullptr);
    std::fprintf(stderr, "g6-26 dbg2: create=%p rc=0x%x flag=%p\n",
                 reinterpret_cast<const void*>(create), rc, flag);
    CHECK_EQ(rc, 0u);
    CHECK(flag != nullptr);
    CHECK_EQ(set(flag, 1), 0u);
    uint64_t result = 0;
    CHECK_EQ(wait(flag, 1, 0x02, &result, nullptr), 0u);
    CHECK_EQ(result, 0x1u);
}

TEST(libkernel_sema_counting_and_timeouts) {
    SyncFixture f;
    using CreateFn = uint32_t (FL_SYSV_ABI*)(void**, const char*, uint32_t, int32_t, int32_t, const void*);
    using WaitFn = uint32_t (FL_SYSV_ABI*)(void*, int32_t, const uint32_t*);
    using SignalFn = uint32_t (FL_SYSV_ABI*)(void*, int32_t);
    using DeleteFn = uint32_t (FL_SYSV_ABI*)(void*);
    auto create = FLV1<CreateFn>(f.reg.Resolve(Key("sceKernelCreateSema")));
    auto wait = FLV1<WaitFn>(f.reg.Resolve(Key("sceKernelWaitSema")));
    auto signal = FLV1<SignalFn>(f.reg.Resolve(Key("sceKernelSignalSema")));
    auto del = FLV1<DeleteFn>(f.reg.Resolve(Key("sceKernelDeleteSema")));
    CHECK(create != nullptr);
    CHECK(wait != nullptr);
    CHECK(signal != nullptr);
    CHECK(del != nullptr);

    void* sema = nullptr;
    CHECK_EQ(create(&sema, "test", 0, 0, 4, nullptr), 0u);
    CHECK(sema != nullptr);

    const uint32_t tiny = 1000;  // 1ms
    CHECK_EQ(wait(sema, 1, &tiny), 0x8002003Cu);  // ETIMEDOUT: empty
    CHECK_EQ(signal(sema, 2), 0u);
    CHECK_EQ(wait(sema, 2, &tiny), 0u);           // drains both units
    CHECK_EQ(wait(sema, 1, &tiny), 0x8002003Cu);  // empty again
    CHECK_EQ(wait(sema, 0, &tiny), 0x80020016u);  // EINVAL: need <= 0
    CHECK_EQ(signal(sema, 4), 0u);
    CHECK_EQ(signal(sema, 1), 0x80020016u);       // EINVAL: exceeds maxCount
    CHECK_EQ(del(sema), 0u);
    CHECK_EQ(del(nullptr), 0x80020016u);
}

TEST(libkernel_sema_blocks_until_signal) {
    SyncFixture f;
    using CreateFn = uint32_t (FL_SYSV_ABI*)(void**, const char*, uint32_t, int32_t, int32_t, const void*);
    using WaitFn = uint32_t (FL_SYSV_ABI*)(void*, int32_t, const uint32_t*);
    using SignalFn = uint32_t (FL_SYSV_ABI*)(void*, int32_t);
    auto create = FLV1<CreateFn>(f.reg.Resolve(Key("sceKernelCreateSema")));
    auto wait = FLV1<WaitFn>(f.reg.Resolve(Key("sceKernelWaitSema")));
    auto signal = FLV1<SignalFn>(f.reg.Resolve(Key("sceKernelSignalSema")));
    void* sema = nullptr;
    CHECK_EQ(create(&sema, "blk", 0, 0, 1, nullptr), 0u);
    std::thread t([&] {
        const uint32_t oneMs = 1000;
        (void)oneMs;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        signal(sema, 1);
    });
    CHECK_EQ(wait(sema, 1, nullptr), 0u);  // infinite wait woken by the signal
    t.join();
}

TEST(libkernel_eventflag_wait_modes_and_clear) {
    SyncFixture f;
    using CreateFn = uint32_t (FL_SYSV_ABI*)(void**, const char*, uint32_t, uint64_t, const void*);
    using WaitFn = uint32_t (FL_SYSV_ABI*)(void*, uint64_t, uint32_t, uint64_t*, const uint32_t*);
    using SetFn = uint32_t (FL_SYSV_ABI*)(void*, uint64_t);
    using DeleteFn = uint32_t (FL_SYSV_ABI*)(void*);
    auto create = FLV1<CreateFn>(
        f.reg.Resolve(Key("sceKernelCreateEventFlag")));
    auto wait = FLV1<WaitFn>(f.reg.Resolve(Key("sceKernelWaitEventFlag")));
    auto set = FLV1<SetFn>(f.reg.Resolve(Key("sceKernelSetEventFlag")));
    auto del = FLV1<DeleteFn>(
        f.reg.Resolve(Key("sceKernelDeleteEventFlag")));
    CHECK(create != nullptr);
    CHECK(wait != nullptr);

    void* flag = nullptr;
    CHECK_EQ(create(&flag, "evf", 0, 0, nullptr), 0u);
    const uint32_t tiny = 1000;
    uint64_t result = 0;
    // AND 0x01, OR 0x02, CLEAR_ALL 0x10, CLEAR_PAT 0x20 (docs/formats.md).
    CHECK_EQ(wait(flag, 0x3, 0x02, &result, &tiny), 0x8002003Cu);  // nothing set
    CHECK_EQ(set(flag, 0x2), 0u);
    CHECK_EQ(wait(flag, 0x3, 0x02, &result, &tiny), 0u);  // OR matches 0x2
    CHECK_EQ(result, 0x2u);
    CHECK_EQ(wait(flag, 0x3, 0x01, &result, &tiny), 0x8002003Cu);  // AND needs both
    CHECK_EQ(set(flag, 0x1), 0u);
    CHECK_EQ(wait(flag, 0x3, 0x01 | 0x10, &result, &tiny), 0u);  // AND + CLEAR_ALL
    CHECK_EQ(result, 0x3u);
    CHECK_EQ(wait(flag, 0x3, 0x02, &result, &tiny), 0x8002003Cu);  // cleared
    CHECK_EQ(wait(flag, 0x3, 0x03, &result, &tiny), 0x80020016u);  // EINVAL: both modes
    CHECK_EQ(del(flag), 0u);
    CHECK_EQ(del(nullptr), 0x80020016u);
}

TEST(libkernel_eventflag_wakes_waiting_thread) {
    SyncFixture f;
    using CreateFn = uint32_t (FL_SYSV_ABI*)(void**, const char*, uint32_t, uint64_t, const void*);
    using WaitFn = uint32_t (FL_SYSV_ABI*)(void*, uint64_t, uint32_t, uint64_t*, const uint32_t*);
    using SetFn = uint32_t (FL_SYSV_ABI*)(void*, uint64_t);
    auto create = FLV1<CreateFn>(
        f.reg.Resolve(Key("sceKernelCreateEventFlag")));
    auto wait = FLV1<WaitFn>(f.reg.Resolve(Key("sceKernelWaitEventFlag")));
    auto set = FLV1<SetFn>(f.reg.Resolve(Key("sceKernelSetEventFlag")));
    void* flag = nullptr;
    CHECK_EQ(create(&flag, "wake", 0, 0, nullptr), 0u);
    std::thread t([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        set(flag, 0x1);
    });
    uint64_t result = 0;
    CHECK_EQ(wait(flag, 0x1, 0x02, &result, nullptr), 0u);
    CHECK_EQ(result, 0x1u);
    t.join();
}
