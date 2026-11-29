#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace fl::pkg {

// param.sfo metadata (LE "PSF" container — verified against the real
// param.sfo extracted from CUSA00575). Tiny key/value file.

struct SfoEntry {
    std::string key;
    uint16_t fmt = 0;            // 0x0404 = u32, 0x0204/0x0004 = utf8 (not null-terminated safe)
    std::vector<uint8_t> data;   // raw value bytes
    std::string AsString() const;  // trimmed at first NUL
    uint32_t AsU32() const;
};

struct Sfo {
    std::vector<SfoEntry> entries;
    const SfoEntry* Find(const std::string& key) const;
};

bool ParseSfo(std::span<const uint8_t> data, Sfo* out, std::string* err);

}  // namespace fl::pkg
