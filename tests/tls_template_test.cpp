// Per-thread TLS blocks: Variant II layout parity with the main-thread
// BuildTlsBlock, self-pointer contract, and the spawn wrapper establishing
// the thread pointer on the new thread before guest code runs.
#include <atomic>
#include <cstring>
#include <string>
#include <thread>

#include "host/tp.h"
#include "loader/bootstrap.h"
#include "loader/tls_template.h"
#include "test_harness.h"

namespace {

using fl::loader::BuildThreadTls;
using fl::loader::BuildTlsBlock;
using fl::loader::FreeThreadTls;
using fl::loader::MakeTlsEntry;
using fl::loader::SetTlsTemplate;
using fl::loader::ThreadTls;

TEST(thread_tls_layout_matches_main_block) {
    const uint8_t tpl[4] = {0x11, 0x22, 0x33, 0x44};
    const uint64_t memSize = 0x100;
    const uint64_t align = 0x40;

    ThreadTls t;
    std::string err;
    CHECK(BuildThreadTls(tpl, memSize, align, &t, &err));
    CHECK(t.tcb != nullptr);
    CHECK(t.block != nullptr);
    // self-pointer contract (guest reads fs:[0])
    CHECK_EQ(*reinterpret_cast<void**>(t.tcb), t.tcb);
    // template copied at the block start
    CHECK_EQ(std::memcmp(t.block, tpl, sizeof(tpl)), 0);

    // Parity pin: the Tcb offset from the block base must equal the main
    // BuildTlsBlock's tp offset for identical inputs (both Variant II).
    fl::mem::AddressSpace as;
    fl::loader::TlsBlock main;
    CHECK(BuildTlsBlock(as, 0x20000000, 0x2000, tpl, memSize, align, &main, &err));
    const uint64_t mainOffset = reinterpret_cast<uint64_t>(main.tcbHost) -
                                reinterpret_cast<uint64_t>(as.Translate(0x20000000));
    const uint64_t workerOffset =
        reinterpret_cast<uintptr_t>(t.tcb) - reinterpret_cast<uintptr_t>(t.block);
    CHECK_EQ(workerOffset, mainOffset);

    FreeThreadTls(&t);
    CHECK(t.tcb == nullptr);
}

TEST(make_tls_entry_sets_thread_pointer_on_spawned_thread) {
    if (!fl::host::SupportsThreadPointer()) return;  // deterministic capability skip
    const uint8_t tpl[8] = {0};
    SetTlsTemplate(std::vector<uint8_t>(tpl, tpl + sizeof(tpl)), 0x100, 0x40);

    struct Ctx {
        void* tpSeen = nullptr;
        void* selfSeen = nullptr;
    };
    static Ctx sCtx;
    sCtx = Ctx{};
    // Guest entries are SysV (FL_SYSV_ABI): the entry must be declared so,
    // not a host-convention lambda cast to the type.
    struct Entry {
        static void* FL_SYSV_ABI Run(void* raw) {
            auto* c = static_cast<Ctx*>(raw);
            c->tpSeen = fl::host::GetThreadPointer();
            if (c->tpSeen != nullptr) c->selfSeen = *reinterpret_cast<void**>(c->tpSeen);
            return nullptr;
        }
    };
    fl::loader::SpawnedEntry fn = nullptr;
    void* arg = nullptr;
    MakeTlsEntry(&Entry::Run, &sCtx, &fn, &arg);
    std::thread th([fn, arg] { fn(arg); });
    th.join();
    CHECK(sCtx.tpSeen != nullptr);                        // TP established
    CHECK_EQ(sCtx.selfSeen, sCtx.tpSeen);                 // fs:[0] self-pointer intact
    CHECK(sCtx.tpSeen != fl::host::GetThreadPointer());   // per-thread, not the caller's
}

TEST(make_tls_entry_passthrough_without_template) {
    SetTlsTemplate({}, 0, 1);  // no TLS template -> identity
    struct Ctx { int hits = 0; };
    static Ctx sCtx;
    sCtx.hits = 0;
    struct Entry {
        static void* FL_SYSV_ABI Run(void* raw) {
            static_cast<Ctx*>(raw)->hits += 1;
            return nullptr;
        }
    };
    fl::loader::SpawnedEntry fn = nullptr;
    void* arg = nullptr;
    MakeTlsEntry(&Entry::Run, &sCtx, &fn, &arg);
    CHECK_EQ(reinterpret_cast<void*>(fn), reinterpret_cast<void*>(&Entry::Run));
    CHECK_EQ(arg, &sCtx);
    fn(arg);
    CHECK_EQ(sCtx.hits, 1);
}

}  // namespace
