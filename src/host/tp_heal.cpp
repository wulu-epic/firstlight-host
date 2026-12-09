#include "host/tp_heal.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
// E113 / G7 law: no diag or heal path may raise. The crash filter calls
// IsFsPrefixedCode with the FAULTING thread's rip, which can be a
// corrupted (torn) code pointer whose page is unmapped - observed live
// as 0x00007ffcffffffff (g7_f): the unguarded byte scan faulted INSIDE
// the vectored filter, the nested exception killed the report path and
// the process, and the original fault was never reported. All cross-
// address reads go through ReadProcessMemory on the current process,
// which returns FALSE for unmapped pages instead of raising.
namespace fl::host {

bool IsFsPrefixedCode(const unsigned char* code, int maxScan) {
    for (int i = 0; i < maxScan; ++i) {
        unsigned char b = 0;
        SIZE_T got = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), code + i, &b, 1, &got) ||
            got != 1) {
            return false;  // unreadable byte: not an fs-prefixed site
        }
        if (b == 0x64) return true;  // FS segment prefix
        const bool isPrefix = (b >= 0x40 && b <= 0x4f) ||  // REX
                              b == 0x66 ||                  // operand size
                              b == 0xf2 || b == 0xf3;       // rep/repne
        if (!isPrefix) return false;
    }
    return false;
}

}  // namespace fl::host
#endif
