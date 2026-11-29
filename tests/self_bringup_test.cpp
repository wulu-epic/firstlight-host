// Tests for loader/self_bringup.h — SELF segment-chain mapping at exact
// guest vaddrs, low-address hole policy, and SCE import slot patching.
// Synthetic SELFs and dynlibdata only (Hard Rule 1).
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "elf/dynlib_import.h"
#include "elf/elf_image.h"
#include "fixtures/fixture_min.h"
#include "loader/self_bringup.h"
#include "nids/nid_derive.h"
#include "nids/tp_shim.h"
#include "test_harness.h"

namespace {

// Minimal FSELF wrapper: header + segment table + embedded ELF + blobs.
std::vector<uint8_t> WrapSelf(const std::vector<uint8_t>& elf,
                              const std::vector<std::pair<uint64_t, std::vector<uint8_t>>>& segs) {
    std::vector<uint8_t> out(0x20 + segs.size() * 0x20, 0);
    auto w32 = [&](size_t off, uint32_t v) {
        for (int i = 0; i < 4; ++i) out[off + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    auto w64 = [&](size_t off, uint64_t v) {
        w32(off, static_cast<uint32_t>(v));
        w32(off + 4, static_cast<uint32_t>(v >> 32));
    };
    w32(0x00, 0x1D3D154F);
    out[5] = 0x01;  // mode
    out[6] = 0x01;  // endian
    out[7] = 0x12;  // attributes
    w32(0x18, static_cast<uint32_t>(segs.size()));
    w32(0x1A, 0x22);
    const size_t elfOff = 0x20 + segs.size() * 0x20;
    size_t blobAt = elfOff + elf.size();
    for (size_t i = 0; i < segs.size(); ++i) {
        const size_t at = 0x20 + i * 0x20;
        w64(at, (segs[i].first << 20) | 4);  // id in flags bits, marked signed
        w64(at + 8, blobAt);
        w64(at + 16, segs[i].second.size());
        w64(at + 24, segs[i].second.size());
        blobAt += segs[i].second.size();
    }
    w32(0x10, static_cast<uint32_t>(blobAt));
    out.insert(out.end(), elf.begin(), elf.end());
    for (auto& [id, blob] : segs) out.insert(out.end(), blob.begin(), blob.end());
    return out;
}

std::vector<uint8_t> FixtureElfBytes() {
    return {kFixtureElf, kFixtureElf + kFixtureElfSize};
}

TEST(self_bringup_maps_loads_at_exact_vaddrs) {
    const auto elf = FixtureElfBytes();
    // LOAD[0]: fixture[0..0x2C0) via entry id 0; LOAD[1]: the rest, id 1.
    std::vector<uint8_t> seg0(elf.begin(), elf.begin() + kFixtureSeg0FileSize);
    std::vector<uint8_t> seg1(elf.begin() + kFixtureSeg0FileSize, elf.end());
    const auto self = WrapSelf(elf, {{0, seg0}, {1, seg1}});

    fl::mem::AddressSpace as;
    fl::nids::Registry reg;
    fl::nids::Worklist wl;
    fl::loader::SelfBringUpResult r;
    CHECK(fl::loader::BringUpSelf(self, as, reg, wl, &r));
    CHECK(r.ok);
    CHECK_EQ(r.entry, kFixtureEntry);
    CHECK_EQ(r.holes.size(), 0u);
    CHECK_EQ(wl.Count(), 0u);  // fixture has no SCE dynlibdata imports
    // Exact-address mapping: guest vaddr == host pointer (non-PIE contract).
    CHECK_EQ(reinterpret_cast<uint64_t>(as.Translate(kFixtureSeg0Vaddr)), kFixtureSeg0Vaddr);
}

TEST(self_bringup_low_address_hole_policy) {
    // LOAD at vaddr 0x4000 (below the 64KB platform floor): the head becomes
    // a recorded hole, the rest maps — never a silent relocation.
    auto elf = FixtureElfBytes();
    const uint64_t newVaddr = 0x4000;
    for (int i = 0; i < 8; ++i) elf[0x40 + 16 + i] = static_cast<uint8_t>(newVaddr >> (8 * i));
    // Grow memSize so the segment spans the floor: [0x4000, 0x14000).
    // (Width matters: a 32-bit literal shifted >31 is UB — use 64-bit.)
    for (int i = 0; i < 8; ++i) elf[0x40 + 40 + i] = static_cast<uint8_t>(uint64_t{0x10000} >> (8 * i));
    std::vector<uint8_t> seg0(elf.begin(), elf.begin() + kFixtureSeg0FileSize);
    std::vector<uint8_t> seg1(elf.begin() + kFixtureSeg0FileSize, elf.end());
    const auto self = WrapSelf(elf, {{0, seg0}, {1, seg1}});

    fl::mem::AddressSpace as;
    fl::nids::Registry reg;
    fl::nids::Worklist wl;
    fl::loader::SelfBringUpResult r;
    CHECK(fl::loader::BringUpSelf(self, as, reg, wl, &r));
    CHECK(r.ok);
    CHECK_EQ(r.holes.size(), 1u);
    CHECK_EQ(r.holes[0].first, 0x4000u);
    CHECK_EQ(r.holes[0].second, 0x10000u);
    CHECK(as.Translate(0x10000) != nullptr);
    CHECK(as.Translate(0x4000) == nullptr);  // honest hole
}

TEST(self_bringup_rejects_truncated_self) {
    std::vector<uint8_t> bad(0x30, 0);
    fl::mem::AddressSpace as;
    fl::nids::Registry reg;
    fl::nids::Worklist wl;
    fl::loader::SelfBringUpResult r;
    CHECK_FALSE(fl::loader::BringUpSelf(bad, as, reg, wl, &r));
    CHECK_FALSE(r.error.empty());
}

namespace {

// One-import dynlibdata: dynstr + 1 symbol + 1 PLT reloc.
std::vector<uint8_t> BuildOneImportBlob(const std::string& entryName, fl::elf::DynamicInfo* info,
                                        uint64_t slotOffset) {
    std::vector<uint8_t> blob(0x200, 0);
    const uint64_t strOff = 0x18;
    // Binary strings: std::string += "..\0" DROPS the NUL (strlen-based) —
    // append the terminator explicitly.
    std::string strs;
    strs.push_back('\0');                              // [0]
    const uint32_t modName = static_cast<uint32_t>(strs.size());
    strs += "modX";
    strs.push_back('\0');
    const uint32_t libName = static_cast<uint32_t>(strs.size());
    strs += "libY";
    strs.push_back('\0');
    const uint32_t entName = static_cast<uint32_t>(strs.size());
    strs += entryName;
    strs.push_back('\0');
    std::memcpy(blob.data() + strOff, strs.data(), strs.size());
    const uint64_t symOff = 0x100;
    uint8_t* sym = blob.data() + symOff;
    for (int i = 0; i < 4; ++i) sym[i] = static_cast<uint8_t>(entName >> (8 * i));
    sym[4] = (1 << 4) | 2;  // GLOBAL, FUN
    const uint64_t relOff = 0x120;
    uint8_t* rel = blob.data() + relOff;
    for (int i = 0; i < 8; ++i) rel[i] = static_cast<uint8_t>(slotOffset >> (8 * i));
    rel[8] = 7;  // rel_info low 32 = type (7 = JUMP_SLOT); high 32 = symbol 0
    info->strtab = strOff;
    info->strsz = strs.size();
    info->symtab = symOff;
    info->symtabsz = 24;
    info->syment = 24;
    info->jmprel = relOff;
    info->pltrelsz = 24;
    info->relaent = 24;
    info->neededModules.push_back({1, modName});   // module id == moduleChar + 1
    info->importLibs.push_back({1, libName});      // library id == libChar ('B' = 1)
    return blob;
}

void FL_SYSV_ABI typedStub(uint32_t) {}

}  // namespace

TEST(patch_sce_imports_writes_stub_addresses) {
    fl::elf::DynamicInfo info;
    const std::string entryName = fl::nids::DeriveNid("sceBootTestFn") + "#B#B"  /* lib first; modChar value == table id (VERIFIED packing) */;
    const auto blob = BuildOneImportBlob(entryName, &info, 0x500);
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x40000, 0x1000, fl::mem::Prot::ReadWriteExecute));
    fl::nids::Registry reg;
    const fl::nids::ImportKey key{"modX", "libY", fl::nids::NidValue("sceBootTestFn")};
    reg.RegisterFn(key, &typedStub);
    {
        fl::nids::NidEntryName e;
        CHECK(fl::nids::ParseNidEntryName(entryName, &e));
        CHECK_EQ(e.libIndex, 1);
        CHECK_EQ(e.moduleIndex, 1);  // char value == table id (VERIFIED packing)
        uint64_t nv = 0;
        CHECK(fl::nids::NidValueFrom11(e.nid, &nv));
        CHECK_EQ(nv, fl::nids::NidValue("sceBootTestFn"));
    }

    fl::nids::Worklist wl;
    std::vector<fl::nids::ImportKey> unresolved;
    std::string err;
    CHECK(fl::loader::PatchSceImports(info, blob, 0x40000, as, reg, wl, &unresolved, &err));
    CHECK_EQ(unresolved.size(), 0u);
    CHECK_EQ(wl.Count(), 0u);
    uint64_t slot = 0;
    std::memcpy(&slot, as.Translate(0x40000 + 0x500), 8);
    // The slot holds the TP-preserving shim of the stub (identity only on
    // hosts without FS-base control); Wrap is idempotent so the address
    // is stable and comparable.
    CHECK_EQ(slot, reinterpret_cast<uint64_t>(
                       fl::nids::TpShimPool::Wrap(reinterpret_cast<fl::nids::StubFn>(&typedStub))));
}

TEST(patch_sce_imports_records_unresolved_without_stubbing) {
    fl::elf::DynamicInfo info;
    const std::string entryName = fl::nids::DeriveNid("sceBootTestFn") + "#B#B"  /* lib first; modChar value == table id (VERIFIED packing) */;
    const auto blob = BuildOneImportBlob(entryName, &info, 0x500);
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x40000, 0x1000, fl::mem::Prot::ReadWriteExecute));
    fl::nids::Registry reg;  // nothing registered
    fl::nids::Worklist wl;
    std::vector<fl::nids::ImportKey> unresolved;
    std::string err;
    CHECK(fl::loader::PatchSceImports(info, blob, 0x40000, as, reg, wl, &unresolved, &err));
    CHECK_EQ(unresolved.size(), 1u);
    CHECK_EQ(unresolved[0].module, std::string("modX"));
    CHECK_EQ(unresolved[0].library, std::string("libY"));
    CHECK_EQ(wl.Count(), 1u);
    uint64_t slot = 0;
    std::memcpy(&slot, as.Translate(0x40000 + 0x500), 8);
    CHECK_EQ(slot, 0u);  // ADR-006: never silently stubbed
}

