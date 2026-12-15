// PSARC archive reader - see psarc.cpp for the pinned format.
// Pure logic over a borrowed buffer; zero game data required.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace fl::hle {

class PsarcReader {
public:
    // Parses the archive header + toc from a borrowed buffer (the caller
    // keeps it alive). False for wrong magic, truncated toc, or a manifest
    // that does not decompress.
    bool Parse(const uint8_t* data, size_t len);

    size_t EntryCount() const { return entries_.size(); }
    const std::string& Manifest() const { return manifest_; }

    // Resolves a manifest name (e.g. "/dialogue/splash_america.wem") to its
    // entry index via the manifest's '\n' ordering. False on a miss.
    bool FindEntry(const std::string& name, size_t* index) const;

    // Decompresses entry `index` into *out (the manifest = entry 0).
    bool ReadEntry(size_t index, std::vector<uint8_t>* out) const;

private:
    struct Entry {
        uint32_t firstBlock = 0;
        uint64_t size = 0;
        uint64_t offset = 0;
    };
    const uint8_t* data_ = nullptr;
    size_t dataLen_ = 0;
    uint32_t blockLen_ = 0;
    std::vector<Entry> entries_;
    std::vector<uint16_t> blocks_;
    std::vector<uint8_t> manifestBuf_;
    std::string manifest_;
};

// The engine's archive mount root, derived from the archive's own manifest
// shape (the engine volume table: InArchive roots /in_archive for the
// dialogue VO archives, /in_archive/scrubber for the numeric-id scrubber
// wems). Empty for unrecognized shapes - the caller logs that honestly.
std::string PsarcMountRootForManifest(const std::string& firstEntryName);

}  // namespace fl::hle
