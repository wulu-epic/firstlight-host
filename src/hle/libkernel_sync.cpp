#include "hle/libkernel_sync.h"

#include <atomic>
#include <cstdio>
#include <intrin.h>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>

#include "safe_read.h"
#include "crash_diag.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "base/sysv.h"
#include "hle/kernel_errors.h"
#include "hle/sync_objects.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {
#ifdef _WIN32
// G6-26: kernel-handle validation. The real kernel returns
// SCE_KERNEL_ERROR_INVALID_* for a bogus event-flag id; our stubs deref
// blindly and the guest eventually passed a pointer INTO flboot's own
// .rdata (g6_pump12 L3935: image RVA 0xE7FBC, a one-char string literal)
// - EventFlag::Set's SRW acquire faulted on the read-only page. A
// plausible handle = a LIVE EventFlag created through the stubs (the
// exact registry; a VirtualQuery/GetModuleHandleEx heuristic crashed in
// the test process, so membership is checked instead - portable and
// strictly more correct: recycled garbage addresses are rejected too).
std::mutex g_efTableM;
std::unordered_set<const void*> g_efTable;

bool PlausibleEfHandle(const void* p) {
    if (p == nullptr) return false;
    std::lock_guard<std::mutex> lk(g_efTableM);
    return g_efTable.count(p) != 0;
}
#else
bool PlausibleEfHandle(const void* p) { return p != nullptr; }
#endif

void BounceBogusEf(const char* what, const void* flag, const void* ra) {
    static std::atomic<int> bounces{0};
    if (bounces.fetch_add(1) >= 64) return;
    std::fprintf(stderr,
                 "fl: [g6-ef] %-5s REJECTED bogus handle=%p (flboot+0x%llx)"
                 " ra=%p\n",
                 what, flag,
                 static_cast<unsigned long long>(
                     reinterpret_cast<uintptr_t>(flag) -
                     fl::bootdiag::g_selfImageBase),
                 ra);
#ifdef _WIN32
    // G7 probe (TEMP, revert at close): where on the guest stack does the
    // bogus call come from? The stub runs on the guest thread, so the
    // stack above the current frame holds the shim thunk and the guest
    // caller frames. SafeReadSlots never faults (safe_read.h).
    {
        const uint64_t here = reinterpret_cast<uint64_t>(&here);
        uint64_t slots[64] = {};
        fl::bootdiag::SafeReadSlots(here - 0x40, slots, 64);
        const uint64_t tebBase = reinterpret_cast<uint64_t>(NtCurrentTeb());
        uint64_t stackBase = 0, stackLimit = 0;
        fl::bootdiag::SafeReadU64(tebBase + 0x08, &stackBase);
        fl::bootdiag::SafeReadU64(tebBase + 0x10, &stackLimit);
        const bool onTebStack = here >= stackLimit && here < stackBase;
        // One buffer, ONE fwrite: separate fprintf calls interleave with
        // other threads' loggers mid-line (g7_g's stacks were shredded).
        char buf[2048];
        int off = std::snprintf(
            buf, sizeof buf,
            "fl: [g6-ef] stk tid=%lu teb-ok=%d rsp~%llx handle=%p slots:",
            GetCurrentThreadId(), onTebStack ? 1 : 0,
            static_cast<unsigned long long>(here), flag);
        for (int i = 0; i < 64 && off > 0 && off < static_cast<int>(sizeof buf);
             ++i) {
            off += std::snprintf(buf + off, sizeof buf - off, " %llx",
                                 static_cast<unsigned long long>(slots[i]));
        }
        if (off > 0) {
            buf[off - 1 < static_cast<int>(sizeof buf) ? off - 1 : 0] = '\n';
            std::fwrite(buf, 1, static_cast<size_t>(off), stderr);
            std::fflush(stderr);
        }
    }
#endif
    std::fflush(stderr);
}

uint32_t FL_SYSV_ABI KernelCreateSema(Sema** out, const char* name, uint32_t /*attr*/,
                                      int32_t initCount, int32_t maxCount,
                                      const void* /*opt*/) {
    if (out == nullptr || name == nullptr || initCount < 0 || maxCount <= 0 ||
        initCount > maxCount) {
        return kErrorEinval;
    }
    *out = new Sema(name, initCount, maxCount);
    return 0;
}

uint32_t FL_SYSV_ABI KernelDeleteSema(Sema* sema) {
    if (sema == nullptr) return kErrorEinval;
    delete sema;
    return 0;
}

uint32_t FL_SYSV_ABI KernelSignalSema(Sema* sema, int32_t count) {
    if (sema == nullptr) return kErrorEinval;
    return sema->Signal(count);
}

uint32_t FL_SYSV_ABI KernelWaitSema(Sema* sema, int32_t need, const uint32_t* timeoutUs) {
    if (sema == nullptr) return kErrorEinval;
    return sema->Wait(need, timeoutUs);
}

uint32_t FL_SYSV_ABI KernelCreateEventFlag(EventFlag** out, const char* name,
                                           uint32_t /*attr*/, uint64_t initPattern,
                                           const void* /*opt*/) {
    if (out == nullptr || name == nullptr) return kErrorEinval;
    *out = new EventFlag(name, initPattern);
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lk(g_efTableM);
        g_efTable.insert(*out);
    }
#endif
    return 0;
}

uint32_t FL_SYSV_ABI KernelDeleteEventFlag(EventFlag* flag) {
    if (flag == nullptr) return kErrorEinval;
    if (!PlausibleEfHandle(flag)) {
        BounceBogusEf("DELETE", flag, _ReturnAddress());
        return kErrorEinval;
    }
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lk(g_efTableM);
        g_efTable.erase(flag);
    }
#endif
    delete flag;
    return 0;
}

uint32_t FL_SYSV_ABI KernelSetEventFlag(EventFlag* flag, uint64_t bits) {
    if (flag == nullptr) return kErrorEinval;
    if (!PlausibleEfHandle(flag)) {
        BounceBogusEf("SET", flag, _ReturnAddress());
        return kErrorEinval;
    }
    return flag->Set(bits);
}

uint32_t FL_SYSV_ABI KernelWaitEventFlag(EventFlag* flag, uint64_t pattern, uint32_t mode,
                                         uint64_t* result, const uint32_t* timeoutUs) {
    if (flag == nullptr) return kErrorEinval;
    if (!PlausibleEfHandle(flag)) {
        BounceBogusEf("WAIT", flag, _ReturnAddress());
        return kErrorEinval;
    }
    return flag->Wait(pattern, mode, result, timeoutUs);
}

}  // namespace

void InstallLibkernelSync(fl::nids::Registry* reg) {
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelCreateSema")}, &KernelCreateSema);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelDeleteSema")}, &KernelDeleteSema);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelSignalSema")}, &KernelSignalSema);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelWaitSema")}, &KernelWaitSema);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelCreateEventFlag")}, &KernelCreateEventFlag);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelDeleteEventFlag")}, &KernelDeleteEventFlag);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelSetEventFlag")}, &KernelSetEventFlag);
    reg->RegisterFn({"libkernel", "libkernel", nids::NidValue("sceKernelWaitEventFlag")}, &KernelWaitEventFlag);
}

}  // namespace fl::hle
