#include "test_harness.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Crash-context diagnostic (permanent): a test crash prints the faulting
// test's name and the exception context to stderr before the normal
// crash path. Without it a segfault under CTest loses the buffered
// context and the flake is undiagnosable (skill §7: instrument for
// truth - a failure must report its observed values).
namespace {
const char* g_currentTest = "(none)";

LONG WINAPI TestCrashFilter(EXCEPTION_POINTERS* ex) {
    const DWORD code = ex->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_BREAKPOINT) return EXCEPTION_CONTINUE_SEARCH;
    // Severity filter: only error-class codes (0xC...) are crash
    // candidates. The NVIDIA shader compiler raises informational
    // DBG_TERMINATE_THREAD breakpoints (0x40010006) when its worker
    // threads exit during vkCreateShaderModule; logging those as
    // crash candidates buried the real signal (g4 slice 6 FACT).
    if (code < 0xC0000000u) return EXCEPTION_CONTINUE_SEARCH;
    std::fprintf(stderr,
                 "\n[test-crash] in %s: code=0x%08lx addr=%p rip=%p rsp=%p\n",
                 g_currentTest, code,
                 ex->ExceptionRecord->ExceptionAddress,
                 reinterpret_cast<void*>(ex->ContextRecord->Rip),
                 reinterpret_cast<void*>(ex->ContextRecord->Rsp));
    std::fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;  // the normal crash path follows
}
}  // namespace
#endif

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // survive crashes with output intact
#ifdef _WIN32
    AddVectoredExceptionHandler(1, &TestCrashFilter);
#endif
    int count = 0;
    const char* filter = std::getenv("FL_TEST_FILTER");
    for (const auto& [name, fn] : fl::test::all()) {
        if (filter && *filter && std::strstr(name, filter) == nullptr) continue;
        ++count;
#ifdef _WIN32
        g_currentTest = name;
#endif
        std::printf("[ RUN  ] %s\n", name);
        fn();
        std::printf("[  OK  ] %s\n", name);
    }
    std::printf("%d tests passed\n", count);
    return 0;
}
