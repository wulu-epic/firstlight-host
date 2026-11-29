#include "pfs/inflate_raw.h"

extern "C" {
#include "puff.h"
}

namespace fl::pfs {

bool InflateRaw(std::span<const uint8_t> src, std::span<uint8_t> dst, size_t* produced,
                std::string* err) {
    *produced = 0;
    unsigned long dstLen = static_cast<unsigned long>(dst.size());
    unsigned long srcLen = static_cast<unsigned long>(src.size());
    // puff() is C89: no exceptions, no allocation (< 2K stack). Returns
    // 0 = success, 1 = output space exhausted, 2 = input did not
    // terminate, negative = invalid deflate data.
    const int rc = puff(dst.data(), &dstLen, src.data(), &srcLen);
    if (rc == 1) {
        *err = "deflate output larger than buffer";
        return false;
    }
    if (rc == 2) {
        *err = "deflate stream truncated";
        return false;
    }
    if (rc != 0) {
        *err = "invalid deflate stream";
        return false;
    }
    *produced = static_cast<size_t>(dstLen);
    return true;
}

}  // namespace fl::pfs
