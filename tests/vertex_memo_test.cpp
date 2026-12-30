// VertexMemo tests: the frame-to-frame memoization of the CPU
// vertex-shader replay. The soundness contract lives in
// gpu/vertex_memo.h: a reuse verdict requires (a) exact shader-code
// bytes, (b) exact identity words, and (c) every recorded guest read
// re-verified byte-for-byte through the caller's memory. These tests
// pin each clause, plus the read-recording wiring in
// GuestComputeMemory (the production recorder).
#include "gpu/vertex_memo.h"
#include "gpu/ui_compute_guest.h"
#include "mem/address_space.h"
#include "test_harness.h"

#include <array>
#include <cstring>
#include <vector>

namespace {

// A fake ComputeMemory serving a fixed word array - the same shape the
// gcn_compute tests use.
class FakeMemory final : public fl::shaders::ComputeMemory {
public:
    bool Read(uint64_t address, std::span<uint32_t> words) override {
        if (address < 0x1000 || address % 4 ||
            address + words.size_bytes() > 0x1000 + data.size() * 4)
            return false;
        for (auto& word : words) {
            word = data[(address - 0x1000) / 4];
            address += 4;
        }
        return true;
    }
    bool Commit(std::span<const fl::shaders::ComputeWrite>) override { return false; }
    std::array<uint32_t, 512> data{};
};

std::vector<uint32_t> Code(std::vector<uint32_t> words) { return words; }

std::vector<fl::gpu::GuestReadRecord> OneRead(uint64_t address, std::vector<uint32_t> data) {
    return {{address, std::move(data)}};
}

}  // namespace

TEST(vertex_memo_stores_and_reuses_a_matching_entry) {
    FakeMemory memory;
    memory.data[0] = 7;
    memory.data[1] = 8;
    memory.data[2] = 9;
    const auto code = Code({0x1000, 0x2000, 0x3000});
    const std::vector<uint32_t> identity{1, 2, 3};
    fl::gpu::StoreVertexMemo(
        1, code, identity, OneRead(0x1000, {7, 8, 9}),
        {{ {1, 2, 3, 4} }, {0x11, 0x22}, {}});
    auto* hit = fl::gpu::LookupVertexMemo(1, code, identity, memory);
    CHECK(hit != nullptr);
    CHECK_EQ(hit->result.texels.size(), 1u);
    CHECK_EQ(hit->result.texels[0][0], 1u);
    CHECK_EQ(hit->result.vertexModule[0], 0x11u);
}

TEST(vertex_memo_misses_when_identity_words_differ) {
    FakeMemory memory;
    memory.data[0] = 7;
    const auto code = Code({0x1000, 0x2000});
    const std::vector<uint32_t> identity{1, 2, 3};
    fl::gpu::StoreVertexMemo(
        2, code, identity, OneRead(0x1000, {7}),
        {{ {1, 2, 3, 4} }, {}, {}});
    const std::vector<uint32_t> otherIdentity{1, 2, 4};
    CHECK(fl::gpu::LookupVertexMemo(2, code, otherIdentity, memory) == nullptr);
}

TEST(vertex_memo_misses_when_code_bytes_differ) {
    // The no-address-assumption clause: the same program address is not
    // the identity - the bytes are. Different code -> no reuse.
    FakeMemory memory;
    memory.data[0] = 7;
    const auto code = Code({0x1000, 0x2000});
    const std::vector<uint32_t> identity{1, 2, 3};
    fl::gpu::StoreVertexMemo(
        3, code, identity, OneRead(0x1000, {7}),
        {{ {1, 2, 3, 4} }, {}, {}});
    const auto otherCode = Code({0x1000, 0x2001});
    CHECK(fl::gpu::LookupVertexMemo(3, otherCode, identity, memory) == nullptr);
}

TEST(vertex_memo_misses_when_a_recorded_read_changed) {
    FakeMemory memory;
    memory.data[0] = 7;
    memory.data[1] = 8;
    memory.data[2] = 9;
    const auto code = Code({0x1000});
    const std::vector<uint32_t> identity{1, 2, 3};
    fl::gpu::StoreVertexMemo(
        4, code, identity, OneRead(0x1000, {7, 8, 9}),
        {{ {1, 2, 3, 4} }, {}, {}});
    memory.data[1] = 8 + 1;  // one word inside the recorded range changed
    CHECK(fl::gpu::LookupVertexMemo(4, code, identity, memory) == nullptr);
    // Restored bytes reuse again (the run is pure in the recorded set).
    memory.data[1] = 8;
    CHECK(fl::gpu::LookupVertexMemo(4, code, identity, memory) != nullptr);
}

TEST(vertex_memo_misses_when_a_recorded_range_is_now_unmapped) {
    FakeMemory memory;
    const auto code = Code({0x1000});
    const std::vector<uint32_t> identity{1};
    // The recorded range starts outside the fake's window: Read fails.
    fl::gpu::StoreVertexMemo(
        5, code, identity, OneRead(0x900, {7}),
        {{ {1, 2, 3, 4} }, {}, {}});
    CHECK(fl::gpu::LookupVertexMemo(5, code, identity, memory) == nullptr);
}

