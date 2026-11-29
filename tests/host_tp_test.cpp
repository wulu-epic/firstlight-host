// Thread-pointer preservation probe (dev forensics, ADR-003 gated).
// The real-eboot smoke lost FS-base between two HLE stub calls on the
// same thread with no exception dispatch in between. This isolates WHICH
// host-side operation destroys a wrfsbase-set FS.base on Windows.
#include "host/tp.h"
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
    // heap growth, virtual memory commits, and wait syscalls.
    std::fprintf(stderr, "[tp-probe] fprintf (WriteFile path)\n");
    CHECK(Check("fprintf", tcb));

    void* p = std::malloc(1 << 20);
    CHECK(Check("malloc 1MB", tcb));
    std::free(p);
    CHECK(Check("free", tcb));

    void* v = VirtualAlloc(nullptr, 1 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(Check("VirtualAlloc", tcb));
    VirtualFree(v, 0, MEM_RELEASE);
    CHECK(Check("VirtualFree", tcb));

    // PINNED PLATFORM HAZARD: a waitable transition DESTROYS a
    // wrfsbase-set FS.base on Windows (the reason tp_shim exists). If a
    // future Windows preserves it, this test fails and the shim can go.
    Sleep(1);
    CHECK(fl::host::GetThreadPointer() != tcb);
    std::printf("[ note ] Sleep clobbers FS.base as expected (tp_shim hazard pinned)\n");
}
