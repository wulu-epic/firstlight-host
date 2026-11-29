// Tests for elf/dynlib_import.h — DYNAMIC tag parsing + import collection
// over synthetic dynlibdata blobs (real-shape layouts, zero game data).
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "elf/dynlib_import.h"
#include "test_harness.h"

namespace {

using fl::elf::CollectImports;
using fl::elf::DynamicInfo;
using fl::elf::FindImportBySlot;
using fl::elf::ImportRecord;
using fl::elf::ParseDynamic;

void W64(std::vector<uint8_t>& b, size_t off, uint64_t v) {
    for (int i = 0; i < 8; ++i) b[off + i] = static_cast<uint8_t>(v >> (8 * i));
}
void W32(std::vector<uint8_t>& b, size_t off, uint32_t v) {
    for (int i = 0; i < 4; ++i) b[off + i] = static_cast<uint8_t>(v >> (8 * i));
}

std::vector<uint8_t> TagTable(const std::vector<std::pair<uint64_t, uint64_t>>& tags,
                              bool terminated = true) {
    std::vector<uint8_t> b((tags.size() + (terminated ? 1 : 0)) * 16, 0);
    for (size_t i = 0; i < tags.size(); ++i) {
        W64(b, i * 16, tags[i].first);
        W64(b, i * 16 + 8, tags[i].second);
    }
    return b;  // DT_NULL is the zero-filled tail when terminated
}

struct SynthSym {
    std::string name;
    uint8_t bind = 1, type = 2;  // GLOBAL, FUN
};

// Real-shape blob: pad | dynstr | dynsym | jmprel | rela.
struct SynthDynlib {
    std::vector<uint8_t> bytes;
    DynamicInfo info;

