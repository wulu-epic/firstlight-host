// SCE data-relocation application tests: R_X86_64_RELATIVE rebasing,
// DTPMOD64, symbol-reloc skipping, and honest failures (ADR-006).
#include <array>
#include <cstring>

#include "elf/dynlib_import.h"
#include "loader/sce_relocs.h"
#include "mem/address_space.h"
#include "test_harness.h"

namespace {

// Dynlibdata blob with one RELA table at offset 0x100.
std::vector<uint8_t> BuildBlob(const std::vector<std::array<int64_t, 3>>& entries,
                               uint32_t type) {
    std::vector<uint8_t> blob(0x100 + entries.size() * 24, 0);
    for (size_t i = 0; i < entries.size(); ++i) {
        uint8_t* e = blob.data() + 0x100 + i * 24;
        const uint64_t off = static_cast<uint64_t>(entries[i][0]);
        const uint64_t infoBits = static_cast<uint64_t>(type);
        const int64_t addend = entries[i][2];
        std::memcpy(e, &off, 8);
        std::memcpy(e + 8, &infoBits, 8);
        std::memcpy(e + 16, &addend, 8);
    }
    return blob;
}

fl::elf::DynamicInfo Info(size_t entryCount) {
    fl::elf::DynamicInfo info;
    info.rela = 0x100;
    info.relasz = entryCount * 24;
    info.relaent = 24;
    return info;
}

uint64_t ReadU64(fl::mem::AddressSpace& as, uint64_t vaddr) {
    uint64_t v = 0;
    std::memcpy(&v, as.Translate(vaddr), 8);
    return v;
}

}  // namespace

TEST(sce_relocs_relative_rebases_addends) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x10000, 0x2000, fl::mem::Prot::ReadWrite));
    const auto blob = BuildBlob({{0x1000, 0, 0xabc0}, {0x1008, 0, 0x40}}, 8);
    std::string err;
    CHECK(fl::loader::ApplySceRelocs(Info(2), blob, as, 0x10000, &err));
    CHECK_EQ(ReadU64(as, 0x11000), 0x1abc0ull);  // bias + addend
    CHECK_EQ(ReadU64(as, 0x11008), 0x10040ull);
}

TEST(sce_relocs_dtpmod64_writes_module_id) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x20000, 0x1000, fl::mem::Prot::ReadWrite));
    const auto blob = BuildBlob({{0x200, 0, 0}}, 16);
    std::string err;
    CHECK(fl::loader::ApplySceRelocs(Info(1), blob, as, 0x20000, &err));
    CHECK_EQ(ReadU64(as, 0x20200), 1ull);  // single-module process
}

TEST(sce_relocs_skip_symbol_relocs) {
    // 1/6/7 target import slots: PatchSceImports applies those.
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x30000, 0x1000, fl::mem::Prot::ReadWrite));
    for (uint32_t type : {1u, 6u, 7u}) {
        const auto blob = BuildBlob({{0x200, 0, 0x99}}, type);
        std::string err;
        CHECK(fl::loader::ApplySceRelocs(Info(1), blob, as, 0x30000, &err));
        CHECK_EQ(ReadU64(as, 0x30200), 0ull);  // untouched
    }
}

TEST(sce_relocs_unknown_type_fails_with_observed_value) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x40000, 0x1000, fl::mem::Prot::ReadWrite));
    const auto blob = BuildBlob({{0x200, 0, 0}}, 17);
    std::string err;
    CHECK(!fl::loader::ApplySceRelocs(Info(1), blob, as, 0x40000, &err));
    CHECK(err.find("17") != std::string::npos);  // observed type in the error
}

TEST(sce_relocs_bounds_checked) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x50000, 0x1000, fl::mem::Prot::ReadWrite));
    const auto blob = BuildBlob({{0x200, 0, 0}}, 8);
    std::string err;
    // Target beyond the committed mapping: honest failure naming the target.
    CHECK(!fl::loader::ApplySceRelocs(Info(1), blob, as, 0x60000, &err));
    CHECK(err.find("0x60200") != std::string::npos);
    // Table beyond the blob: corruption.
    err.clear();
    fl::elf::DynamicInfo bad = Info(1);
    bad.rela = blob.size();
    CHECK(!fl::loader::ApplySceRelocs(bad, blob, as, 0x50000, &err));
}
