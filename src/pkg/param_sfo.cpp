#include "pkg/param_sfo.h"

#include <cstring>

namespace fl::pkg {
namespace {

constexpr size_t kSfoHeaderSize = 0x14;
constexpr size_t kSfoIndexSize = 0x10;

uint16_t ReadLE16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t ReadLE32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

bool Fail(std::string* err, const char* msg) {
    if (err != nullptr) *err = msg;
    return false;
}

}  // namespace

std::string SfoEntry::AsString() const {
    size_t n = 0;
    while (n < data.size() && data[n] != 0) ++n;
    return std::string(reinterpret_cast<const char*>(data.data()), n);
}

uint32_t SfoEntry::AsU32() const {
    return data.size() >= 4 ? ReadLE32(data.data()) : 0;
}

const SfoEntry* Sfo::Find(const std::string& key) const {
    for (const auto& e : entries) {
        if (e.key == key) return &e;
    }
    return nullptr;
}

bool ParseSfo(std::span<const uint8_t> data, Sfo* out, std::string* err) {
    if (out == nullptr) return Fail(err, "null output");
    if (data.size() < kSfoHeaderSize) return Fail(err, "file smaller than SFO header");
    if (std::memcmp(data.data(), "\x00PSF", 4) != 0) return Fail(err, "bad SFO magic");

    const uint32_t keyTableStart = ReadLE32(data.data() + 0x08);
    const uint32_t dataTableStart = ReadLE32(data.data() + 0x0C);
    const uint32_t count = ReadLE32(data.data() + 0x10);
    if (count > 256) return Fail(err, "implausible SFO entry count");

    Sfo sfo;
    for (uint32_t i = 0; i < count; ++i) {
        const size_t idx = kSfoHeaderSize + i * kSfoIndexSize;
        if (idx + kSfoIndexSize > data.size()) return Fail(err, "SFO index out of range");
        const uint8_t* raw = data.data() + idx;
        SfoEntry e;
        e.fmt = ReadLE16(raw + 2);
        const uint16_t keyOff = ReadLE16(raw);
        const uint32_t dataLen = ReadLE32(raw + 4);
        const uint32_t dataOff = ReadLE32(raw + 12);

        if (keyOff >= data.size()) return Fail(err, "SFO key offset out of range");
        // key_off is relative to key_table_start (verified against the real
        // CUSA00575 param.sfo once extracted; standard PSF semantics).
        const uint64_t keyAbs = static_cast<uint64_t>(keyTableStart) + keyOff;
        if (keyAbs >= data.size()) return Fail(err, "SFO key range out of range");
        const char* keyPtr = reinterpret_cast<const char*>(data.data() + keyAbs);
        e.key.assign(keyPtr, ::strnlen(keyPtr, data.size() - keyAbs));

        const uint64_t abs = static_cast<uint64_t>(dataTableStart) + dataOff;
        if (abs > data.size() || dataLen > data.size() - abs)
            return Fail(err, "SFO data range out of range");
        e.data.assign(data.begin() + abs, data.begin() + abs + dataLen);
        sfo.entries.push_back(std::move(e));
    }
    *out = std::move(sfo);
    return true;
}

}  // namespace fl::pkg