    void Build(const std::vector<std::string>& strtab, const std::vector<SynthSym>& syms,
               const std::vector<std::pair<uint32_t, uint32_t>>& jmprels,
               const std::vector<std::pair<uint32_t, uint32_t>>& relas) {
        const uint64_t strOff = 0x18;
        uint64_t strSize = 0;
        for (auto& s : strtab) strSize += s.size() + 1;
        const uint64_t symOff = strOff + strSize;
        const uint64_t jmpOff = symOff + syms.size() * 24;
        const uint64_t relaOff = jmpOff + jmprels.size() * 24;
        bytes.assign(relaOff + relas.size() * 24, 0);
        uint64_t at = strOff;
        std::vector<uint32_t> nameOffs;
        for (auto& s : strtab) {
            nameOffs.push_back(static_cast<uint32_t>(at - strOff));
            std::memcpy(bytes.data() + at, s.c_str(), s.size() + 1);
            at += s.size() + 1;
        }
        for (size_t i = 0; i < syms.size(); ++i) {
            const size_t o = symOff + i * 24;
            W32(bytes, o, nameOffs[i]);
            bytes[o + 4] = static_cast<uint8_t>((syms[i].bind << 4) | syms[i].type);
            W32(bytes, o + 6, 0);
        }
        auto putRel = [&](size_t o, uint32_t symIdx, uint32_t type) {
            W64(bytes, o, 0x1000 + o);  // rel_offset unique per reloc
            W64(bytes, o + 8, (static_cast<uint64_t>(symIdx) << 32) | type);
        };
        for (size_t i = 0; i < jmprels.size(); ++i)
            putRel(jmpOff + i * 24, jmprels[i].first, jmprels[i].second);
        for (size_t i = 0; i < relas.size(); ++i)
            putRel(relaOff + i * 24, relas[i].first, relas[i].second);
        info.strtab = strOff;
        info.strsz = strSize;
        info.symtab = symOff;
        info.symtabsz = syms.size() * 24;
        info.syment = 24;
        info.jmprel = jmpOff;
        info.pltrelsz = jmprels.size() * 24;
        info.rela = relaOff;
        info.relasz = relas.size() * 24;
        info.relaent = 24;
    }
};

TEST(dyn_parse_dynamic_tags) {
    const auto b = TagTable({{0x61000035, 0x18},
                            {0x61000037, 0x2471},
                            {0x61000039, 0x2490},
                            {0x6100003b, 24},
                            {0x6100003f, 0x3000},
                            {0x61000015, (0xAAull << 48) | 0xAAA},
                            {0x61000015, (0xBBull << 48) | 0xBBB},
                            {0x61000019, 9},
                            {0x6100000f, (0xCCull << 48) | 0xCCC},
                            {0x12345678, 0xDEAD},  // unknown tag tolerated
                            {0x6100000d, 0x10100000489}});
    DynamicInfo info;
    std::string err;
    CHECK(ParseDynamic(b, &info, &err));
    CHECK_EQ(info.strtab, 0x18u);
    CHECK_EQ(info.strsz, 0x2471u);
    CHECK_EQ(info.symtab, 0x2490u);
    CHECK_EQ(info.syment, 24u);
    CHECK_EQ(info.symtabsz, 0x3000u);
    CHECK_EQ(info.importLibs.size(), 2u);
    CHECK_EQ(info.importLibs[1].id, 0xBBu);   // (id << 48) | nameOff
    CHECK_EQ(info.importLibs[1].nameOff, 0xBBBu);
    CHECK_EQ(info.importLibs[0].id, 0xAAu);
    CHECK_EQ(info.importLibAttrs.size(), 1u);
    CHECK_EQ(info.neededModules.size(), 1u);
    CHECK_EQ(info.neededModules[0].id, 0xCCu);
    CHECK_EQ(info.moduleInfo, 0x10100000489ull);
    CHECK_EQ(info.tagCount, 11u);
}

TEST(dyn_parse_stops_at_null) {
    const auto b = TagTable({{0x61000035, 1}, {0, 0}, {0x61000037, 999}});
    DynamicInfo info;
    std::string err;
    CHECK(ParseDynamic(b, &info, &err));
    CHECK_EQ(info.strtab, 1u);
    CHECK_EQ(info.strsz, 0u);  // tag after DT_NULL ignored
}

TEST(dyn_parse_rejects_unterminated) {
    std::vector<uint8_t> b(16, 0x11);  // no zero tag anywhere
    DynamicInfo info;
    std::string err;
    CHECK_FALSE(ParseDynamic(b, &info, &err));
    CHECK_FALSE(err.empty());
}

TEST(dyn_collect_imports) {
    SynthDynlib d;
    d.Build({"", "Ou3iL1abvng#g#T", "Q3VBxCXhUHs#h#h"},
            {{"", 0, 1},                    // LOCAL -> internal, skipped
             {"Ou3iL1abvng#g#T", 1, 2},     // GLOBAL FUN -> import
             {"Q3VBxCXhUHs#h#h", 2, 1}},    // WEAK OBJ -> import
            {{0, 8},                        // RELATIVE -> skipped
             {1, 7},                        // JUMP_SLOT -> import
             {2, 6}},                       // GLOB_DAT -> import
            {{2, 1}});                      // R_X86_64_64 -> import
    std::vector<ImportRecord> recs;
    std::string err;
    CHECK(CollectImports(d.info, d.bytes, &recs, &err));
    CHECK_EQ(recs.size(), 3u);
    CHECK_EQ(recs[0].name, std::string("Ou3iL1abvng#g#T"));
    CHECK_EQ(recs[0].relocType, 7u);
    CHECK_EQ(recs[0].symType, 2u);
    CHECK_EQ(recs[1].name, std::string("Q3VBxCXhUHs#h#h"));
    CHECK_EQ(recs[1].relocType, 6u);
    CHECK_EQ(recs[1].bind, 2u);
    CHECK_EQ(recs[2].relocType, 1u);
}

TEST(dyn_collect_rejects_bad_sym_index) {
    SynthDynlib d;
    d.Build({"", "abc"}, {{"abc", 1, 2}}, {{99, 7}}, {});
    std::vector<ImportRecord> recs;
    std::string err;
    CHECK_FALSE(CollectImports(d.info, d.bytes, &recs, &err));
    CHECK_FALSE(err.empty());
}

TEST(dyn_collect_rejects_bad_name_offset) {
    SynthDynlib d;
    d.Build({"", "abc"}, {{"abc", 1, 2}}, {{1, 7}}, {});
    d.info.strsz = 2;  // "abc" name no longer fits the string table
    std::vector<ImportRecord> recs;
    std::string err;
    CHECK_FALSE(CollectImports(d.info, d.bytes, &recs, &err));
    CHECK_FALSE(err.empty());
}

TEST(dyn_collect_rejects_table_past_blob) {
    SynthDynlib d;
    d.Build({"", "abc"}, {{"abc", 1, 2}}, {{0, 7}}, {});
    d.info.jmprel = d.bytes.size() + 1;
    std::vector<ImportRecord> recs;
    std::string err;
    CHECK_FALSE(CollectImports(d.info, d.bytes, &recs, &err));
    CHECK_FALSE(err.empty());
}

TEST(dyn_find_import_by_slot_matches_exact_offset) {
    std::vector<ImportRecord> recs(2);
    recs[0].relOffset = 0xE97000;
    recs[1].relOffset = 0xE98008;
    const ImportRecord* hit = FindImportBySlot(recs, 0xE98008);
    CHECK(hit == &recs[1]);
    CHECK(FindImportBySlot(recs, 0xE97000) == &recs[0]);
}

TEST(dyn_find_import_by_slot_miss_returns_null) {
    std::vector<ImportRecord> recs(1);
    recs[0].relOffset = 0xE97000;
    CHECK(FindImportBySlot(recs, 0xdeadbeef) == nullptr);
    CHECK(FindImportBySlot({}, 0xE97000) == nullptr);
}

}  // namespace
