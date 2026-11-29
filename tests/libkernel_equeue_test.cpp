// P2.3 tests: kernel event queue + user events (level vs edge semantics,
// kevent-shaped results, timeouts, handle lifecycle).
#include <string>
#include <thread>

#include "hle/equeue.h"
#include "hle/libkernel_equeue.h"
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

struct EqFixture {
    fl::nids::Registry reg;
    EqFixture() { fl::hle::InstallLibkernelEqueue(&reg); }
};

}  // namespace

TEST(libkernel_equeue_user_event_lifecycle) {
    EqFixture f;
    using CreateFn = uint32_t (FL_SYSV_ABI*)(uint64_t*, const char*);
    using AddFn = uint32_t (FL_SYSV_ABI*)(uint64_t, int);
    using TriggerFn = uint32_t (FL_SYSV_ABI*)(uint64_t, int32_t, void*);
    using WaitFn = uint32_t (FL_SYSV_ABI*)(uint64_t, fl::hle::GuestEvent*, int32_t, int32_t*,
                                const uint32_t*);
    using DeleteEvFn = uint32_t (FL_SYSV_ABI*)(uint64_t, int);
    using DeleteFn = uint32_t (FL_SYSV_ABI*)(uint64_t);
    auto create = FLV1<CreateFn>(f.reg.Resolve(Key("sceKernelCreateEqueue")));
    auto add = FLV1<AddFn>(f.reg.Resolve(Key("sceKernelAddUserEvent")));
    auto trigger = FLV1<TriggerFn>(
        f.reg.Resolve(Key("sceKernelTriggerUserEvent")));
    auto wait = FLV1<WaitFn>(f.reg.Resolve(Key("sceKernelWaitEqueue")));
    auto delEv = FLV1<DeleteEvFn>(
        f.reg.Resolve(Key("sceKernelDeleteUserEvent")));
    auto del = FLV1<DeleteFn>(f.reg.Resolve(Key("sceKernelDeleteEqueue")));
    CHECK(create != nullptr);
    CHECK(wait != nullptr);

    uint64_t eq = 0;
    CHECK_EQ(create(&eq, "testq"), 0u);
    CHECK(eq != 0);
    CHECK_EQ(add(eq, 7), 0u);
    CHECK_EQ(add(eq, 7), 0x80020016u);  // duplicate id

    const uint32_t tiny = 1000;
    fl::hle::GuestEvent evs[4];
    int32_t n = 0;
    CHECK_EQ(wait(eq, evs, 4, &n, &tiny), 0x8002003Cu);  // nothing triggered
    CHECK_EQ(n, 0);

    int marker = 42;
    CHECK_EQ(trigger(eq, 7, &marker), 0u);
    CHECK_EQ(wait(eq, evs, 4, &n, &tiny), 0u);
    CHECK_EQ(n, 1);
    CHECK_EQ(evs[0].ident, 7u);
    CHECK_EQ(evs[0].filter, fl::hle::kEvfiltUser);
    CHECK_EQ(reinterpret_cast<uint64_t>(evs[0].udata), reinterpret_cast<uint64_t>(&marker));

    // Level semantics: still triggered, keeps reporting.
    CHECK_EQ(wait(eq, evs, 4, &n, &tiny), 0u);
    CHECK_EQ(n, 1);

    CHECK_EQ(delEv(eq, 7), 0u);
    CHECK_EQ(delEv(eq, 7), 0x80020016u);  // gone
    CHECK_EQ(wait(eq, evs, 4, &n, &tiny), 0x8002003Cu);
    CHECK_EQ(del(eq), 0u);
    CHECK_EQ(del(eq), 0x80020016u);  // double destroy
    CHECK_EQ(add(eq, 1), 0x80020016u);  // stale handle
}

TEST(libkernel_equeue_multiple_events_and_edge) {
    using namespace fl::hle;
    Equeue* eq = nullptr;
    const uint64_t h = EqueueCreate(&eq);
    CHECK(h != 0);
    CHECK_EQ(eq->AddUserEvent(1, /*edge=*/false), 0u);
    CHECK_EQ(eq->AddUserEvent(2, /*edge=*/true), 0u);
    CHECK_EQ(eq->TriggerUserEvent(1, nullptr), 0u);
    CHECK_EQ(eq->TriggerUserEvent(2, nullptr), 0u);

    const uint32_t tiny = 1000;
    GuestEvent evs[4];
    int32_t n = 0;
    CHECK_EQ(eq->Wait(evs, 4, &n, &tiny), 0u);
    CHECK_EQ(n, 2);  // both report
    // Level (1) persists; edge (2) was consumed.
    CHECK_EQ(eq->Wait(evs, 4, &n, &tiny), 0u);
    CHECK_EQ(n, 1);
    CHECK_EQ(evs[0].ident, 1u);
    CHECK(EqueueDestroy(h));
}

TEST(libkernel_equeue_wakes_waiting_thread) {
    using namespace fl::hle;
    Equeue* eq = nullptr;
    EqueueCreate(&eq);
    CHECK_EQ(eq->AddUserEvent(5, false), 0u);
    std::thread t([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        eq->TriggerUserEvent(5, nullptr);
    });
    GuestEvent evs[1];
    int32_t n = 0;
    CHECK_EQ(eq->Wait(evs, 1, &n, nullptr), 0u);  // infinite wait
    CHECK_EQ(n, 1);
    CHECK_EQ(evs[0].ident, 5u);
    t.join();
}
