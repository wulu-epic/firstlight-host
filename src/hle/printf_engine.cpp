#include "hle/printf_engine.h"

#include "printf.h"  /* vendored shadPS4 engine, third_party/shad_printf */

namespace fl::hle {

int SysvFormat(char* buf, size_t n, const char* fmt, SysvVaList* va) {
    if (buf == nullptr) n = 0;
    return Libraries::LibcInternal::_vsnprintf(Libraries::LibcInternal::_out_buffer, buf,
                                               fmt, va);
}

}  // namespace fl::hle
