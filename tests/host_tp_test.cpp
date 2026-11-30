// Thread-pointer preservation probe (dev forensics, ADR-003 gated).
// The real-eboot smoke lost FS-base between two HLE stub calls on the
// same thread with no exception dispatch in between. This isolates WHICH
// host-side operation destroys a wrfsbase-set FS.base on Windows.
#include "host/tp.h"
#include "loader/tls_template.h"
#include "test_harness.h"

#include <cstdio>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {

bool Check(const char* what, void* tcb) {
    void* now = fl::host::GetThreadPointer();
    if (now != tcb) {
        std::printf("[tp-lost] after %s: fsbase=%p (want %p)\n", what, now, tcb);
        return false;
    }
    return true;
}

}  // namespace

TEST(host_tp_preservation) {
    if (!fl::host::SupportsThreadPointer()) {
        std::printf("[ note ] host lacks FS-base capability\n");
        return;
    }
    static unsigned char storage[256];
    void* tcb = storage + 64;
    CHECK(fl::host::SetThreadPointer(tcb));
    CHECK(fl::host::GetThreadPointer() == tcb);

    // Candidate clobberers observed in the smoke window: CRT output,
    // heap growth, virtual memory commits, and wait syscalls. Async
    // clobbers (APC/timer callbacks) can also land ANYWHERE between the
    // operation and the check, so an operation is only guilty when it
    // clobbers TWICE with the TP restored in between — that keeps this
    // test deterministic while a transient APC cannot flake it.
    const auto checkAfter = [&](const char* name, auto&& op) {
        op();
        if (fl::host::GetThreadPointer() == tcb) return true;
        std::fprintf(stderr, "[tp-probe] %s: TP lost (async clobber? retrying)\n", name);
        fl::host::SetThreadPointer(tcb);
        op();
        return fl::host::GetThreadPointer() == tcb;
    };

    std::fprintf(stderr, "[tp-probe] fprintf (WriteFile path)\n");
    CHECK(checkAfter("fprintf", [&] { std::fprintf(stderr, "[tp-probe] write\n"); }));

    void* p = nullptr;
    CHECK(checkAfter("malloc 1MB", [&] { p = std::malloc(1 << 20); }));
    CHECK(checkAfter("free", [&] { std::free(p); }));

    void* v = nullptr;
    CHECK(checkAfter("VirtualAlloc", [&] {
        v = VirtualAlloc(nullptr, 1 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }));
    CHECK(checkAfter("VirtualFree", [&] { VirtualFree(v, 0, MEM_RELEASE); }));

    // PINNED PLATFORM HAZARD: a waitable transition DESTROYS a
    // wrfsbase-set FS.base on Windows (the reason tp_shim exists). If a
    // future Windows preserves it, this test fails and the shim can go.
    Sleep(1);
    CHECK(fl::host::GetThreadPointer() != tcb);
    std::printf("[ note ] Sleep clobbers FS.base as expected (tp_shim hazard pinned)\n");
}

TEST(host_tp_ensure_recovers_the_recorded_tcb) {
    // EnsureThreadPointer re-applies the remembered guest TCB after a
    // clobber — the guard that lets host->guest callback paths (Fios2
    // completion callbacks) run guest code safely. Deterministic: the
    // clobber is simulated with the test hook.
    if (!fl::host::SupportsThreadPointer()) return;  // ADR-003 capability
    fl::loader::ThreadTls tls;
    std::string err;
    std::vector<uint8_t> tmpl(16, 0);
    CHECK(fl::loader::BuildThreadTls(tmpl, 32, 16, &tls, &err));
    CHECK(fl::host::SetThreadPointer(tls.tcb));
    fl::host::ClobberThreadPointerForTest();
    CHECK(fl::host::GetThreadPointer() == nullptr);
    CHECK(fl::host::EnsureThreadPointer());
    CHECK(fl::host::GetThreadPointer() == tls.tcb);
    // Idempotent while healthy.
    CHECK(fl::host::EnsureThreadPointer());
    fl::host::ClobberThreadPointerForTest();
    fl::loader::FreeThreadTls(&tls);
}
