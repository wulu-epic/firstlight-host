#include "host/tp.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <immintrin.h>
#include <intrin.h>
#elif defined(__linux__)
#include <asm/prctl.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace fl::host {
namespace {

#if defined(_WIN32) && defined(__x86_64__) && defined(__clang__)

bool CpuHasFsgsbase() {
    int info[4] = {0, 0, 0, 0};
    __cpuidex(info, 7, 0);
    return (info[1] & 1) != 0;  // CPUID.7.0:EBX[0] = FSGSBASE
}

bool OsEnablesFsgsbase() {
    // Windows exposes WRFSBASE to user mode from Windows 11 onward.
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    auto rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    if (rtlGetVersion == nullptr) return false;
    OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof(vi);
    return rtlGetVersion(&vi) == 0 && vi.dwBuildNumber >= 22000;
}

__attribute__((target("fsgsbase"))) void WriteFs(uint64_t v) {
    _writefsbase_u64(v);
}

__attribute__((target("fsgsbase"))) uint64_t ReadFs() {
    return _readfsbase_u64();
}

#endif

}  // namespace

#if defined(_WIN32) && defined(__x86_64__) && defined(__clang__)

bool SupportsThreadPointer() {
    static const bool ok = CpuHasFsgsbase() && OsEnablesFsgsbase();
    return ok;
}

bool SetThreadPointerImpl(void* tcb) {
    if (!SupportsThreadPointer()) return false;
    WriteFs(reinterpret_cast<uint64_t>(tcb));
    return true;
}

void* GetThreadPointerImpl() {
    if (!SupportsThreadPointer()) return nullptr;
    return reinterpret_cast<void*>(ReadFs());
}

#elif defined(__linux__) && defined(__x86_64__)

bool SupportsThreadPointer() {
    return true;
}

bool SetThreadPointerImpl(void* tcb) {
    return syscall(SYS_arch_prctl, ARCH_SET_FS, reinterpret_cast<unsigned long>(tcb)) == 0;
}

void* GetThreadPointerImpl() {
    unsigned long v = 0;
    if (syscall(SYS_arch_prctl, ARCH_GET_FS, &v) != 0) return nullptr;
    return reinterpret_cast<void*>(v);
}

#else

bool SupportsThreadPointer() {
    return false;
}

bool SetThreadPointerImpl(void*) {
    return false;
}

void* GetThreadPointerImpl() {
    return nullptr;
}

#endif

namespace {

// The guest TCB this thread should carry (set at every guest entry).
// Survives the Windows async FS-base clobber, which destroys the register
// without going through SetThreadPointer.
thread_local void* g_recordedTcb = nullptr;

}  // namespace

bool SetThreadPointer(void* tcb) {
    const bool ok = SetThreadPointerImpl(tcb);
    if (ok) g_recordedTcb = tcb;
    return ok;
}

void* GetThreadPointer() { return GetThreadPointerImpl(); }

bool EnsureThreadPointer() {
    if (g_recordedTcb == nullptr) return false;
    if (GetThreadPointerImpl() == g_recordedTcb) return true;
    return SetThreadPointerImpl(g_recordedTcb);
}

void* HealThreadPointer() {
    if (g_recordedTcb == nullptr) return nullptr;
    if (!SetThreadPointerImpl(g_recordedTcb)) return nullptr;
    return g_recordedTcb;
}

void ClobberThreadPointerForTest() { SetThreadPointerImpl(nullptr); }

#if defined(_WIN32) && defined(__x86_64__)
namespace {
// The real TEB: GS-relative NtTib.Self is valid regardless of what FS
// currently holds, so the scope can always recover the true host base.
void* RealTeb() {
    return reinterpret_cast<void*>(__readgsqword(0x30));
}
}  // namespace

HostFsScope::HostFsScope() {
    if (!SupportsThreadPointer()) return;
    void* cur = GetThreadPointerImpl();
    void* teb = RealTeb();
    if (cur == teb || teb == nullptr) return;  // plain host thread: no-op
    saved_ = cur;
    SetThreadPointerImpl(teb);
    active_ = true;
}

HostFsScope::~HostFsScope() {
    if (!active_) return;
    SetThreadPointerImpl(saved_);
    active_ = false;
}
#else

HostFsScope::HostFsScope() {}
HostFsScope::~HostFsScope() {}

#endif

}  // namespace fl::host
