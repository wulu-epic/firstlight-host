#include "test_harness.h"

#include <vector>

#include "mem/address_space.h"

TEST(address_space_commit_and_translate) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x10000, 0x1000, fl::mem::Prot::ReadWriteExecute));
    CHECK(as.Translate(0x10000) != nullptr);
    CHECK(as.Translate(0x10fff) != nullptr);
    CHECK(as.Translate(0x11000) == nullptr);  // one past the end
    CHECK_EQ(as.Size(), 0x1000u);
}

TEST(address_space_refuses_overlap) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x10000, 0x1000, fl::mem::Prot::ReadWrite));
    CHECK(!as.Commit(0x10800, 0x1000, fl::mem::Prot::ReadWrite));  // inside
    CHECK(!as.Commit(0x0f800, 0x1000, fl::mem::Prot::ReadWrite));  // straddles start
    CHECK(!as.Commit(0x10000, 0x1000, fl::mem::Prot::ReadWrite));  // identical
    CHECK(as.Commit(0x11000, 0x1000, fl::mem::Prot::ReadWrite));   // adjacent ok
    CHECK_EQ(as.Size(), 0x2000u);
}

TEST(address_space_write_bytes_roundtrip) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x10000, 0x1000, fl::mem::Prot::ReadWriteExecute));
    const uint8_t buf[4] = {1, 2, 3, 4};
    CHECK(as.WriteBytes(0x10002, buf));
    CHECK_EQ(*as.Translate(0x10002), 1);
    CHECK_EQ(*as.Translate(0x10005), 4);
    CHECK(!as.WriteBytes(0x10ffe, buf));  // overruns mapping
    CHECK(!as.WriteBytes(0x90000, buf));  // unmapped
}

TEST(address_space_rounds_to_pages) {
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x10000, 0x1, fl::mem::Prot::ReadWrite));
    CHECK_EQ(as.Size(), 0x1000u);
}

TEST(address_space_rejects_degenerate_requests) {
    fl::mem::AddressSpace as;
    CHECK(!as.Commit(0x10000, 0, fl::mem::Prot::ReadWrite));
    CHECK(!as.Commit(UINT64_MAX - 0x100, 0x10000, fl::mem::Prot::ReadWrite));  // overflow
}

TEST(address_space_executes_host_code) {
    // The loader runs game code directly; verify executable pages actually
    // execute on this host (x86-64: mov eax, 42; ret).
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x10000, 0x10, fl::mem::Prot::ReadWriteExecute));
    const uint8_t code[] = {0xB8, 0x2A, 0x00, 0x00, 0x00, 0xC3};
    CHECK(as.WriteBytes(0x10000, code));
    auto fn = reinterpret_cast<int (*)()>(as.Translate(0x10000));
    CHECK_EQ(fn(), 42);
}

TEST(address_space_commits_at_exact_vaddrs) {
    // The guest is non-PIE: host pages must land at the guest vaddr so its
    // embedded absolute addresses work. Translate is identity on success.
    fl::mem::AddressSpace as;
    CHECK(as.Commit(0x10000, 0x1000, fl::mem::Prot::ReadWrite));
    CHECK_EQ(reinterpret_cast<uint64_t>(as.Translate(0x10000)), 0x10000u);
    CHECK_EQ(reinterpret_cast<uint64_t>(as.Translate(0x10fff)), 0x10fffu);
}

TEST(address_space_commits_large_exact_range) {
    // The real eboot's first LOAD segment is ~14 MB at a low vaddr; the
    // mapping must land exactly there end to end.
    fl::mem::AddressSpace as;
    std::string err;
    CHECK(as.Commit(0x10000, 0xdab000, fl::mem::Prot::ReadWriteExecute, &err));
    CHECK_EQ(reinterpret_cast<uint64_t>(as.Translate(0x10000)), 0x10000u);
    CHECK_EQ(reinterpret_cast<uint64_t>(as.Translate(0xdbafff)), 0xdbafffu);
}

TEST(address_space_rejects_unmappable_low_addresses) {
    // Below the platform minimum (64KB): mapping must fail honestly, never
    // silently relocate (that would break the guest's absolute addressing).
    fl::mem::AddressSpace as;
    CHECK(!as.Commit(0x0, 0x1000, fl::mem::Prot::ReadWrite));
    CHECK(!as.Commit(0x4000, 0x1000, fl::mem::Prot::ReadWrite));
}

TEST(address_space_destruction_keeps_other_instances_pages) {
    // G7-48: the granule set is process-global (Windows cannot reserve
    // overlapping granules), so destroying ONE instance must never
    // release granules another instance has committed into - the boot
    // harness destroys a probe AddressSpace after a full BringUpSelf
    // (CRT init ran inside it) and then re-brings-up into a second
    // instance; a release there zeroed live guest state under live
    // pointers (the torn-pointer/freed-page death family).
    fl::mem::AddressSpace first;
    CHECK(first.Commit(0x200000, 0x1000, fl::mem::Prot::ReadWriteExecute));
    auto* p = first.Translate(0x200000);
    *reinterpret_cast<uint32_t*>(p) = 0x5A5A5A5Au;
    {
        fl::mem::AddressSpace probe;  // destroyed at scope end
        CHECK(probe.Commit(0x400000, 0x1000, fl::mem::Prot::ReadWrite));
    }
    // The first instance's committed page must survive the probe's
    // destruction, byte for byte.
    CHECK_EQ(*reinterpret_cast<uint32_t*>(p), 0x5A5A5A5Au);
}
