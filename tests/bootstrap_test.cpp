// Tests for loader/bootstrap.h + host/tp.h — TLS block construction,
// the kernel-style entry contract (verified through the fixture's entry
// code), and thread-pointer control. Synthetic fixtures only.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "fixtures/fixture_min.h"
#include "host/tp.h"
#include "loader/bootstrap.h"
#include "loader/process_image.h"
#include "test_harness.h"

namespace {

struct ContractSeen {
    void* params = nullptr;
    uint32_t argc = 0;
    uint64_t q0 = 0;
    uint64_t q1 = 0;
    void* exitFn = nullptr;
    int order = 0;
} g_seen;

void FL_SYSV_ABI stubA() {}
void FL_SYSV_ABI stubB() {}
void FL_SYSV_ABI stubContract(void* params, uint32_t argc, uint64_t q0, uint64_t q1,
                              void* exitFn) {
    g_seen = {params, argc, q0, q1, exitFn, 1};
}
void FL_SYSV_ABI testExit() {}

TEST(bootstrap_entry_contract_layout) {
    CHECK_EQ(sizeof(fl::loader::EntryParams), 280u);
    CHECK_EQ(offsetof(fl::loader::EntryParams, entryAddr), 272u);
    CHECK_EQ(sizeof(fl::loader::Tcb), 0x38u);
    CHECK_EQ(offsetof(fl::loader::Tcb, canary), 0x28u);
}

TEST(bootstrap_tls_block_variant2) {
    fl::mem::AddressSpace as;
    const uint8_t tmpl[4] = {0x11, 0x22, 0x33, 0x44};
    fl::loader::TlsBlock tls;
    std::string err;
    CHECK(fl::loader::BuildTlsBlock(as, 0x30000, 0x200, {tmpl, 4}, 0x20, 16, &tls, &err));
    // dataSize = roundUp(0x20,16) = 0x20; tp = roundUp(0x30020,16) = 0x30020.
    CHECK_EQ(tls.tpVaddr, 0x30020u);
    CHECK(tls.tcbHost != nullptr);
    CHECK_EQ(tls.tcbHost, reinterpret_cast<fl::loader::Tcb*>(as.Translate(0x30020)));
    CHECK_EQ(tls.tcbHost->self, tls.tcbHost);  // fs:[0x0] self-pointer
    CHECK_EQ(tls.tcbHost->canary, 0u);
    // Template lands at the block start; rest of the image is zero-fill.
    const uint8_t* img = as.Translate(0x30000);
    CHECK_EQ(std::memcmp(img, tmpl, 4), 0);
    CHECK_EQ(img[4], 0);
    CHECK_EQ(img[0x1F], 0);
}

TEST(bootstrap_tls_rejects_hostile_inputs) {
    fl::mem::AddressSpace as;
    const uint8_t tmpl[8] = {0};
    fl::loader::TlsBlock tls;
    std::string err;
    // Template larger than the memory image.
    CHECK_FALSE(fl::loader::BuildTlsBlock(as, 0x30000, 0x200, {tmpl, 8}, 4, 16, &tls, &err));
    CHECK_FALSE(err.empty());
    // Alignment not a power of two.
    CHECK_FALSE(fl::loader::BuildTlsBlock(as, 0x30000, 0x200, {tmpl, 4}, 0x20, 3, &tls, &err));
    // Block too small for image + TCB.
    CHECK_FALSE(fl::loader::BuildTlsBlock(as, 0x30000, 0x28, {tmpl, 4}, 0x20, 16, &tls, &err));
    // Size overflow.
    CHECK_FALSE(
        fl::loader::BuildTlsBlock(as, 0x30000, 0x200, {tmpl, 4}, ~0ull, 0x1000, &tls, &err));
}

TEST(bootstrap_invoke_entry_full_contract) {
    fl::nids::Registry reg;
    reg.Register({kFixtureModule0, kFixtureLibrary0, kFixtureNid0}, stubA);
    reg.Register({kFixtureModule1, kFixtureLibrary1, kFixtureNid1}, stubB);
    reg.RegisterFn({kFixtureModule2, kFixtureLibrary2, kFixtureNid2}, &stubContract);
    fl::mem::AddressSpace as;
    fl::nids::Worklist wl;
    auto r = fl::loader::BringUp({kFixtureElf, kFixtureElfSize}, as, reg, wl);
    CHECK(r.ok);

    fl::loader::EntryParams params{};
    params.argc = 2;
    params.argv[0] = "game.bin";
    params.argv[1] = "-dev";
    params.entryAddr = kFixtureEntry;
    const uint64_t expectedQ0 = *reinterpret_cast<const uint64_t*>(&params);
    const uint64_t expectedQ1 = reinterpret_cast<uint64_t>(params.argv[0]);

    // TLS block + thread pointer (guarded by host capability).
    const uint8_t tmpl[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    fl::loader::TlsBlock tls;
    std::string err;
    CHECK(fl::loader::BuildTlsBlock(as, 0x30000, 0x200, {tmpl, 8}, 0x20, 16, &tls, &err));
    const bool canTp = fl::host::SupportsThreadPointer();
    if (canTp) {
        CHECK(fl::host::SetThreadPointer(tls.tcbHost));
    } else {
        CHECK_FALSE(fl::host::SetThreadPointer(tls.tcbHost));
        std::printf("[ note ] host lacks FS-base capability; TP checks limited\n");
    }

    g_seen = ContractSeen{};
    if (!fl::loader::SupportsEntryInvocation()) {
        CHECK_FALSE(fl::loader::InvokeEntry(
            reinterpret_cast<uint64_t>(as.Translate(r.entry)), &params, &testExit));
        std::printf("[ note ] toolchain cannot invoke guest code (ADR-003); use clang-cl\n");
        return;
    }
    CHECK(fl::loader::InvokeEntry(reinterpret_cast<uint64_t>(as.Translate(r.entry)), &params,
                                  &testExit));
    CHECK_EQ(g_seen.params, &params);          // rdi = &EntryParams
    CHECK_EQ(g_seen.argc, 2u);                 // from params->argc
    CHECK_EQ(g_seen.q0, expectedQ0);           // [rsp] = params' first qword
    CHECK_EQ(g_seen.q1, expectedQ1);           // [rsp+8] = params' second qword
    CHECK_EQ(g_seen.exitFn, reinterpret_cast<void*>(&testExit));  // rsi = exit fn
    if (canTp) {
        CHECK_EQ(fl::host::GetThreadPointer(), tls.tcbHost);
    }
}

TEST(host_thread_pointer_roundtrip) {
    fl::loader::Tcb a, b;
    if (fl::host::SupportsThreadPointer()) {
        CHECK(fl::host::SetThreadPointer(&a));
        CHECK_EQ(fl::host::GetThreadPointer(), &a);
        CHECK(fl::host::SetThreadPointer(&b));
        CHECK_EQ(fl::host::GetThreadPointer(), &b);
    } else {
        CHECK_FALSE(fl::host::SetThreadPointer(&a));
        CHECK(fl::host::GetThreadPointer() == nullptr);
    }
}

}  // namespace

TEST(bootstrap_entry_stack_alignment) {
    // Sony's codegen assumes the standard called-function convention at
    // module entry: rsp = 8 (mod 16). A misaligned entry made EVERY
    // game->HLE call arrive 8-off, and stub locals spilled with movaps
    // #GP'd — caught at the instruction level in the first real-eboot
    // smoke (crash on `movaps %xmm0, -0x40(%rbp)`).
    fl::mem::AddressSpace as;
    std::string err;
    CHECK(as.Commit(0x200000, 0x1000, fl::mem::Prot::ReadWriteExecute, &err));
    // mov [rdi], rsp; add rsp, 16; ret  — records the entry rsp, consumes
    // the kernel-pushed argc/argv, returns through the synthetic slot.
    const uint8_t code[] = {0x48, 0x89, 0x27, 0x48, 0x83, 0xc4, 0x10, 0xc3};
    std::memcpy(as.Translate(0x200000), code, sizeof code);
    fl::loader::EntryParams params{};
    params.argc = 7;
    if (!fl::loader::SupportsEntryInvocation()) {
        std::printf("[ note ] toolchain cannot invoke guest code (ADR-003); use clang-cl\n");
        return;
    }
    CHECK(fl::loader::InvokeEntry(reinterpret_cast<uint64_t>(as.Translate(0x200000)), &params,
                                  &testExit));
    const uint64_t entryRsp = *reinterpret_cast<const uint64_t*>(&params);
    CHECK_EQ(entryRsp % 16, 8u);
}
