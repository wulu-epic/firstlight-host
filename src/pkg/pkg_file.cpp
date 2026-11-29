#include "pkg/pkg_file.h"

#include <cstring>

namespace fl::pkg {
namespace {

constexpr size_t kHeaderSize = 0x80;
constexpr size_t kEntrySize = 0x20;

uint32_t ReadBE32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | p[3];
}
uint64_t ReadBE64(const uint8_t* p) {
    return (static_cast<uint64_t>(ReadBE32(p)) << 32) | ReadBE32(p + 4);
}

bool Fail(std::string* err, const char* msg) {
    if (err != nullptr) *err = msg;
    return false;
}

bool ParseEntry(const uint8_t* raw, Entry* e) {
    e->id = ReadBE32(raw);
    e->nameOff = ReadBE32(raw + 4);
    e->flags1 = ReadBE32(raw + 8);
    e->flags2 = ReadBE32(raw + 12);
    e->offset = ReadBE32(raw + 16);
    e->size = ReadBE32(raw + 20);
    return true;
}

}  // namespace

bool ParsePkg(const BlobSource& src, Header* header, std::vector<Entry>* entries,
              std::string* err) {
    if (header == nullptr || entries == nullptr) return Fail(err, "null output");
    if (src.Size() < kHeaderSize) return Fail(err, "file smaller than PKG header");

    uint8_t raw[kHeaderSize];
    if (!src.ReadAt(0, raw)) return Fail(err, "header read failed");
    if (std::memcmp(raw, "\x7f""CNT", 4) != 0) return Fail(err, "bad PKG magic");

    Header h;
    h.type = ReadBE32(raw + 0x04);
    h.fileCount = ReadBE32(raw + 0x0C);
    h.entryCount = ReadBE32(raw + 0x10);
    h.tableOffset = ReadBE32(raw + 0x18);
    h.entryDataSize = ReadBE32(raw + 0x1C);
    h.bodyOffset = ReadBE64(raw + 0x20);
    h.bodySize = ReadBE64(raw + 0x28);
    h.contentId.assign(reinterpret_cast<const char*>(raw + 0x40), 0x24);

    if (h.entryCount == 0 || h.entryCount > 4096) return Fail(err, "implausible entry count");
    const uint64_t tableBytes = static_cast<uint64_t>(h.entryCount) * kEntrySize;
    if (tableBytes > src.Size() || h.tableOffset > src.Size() - tableBytes)
        return Fail(err, "entry table out of range");

    std::vector<uint8_t> table;
    if (!src.ReadAtVec(h.tableOffset, tableBytes, &table)) return Fail(err, "entry table read failed");

    std::vector<Entry> out;
    out.reserve(h.entryCount);
    size_t nameTableIdx = out.max_size();  // none
    for (uint32_t i = 0; i < h.entryCount; ++i) {
        Entry e;
        ParseEntry(table.data() + i * kEntrySize, &e);
        if (e.offset > src.Size() || e.size > src.Size() - e.offset) {
            // A range beyond EOF is corrupt input (verified layout allows
            // entries anywhere inside the file, nowhere outside).
            return Fail(err, "entry data range out of bounds");
        }
        if (e.id == kEntryIdNameTable) nameTableIdx = out.size();
        out.push_back(e);
    }

    if (nameTableIdx < out.size()) {
        const Entry& nameTableEntry = out[nameTableIdx];
        std::vector<uint8_t> names;
        if (src.ReadAtVec(nameTableEntry.offset, nameTableEntry.size, &names)) {
            for (size_t i = 0; i < out.size(); ++i) {
                Entry& e = out[i];
                if (i == nameTableIdx || e.nameOff >= names.size()) continue;
                const char* s = reinterpret_cast<const char*>(names.data() + e.nameOff);
                const size_t maxLen = names.size() - e.nameOff;
                const size_t len = ::strnlen(s, maxLen);
                if (len < maxLen) e.name.assign(s, len);
            }
        }
    }

    *header = std::move(h);
    *entries = std::move(out);
    return true;
}

bool ReadEntry(const BlobSource& src, const Entry& e, std::vector<uint8_t>* out,
               std::string* err) {
    if (!src.ReadAtVec(e.offset, e.size, out)) return Fail(err, "entry read failed");
    return true;
}

}  // namespace fl::pkg
