#include "host/tp_heal.h"

namespace fl::host {

bool IsFsPrefixedCode(const unsigned char* code, int maxScan) {
    for (int i = 0; i < maxScan; ++i) {
        const unsigned char b = code[i];
        if (b == 0x64) return true;  // FS segment prefix
        const bool isPrefix = (b >= 0x40 && b <= 0x4f) ||  // REX
                              b == 0x66 ||                  // operand size
                              b == 0xf2 || b == 0xf3;       // rep/repne
        if (!isPrefix) return false;
    }
    return false;
}

}  // namespace fl::host
