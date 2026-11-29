#pragma once
#include <cstdint>
#include <span>
#include <string>

namespace fl::pfs {

// Raw DEFLATE (RFC 1951, no zlib/gzip header) inflate — PFSC v2 chunks are
// "2-byte header + raw deflate" (docs/formats.md). Thin wrapper over puff
// (third_party/puff, zlib license).
//
// Inflates `src` into `dst`; on success *produced is the byte count
// (<= dst.size()) and the function returns true. Fails (false + *err) on
// invalid streams, truncated streams, or output larger than dst.
bool InflateRaw(std::span<const uint8_t> src, std::span<uint8_t> dst, size_t* produced,
                std::string* err);

}  // namespace fl::pfs
