#pragma once
#ifdef _WIN32
#include <windows.h>
#include <cstdio>
#include "loader/tls_template.h"
#include "host/tp.h"

namespace fl::opdeliver {
struct WindowsThreadEntry {
    fl::loader::SpawnedEntry entry;
    void* arg;
};

inline LONG ReportWindowsThreadFault(EXCEPTION_POINTERS* ex) {
    fl::host::HostFsScope hostFs;
    const auto* c = ex->ContextRecord;
    std::fprintf(stderr, "fl: [thread-fault] code=0x%08lx rip=0x%llx rsp=0x%llx rcx=0x%llx rdi=0x%llx addr=0x%llx\n",
                 ex->ExceptionRecord->ExceptionCode,
                 (unsigned long long)c->Rip, (unsigned long long)c->Rsp,
                 (unsigned long long)c->Rcx, (unsigned long long)c->Rdi,
                 ex->ExceptionRecord->NumberParameters > 1 ?
                     (unsigned long long)ex->ExceptionRecord->ExceptionInformation[1] : 0ull);
    std::fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}

inline DWORD WINAPI RunWindowsThreadEntry(void* raw) {
    auto* ctx = static_cast<WindowsThreadEntry*>(raw);
    const auto entry = ctx->entry;
    void* arg = ctx->arg;
    delete ctx;
    __try {
        entry(arg);  // Compiler bridges the Windows and SysV calling conventions.
    } __except (ReportWindowsThreadFault(GetExceptionInformation())) {
    }
    return 0;
}
}  // namespace fl::opdeliver
#endif
