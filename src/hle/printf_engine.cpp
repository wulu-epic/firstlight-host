#include "hle/printf_engine.h"

#include <cstddef>

#include "printf.h"  /* vendored shadPS4 engine, third_party/shad_printf */

namespace fl::hle {
namespace {

// Bounded output (session 29, E50): the vendored engine's _vsnprintf
// formats with maxlen=(size_t)-1 (unbounded) and has no bounded
// variant, so SysvFormat enforces its own cap by routing through the
// engine's _out_fct mode: every formatted character goes to this
// wrapper, which stores at most cap-1 characters and still counts them
// all (C99 snprintf semantics: return the untruncated length). Without
// the cap a long format smashed the calling stub's stack frames,
// including the saved `out` callback slot inside the engine's own
// _ntoa_format frame - the next callback jump then went through
// garbage (boot_29d crash under `call rax`).
struct BoundedOut {
    char* buf;
    size_t cap;
    size_t count = 0;
};

void BoundedFct(char character, void* arg) {
    if (character == '\0') return;  // engine terminator: SysvFormat NUL-terminates
    auto* b = static_cast<BoundedOut*>(arg);
    if (b->buf != nullptr && b->count + 1 < b->cap) {
        b->buf[b->count] = character;
    }
    ++b->count;
}

}  // namespace

int SysvFormat(char* buf, size_t n, const char* fmt, SysvVaList* va) {
    BoundedOut b{buf, n, 0};
    Libraries::LibcInternal::out_fct_wrap_type wrap{&BoundedFct, &b};
    Libraries::LibcInternal::_vsnprintf(Libraries::LibcInternal::_out_fct,
                                        reinterpret_cast<char*>(&wrap), fmt, va);
    if (buf != nullptr && n != 0) {
        const size_t end = b.count < n ? b.count : n - 1;
        buf[end] = '\0';
    }
    return static_cast<int>(b.count);
}

}  // namespace fl::hle