TEST(vertex_memo_replaces_an_entry_on_store_and_evicts_oldest) {
    FakeMemory memory;
    const auto code = Code({0x1000});
    const std::vector<uint32_t> identity{1};
    memory.data[0] = 1;
    fl::gpu::StoreVertexMemo(
        6, code, identity, OneRead(0x1000, {1}),
        {{ {1} }, {}, {}});
    CHECK(fl::gpu::LookupVertexMemo(6, code, identity, memory) != nullptr);
    // Replace: the same identity stores a new outcome.
    fl::gpu::StoreVertexMemo(
        6, code, identity, OneRead(0x1000, {2}),
        {{ {2} }, {}, {}});
    memory.data[0] = 2;
    auto* hit = fl::gpu::LookupVertexMemo(6, code, identity, memory);
    CHECK(hit != nullptr);
    CHECK_EQ(hit->result.texels[0][0], 2u);
    // Fill past the cap (128) with distinct identities, each recorded
    // at its own verified address, then check the OLDEST entry is gone
    // while the newest survives (the eviction is proven, not vacuous).
    for (unsigned extra = 0; extra < 130; ++extra) {
        const std::vector<uint32_t> id{extra + 100};
        const auto other = Code({0x1000 + extra});
        memory.data[1 + extra] = extra;
        fl::gpu::StoreVertexMemo(
            6, other, id, OneRead(0x1004 + extra * 4, {extra}),
            {{ {extra} }, {}, {}});
    }
    CHECK(fl::gpu::LookupVertexMemo(6, code, identity, memory) == nullptr);
    const auto newestCode = Code({0x1000 + 129});
    const std::vector<uint32_t> newestId{229};
    CHECK(fl::gpu::LookupVertexMemo(6, newestCode, newestId, memory) != nullptr);
}

TEST(vertex_memo_rejects_a_read_set_over_the_byte_cap) {
    FakeMemory memory;
    const auto code = Code({0x1000});
    const std::vector<uint32_t> identity{1};
    // 512Ki words = 2 MiB + 4: over the cap, not memoized.
    fl::gpu::StoreVertexMemo(
        7, code, identity, OneRead(0x1000, std::vector<uint32_t>(512 * 1024 + 1, 5)),
        {{ {1} }, {}, {}});
    CHECK(fl::gpu::LookupVertexMemo(7, code, identity, memory) == nullptr);
}

TEST(guest_compute_memory_records_reads_with_gap_merge) {
    // The production recorder: every successful Read appends to (or
    // extends) the record set; reads within 256 bytes of the previous
    // record's end extend it, with hole bytes recorded as zeros.
    fl::mem::AddressSpace space;
    CHECK(space.Commit(0x2000000, 0x1000, fl::mem::Prot::ReadWrite));
    const uint32_t words[8] = {10, 11, 12, 13, 14, 15, 16, 17};
    CHECK(space.WriteBytes(0x2000000, {reinterpret_cast<const uint8_t*>(words), sizeof words}));
    fl::gpu::GuestComputeMemory memory;
    std::vector<fl::gpu::GuestReadRecord> records;
    memory.readRecord = &records;
    std::vector<uint32_t> out(2);
    CHECK(memory.Read(0x2000000, out));
    CHECK(memory.Read(0x2000008, out));
    std::vector<uint32_t> skip(1);
    CHECK(memory.Read(0x2000060, skip));
    // 0x60 is within the 256-byte gap of the first record's end (0x10):
    // one merged record covering [0x2000000, 0x2000064), hole zeros.
    CHECK_EQ(records.size(), 1u);
    CHECK_EQ(records[0].address, 0x2000000u);
    CHECK_EQ(records[0].data.size(), 25u);  // 0x64 / 4
    CHECK_EQ(records[0].data[0], 10u);
    CHECK_EQ(records[0].data[3], 13u);
    // The 0x2000060 word itself: mapped zero (only 8 words written).
    CHECK_EQ(records[0].data[24], 0u);
    // Past the gap: a new record.
    CHECK(memory.Read(0x2000300, skip));
    CHECK_EQ(records.size(), 2u);
    CHECK_EQ(records[1].address, 0x2000300u);
    // A rejected read records nothing.
    std::vector<uint32_t> bad(2);
    CHECK(!memory.Read(0x100, bad));
    CHECK_EQ(records.size(), 2u);
}

TEST(vertex_memo_round_trips_through_guest_compute_memory) {
    // End to end: record reads from real guest-backed pages, store,
    // mutate the guest bytes, and watch the reuse verdict flip.
    fl::mem::AddressSpace space;
    CHECK(space.Commit(0x2100000, 0x1000, fl::mem::Prot::ReadWrite));
    const uint32_t words[4] = {1, 2, 3, 4};
    CHECK(space.WriteBytes(0x2100000, {reinterpret_cast<const uint8_t*>(words), sizeof words}));
    fl::gpu::GuestComputeMemory memory;
    std::vector<fl::gpu::GuestReadRecord> records;
    memory.readRecord = &records;
    std::vector<uint32_t> out(4);
    CHECK(memory.Read(0x2100000, out));
    memory.readRecord = nullptr;
    const auto code = Code({0xdeadbeef});
    const std::vector<uint32_t> identity{9};
    fl::gpu::StoreVertexMemo(8, code, identity, std::move(records),
                             {{ {5, 6, 7, 8} }, {}, {}});
    CHECK(fl::gpu::LookupVertexMemo(8, code, identity, memory) != nullptr);
    const uint32_t patched[1] = {99};
    CHECK(space.WriteBytes(0x2100000, {reinterpret_cast<const uint8_t*>(patched), sizeof patched}));
    CHECK(fl::gpu::LookupVertexMemo(8, code, identity, memory) == nullptr);
}