TEST(find_segment_for_resolves_shared_chain_ids) {
    // VERIFIED on the real eboot: several chain pieces can share one id
    // (signed metadata blobs); the data piece is the exact-size match.
    fl::elf::SelfImage self;
    fl::elf::SelfSegment meta;  // id 1, but only a 28 KiB metadata blob
    meta.flags = (1u << 20);
    meta.fileSize = 0x6de0;
    fl::elf::SelfSegment data;  // id 1, the real data piece
    data.flags = (1u << 20);
    data.fileSize = 0xdc268;
    self.segments = {meta, data};
    fl::elf::Phdr phdr;
    phdr.index = 1;
    phdr.fileSize = 0xdc268;
    const fl::elf::SelfSegment* got = fl::loader::FindSegmentFor(self, phdr);
    CHECK(got != nullptr);
    CHECK_EQ(static_cast<unsigned long long>(got->fileSize), 0xdc268ull);

    // No exact match: the largest fitting piece wins.
    phdr.fileSize = 0x6de0 + 0x100;
    got = fl::loader::FindSegmentFor(self, phdr);
    CHECK(got != nullptr);
    CHECK_EQ(static_cast<unsigned long long>(got->fileSize), 0x6de0ull);

    // Nothing fits: honest nullptr.
    phdr.fileSize = 0x1000;
    CHECK(fl::loader::FindSegmentFor(self, phdr) == nullptr);
}

}  // namespace
