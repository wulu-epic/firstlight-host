#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "nids/import_registry.h"

namespace fl::nids {

// Records imports the runtime could not resolve. The JSON output is the
// project's master HLE task list (docs/worklists/README.md): every entry is
// a library function to implement. Dedupes by ImportKey, counts hits, keeps
// first/last caller RIP. Byte offsets and hashes only — no game data.
class Worklist {
public:
    void Record(const ImportKey& key, uint64_t callerRip);
    size_t Count() const;
    bool WriteJson(const std::string& path) const;

    struct Entry {
        ImportKey key;
        uint64_t hits = 0;
        uint64_t firstRip = 0;
        uint64_t lastRip = 0;
    };
    std::vector<Entry> Entries() const;  // sorted by key

private:
    std::map<ImportKey, Entry> entries_;
};

}  // namespace fl::nids
