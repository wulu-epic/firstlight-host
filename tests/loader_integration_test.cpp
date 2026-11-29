// Integration bar: execute generated x86-64 code in-process through the
// full load -> resolve -> run path. The fixture's entry captures the
// kernel-style entry contract into stub[2], then calls stub[0], stub[1]
// through loader-patched GOT slots — the same mechanism real game code
// uses. Entry runs via loader::InvokeEntry (kernel-style transfer).
#include "test_harness.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "fixtures/fixture_min.h"
#include "loader/bootstrap.h"
#include "loader/process_image.h"

namespace {
int g_order = 0;
int g_first = 0;
int g_second = 0;
int g_contract = 0;

void FL_SYSV_ABI stubFirst() { g_first = ++g_order; }
void FL_SYSV_ABI stubSecond() { g_second = ++g_order; }
void FL_SYSV_ABI stubContract(void*, uint32_t, uint64_t, uint64_t, void*) {
    g_contract = ++g_order;
}
void FL_SYSV_ABI testExit() {}
}  // namespace

TEST(loader_runs_fixture_entry_in_order) {
    fl::nids::Registry reg;
    reg.Register({kFixtureModule0, kFixtureLibrary0, kFixtureNid0}, stubFirst);
    reg.Register({kFixtureModule1, kFixtureLibrary1, kFixtureNid1}, stubSecond);
    reg.RegisterFn({kFixtureModule2, kFixtureLibrary2, kFixtureNid2}, &stubContract);

    fl::mem::AddressSpace as;
    fl::nids::Worklist wl;
    auto r = fl::loader::BringUp({kFixtureElf, kFixtureElfSize}, as, reg, wl);
    CHECK(r.ok);
    CHECK_EQ(r.entry, kFixtureEntry);
    CHECK_EQ(wl.Count(), 0u);

    g_order = g_first = g_second = g_contract = 0;
    fl::loader::EntryParams params{};
    params.argc = 1;
    if (fl::loader::SupportsEntryInvocation()) {
        CHECK(fl::loader::InvokeEntry(reinterpret_cast<uint64_t>(as.Translate(r.entry)),
                                      &params, &testExit));
        CHECK_EQ(g_contract, 1);  // entry contract stub runs first
        CHECK_EQ(g_first, 2);     // then import 0, ...
        CHECK_EQ(g_second, 3);    // ... then import 1
        CHECK_EQ(g_order, 3);
    } else {
        CHECK_FALSE(fl::loader::InvokeEntry(
            reinterpret_cast<uint64_t>(as.Translate(r.entry)), &params, &testExit));
        std::printf("[ note ] toolchain cannot invoke guest code (ADR-003); use clang-cl\n");
    }
}

TEST(loader_unresolved_imports_fail_loud_and_hit_worklist) {
    fl::nids::Registry reg;  // nothing registered
    fl::mem::AddressSpace as;
    fl::nids::Worklist wl;
    auto r = fl::loader::BringUp({kFixtureElf, kFixtureElfSize}, as, reg, wl);
    CHECK(!r.ok);  // never silently stubbed (ADR-006)
    CHECK(!r.error.empty());
    CHECK_EQ(r.unresolved.size(), 3u);
    CHECK_EQ(wl.Count(), 3u);
    CHECK_EQ(r.unresolved[0].module, std::string(kFixtureModule0));
    CHECK_EQ(r.unresolved[1].nid, kFixtureNid1);
}

TEST(loader_partial_resolution_reports_only_missing) {
    fl::nids::Registry reg;
    reg.Register({kFixtureModule0, kFixtureLibrary0, kFixtureNid0}, stubFirst);
    reg.Register({kFixtureModule1, kFixtureLibrary1, kFixtureNid1}, stubSecond);
    fl::mem::AddressSpace as;
    fl::nids::Worklist wl;
    auto r = fl::loader::BringUp({kFixtureElf, kFixtureElfSize}, as, reg, wl);
    CHECK(!r.ok);
    CHECK_EQ(r.unresolved.size(), 1u);
    CHECK_EQ(r.unresolved[0].nid, kFixtureNid2);
}

TEST(loader_rejects_bad_elf) {
    uint8_t bad[kFixtureElfSize];
    std::memcpy(bad, kFixtureElf, kFixtureElfSize);
    bad[1] = 'X';
    fl::mem::AddressSpace as;
    fl::nids::Worklist wl;
    fl::nids::Registry reg;
    auto r = fl::loader::BringUp({bad, sizeof(bad)}, as, reg, wl);
    CHECK(!r.ok);
    CHECK(r.error.find("ELF parse") != std::string::npos);
}

TEST(loader_preserves_guest_layout_for_riprelative_code) {
    // The fixture's call [rip+rel] displacements assume guest vaddrs survive
    // into host memory layout. Verify Translate maps entry-relative code and
    // GOT at their guest offsets — the execution test proves the rest.
    fl::nids::Registry reg;
    reg.Register({kFixtureModule0, kFixtureLibrary0, kFixtureNid0}, stubFirst);
    reg.Register({kFixtureModule1, kFixtureLibrary1, kFixtureNid1}, stubSecond);
    reg.RegisterFn({kFixtureModule2, kFixtureLibrary2, kFixtureNid2}, &stubContract);
    fl::mem::AddressSpace as;
    fl::nids::Worklist wl;
    auto r = fl::loader::BringUp({kFixtureElf, kFixtureElfSize}, as, reg, wl);
    CHECK(r.ok);
    auto* code = as.Translate(kFixtureEntry);
    auto* got = as.Translate(kFixtureGotVaddr);
    CHECK(code != nullptr);
    CHECK(got != nullptr);
    CHECK_EQ(static_cast<size_t>(got - code), kFixtureGotVaddr - kFixtureEntry);
}
