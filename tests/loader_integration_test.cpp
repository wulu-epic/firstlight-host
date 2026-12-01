// Integration bar: execute generated x86-64 code in-process through the
// full load -> resolve -> run path. The fixture's entry captures the
// kernel-style entry contract into stub[2], then calls stub[0], stub[1]
// through loader-patched GOT slots — the same mechanism real game code
// uses. Entry runs via loader::InvokeEntry (kernel-style transfer).
#include "test_harness.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <cstdio>
#include <cstring>
#include <string>

#include "fixtures/fixture_min.h"
#include "loader/bootstrap.h"
#include "loader/process_image.h"
#include "mem/address_space.h"
#include "seh_op_runner.h"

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

namespace {
struct DeepStackArgs {
    uint64_t entry;
    fl::loader::EntryParams params;
    bool ok = false;
};
void runDeepEntry(void* v) {
    auto* a = static_cast<DeepStackArgs*>(v);
    a->ok = fl::loader::InvokeEntry(a->entry, &a->params, &testExit);
}
}  // namespace

TEST(host_stack_reserve_covers_guest_recursion) {
    // Contract (session 29, E48): the guest runs on the HOST thread
    // stack - InvokeEntry transfers with the live rsp and there is no
    // dedicated guest stack - while the engine recurses in 0x878-byte
    // frames and returns through epilogue pops. The default 1 MiB PE
    // stack reserve overflowed mid-boot (faulting guest epilogues, then
    // a stdio blow-up downstream). flboot and fl_tests link with
    // /STACK:16 MiB (CMakeLists); assert the running thread's stack span
    // directly - a stack-overflow fault cannot be SEH-contained (the
    // handler needs stack itself), so the regression must fail CLEANLY.
    // Span via VirtualQuery walk (no GetThreadStackLimits API-level
    // gate): a stack local's region chain runs down to the stack's
    // allocation base.
    char probe = 0;
    MEMORY_BASIC_INFORMATION mbi{};
    CHECK(VirtualQuery(&probe, &mbi, sizeof mbi) != 0);
    const ULONG_PTR base = reinterpret_cast<ULONG_PTR>(mbi.AllocationBase);
    const ULONG_PTR here = reinterpret_cast<ULONG_PTR>(&probe);
    CHECK(here > base);
    CHECK(here - base >= (8ull << 20));
}

TEST(entry_survives_deep_stack_use) {
    // Behavioral companion to the span assertion: the stack grows
    // page-by-page on demand (Windows commits one guard page at a time -
    // a big sub rsp + single touch faults, which is what __chkstk probes
    // for). Guest frames are < 4 KiB so they grow gradually; this entry
    // walks 4 MiB of pages the same way and must survive.
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x30000, 0x100, fl::mem::Prot::ReadWriteExecute));
    static const uint8_t kDeep[] = {
        0x48, 0x83, 0xEC, 0x10,                     // sub rsp, 16 (frame room)
        0x48, 0xB8, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // mov rax, 0x400
        0x48, 0x89, 0xE1,                          // mov rcx, rsp
        0x88, 0x01,                                // mov [rcx], al (touch page)
        0x48, 0x81, 0xE9, 0x00, 0x10, 0x00, 0x00,  // sub rcx, 0x1000
        0x48, 0xFF, 0xC8,                          // dec rax
        0x75, 0xF2,                                // jnz -14 (back to the touch)
        0x48, 0x83, 0xC4, 0x10,                    // add rsp, 16
        0x48, 0x83, 0xC4, 0x10,                    // add rsp, 16 (entry contract)
        0xC3,                                      // ret (synthetic return)
    };
    CHECK(as.WriteBytes(0x30000, kDeep));
    DeepStackArgs args{};
    args.entry = reinterpret_cast<uint64_t>(as.Translate(0x30000));
    args.params.argc = 1;
    if (fl::loader::SupportsEntryInvocation()) {
        CHECK(fl::test::RunOpSeh(&runDeepEntry, &args));  // a fault is a failure, not a crash
        CHECK(args.ok);
    }
}
