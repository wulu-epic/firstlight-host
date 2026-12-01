// Mspace arena tests: the game's main heap (sceLibcMspace*) contract.
#include "hle/libc_mspace.h"
#include "hle/mspace.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace {
template <typename T>
T As(fl::nids::StubFn f) {
    return reinterpret_cast<T>(f);
}
}  // namespace

TEST(mspace_basic_lifecycle) {
    alignas(64) static uint8_t region[1 << 20];
    fl::hle::Mspace m(region, sizeof region);

    void* a = m.Memalign(16, 100);
    void* b = m.Memalign(64, 4096);
    CHECK(a != nullptr);
    CHECK(b != nullptr);
    CHECK(reinterpret_cast<uintptr_t>(b) % 64 == 0);
    CHECK(reinterpret_cast<uintptr_t>(a) % 16 == 0);
    CHECK(a != b);
    CHECK(m.UsableSize(a) >= 100);
    CHECK(m.UsableSize(b) >= 4096);

    std::memset(a, 0xAB, 100);
    std::memset(b, 0xCD, 4096);
    CHECK_EQ(static_cast<int>(static_cast<uint8_t*>(a)[99]), 0xAB);
    CHECK_EQ(static_cast<int>(static_cast<uint8_t*>(b)[4095]), 0xCD);

    m.Free(a);
    m.Free(b);
}

TEST(mspace_coalescing_returns_the_region) {
    alignas(64) static uint8_t region[1 << 16];
    fl::hle::Mspace m(region, sizeof region);

    void* a = m.Memalign(16, 400);
    void* b = m.Memalign(16, 400);
    void* c = m.Memalign(16, 400);
    CHECK(a != nullptr && b != nullptr && c != nullptr);
    m.Free(b);
    m.Free(a);
    m.Free(c);  // all coalesced back: one giant block is allocatable again
    void* big = m.Memalign(16, sizeof region - 4096);
    CHECK(big != nullptr);
}

TEST(mspace_realign_moves_data) {
    alignas(64) static uint8_t region[1 << 18];
    fl::hle::Mspace m(region, sizeof region);

    void* p = m.Memalign(16, 64);
    std::memset(p, 0x5A, 64);
    void* q = m.Realign(p, 512, 256);
    CHECK(q != nullptr);
    CHECK(reinterpret_cast<uintptr_t>(q) % 256 == 0);
    CHECK_EQ(static_cast<int>(static_cast<uint8_t*>(q)[0]), 0x5A);
    CHECK_EQ(static_cast<int>(static_cast<uint8_t*>(q)[63]), 0x5A);
    m.Free(q);
}

TEST(mspace_foreign_free_is_rejected_without_corruption) {
    // Session 23: a free of a pointer that is NOT a block start must be
    // dropped loudly, never linked into the free list. The old code
    // read a "back-offset" from ptr-8 (garbage for a foreign pointer),
    // treated that address as a Block, and InsertFree'd it — silently
    // corrupting the heap (seen as a free-list link holding 0x30, a
    // leaked back-offset, under the shader workload).
    alignas(64) static uint8_t region[1 << 20];
    fl::hle::Mspace m(region, sizeof region);

    uint8_t* a = static_cast<uint8_t*>(m.Memalign(16, 64));
    CHECK(a != nullptr);
    std::memset(a, 0xAB, 64);
    *reinterpret_cast<size_t*>(a + 24) = 0;  // fake back-offset for a+32
    m.Free(a + 32);                          // FOREIGN free (interior ptr)

    // The heap must be intact: a's payload (outside the deliberately
    // written fake back-offset) is untouched and fresh allocations are
    // disjoint from a.
    for (int i = 0; i < 24; ++i) CHECK_EQ(static_cast<int>(a[i]), 0xAB);
    for (int i = 32; i < 64; ++i) CHECK_EQ(static_cast<int>(a[i]), 0xAB);
    void* b = m.Memalign(16, 64);
    CHECK(b != nullptr);
    const auto lo = reinterpret_cast<uintptr_t>(a);
    const auto hi = lo + 64;
    const auto p = reinterpret_cast<uintptr_t>(b);
    CHECK(p + 64 <= lo || p >= hi);  // no overlap
    m.Free(b);
    m.Free(a);
}

TEST(mspace_double_free_is_rejected_without_corruption) {
    alignas(64) static uint8_t region[1 << 20];
    fl::hle::Mspace m(region, sizeof region);

    void* a = m.Memalign(16, 64);
    void* b = m.Memalign(16, 64);
    CHECK(a != nullptr);
    CHECK(b != nullptr);
    m.Free(a);
    m.Free(a);  // double free: dropped loudly, no list corruption
    void* c = m.Memalign(16, 64);
    CHECK(c != nullptr);
    m.Free(c);
    m.Free(b);
}

TEST(mspace_min_payload_full_write_roundtrip) {
    // Full-payload writes must never touch block metadata (the old
    // kHeader (32) < sizeof(Block) (48) shared the back-offset slot
    // with the free-list link).
    alignas(64) static uint8_t region[1 << 20];
    fl::hle::Mspace m(region, sizeof region);
    for (int round = 0; round < 3; ++round) {
        void* blocks[8] = {};
        for (int i = 0; i < 8; ++i) {
            blocks[i] = m.Memalign(16, 32);
            CHECK(blocks[i] != nullptr);
            std::memset(blocks[i], 0x11 + i, 32);
        }
        for (int i = 0; i < 8; ++i) {
            CHECK_EQ(static_cast<int>(static_cast<uint8_t*>(blocks[i])[31]),
                     0x11 + i);
            m.Free(blocks[i]);
        }
    }
}

TEST(mspace_stubs_roundtrip_and_reject) {
    alignas(64) static uint8_t region[1 << 20];
    fl::nids::Registry reg;
    fl::hle::InstallLibcMspace(&reg);
    using CreateFn = void*(FL_SYSV_ABI*)(const char*, void*, size_t, void*);
    using MemalignFn = void*(FL_SYSV_ABI*)(void*, size_t, size_t);
    using FreeFn = void(FL_SYSV_ABI*)(void*, void*);
    using DestroyFn = int32_t(FL_SYSV_ABI*)(void*);
    auto fn = [&reg](const char* n) {
        return reg.Resolve({"libc", "libc", fl::nids::NidValue(n)});
    };
    auto create = As<CreateFn>(fn("sceLibcMspaceCreate"));
    auto memalign = As<MemalignFn>(fn("sceLibcMspaceMemalign"));
    auto freeFn = As<FreeFn>(fn("sceLibcMspaceFree"));
    auto destroy = As<DestroyFn>(fn("sceLibcMspaceDestroy"));
    CHECK(create != nullptr && memalign != nullptr && freeFn != nullptr && destroy != nullptr);

    void* handle = create("heap", region, sizeof region, nullptr);
    CHECK(handle != nullptr);
    void* p = memalign(handle, 128, 1024);
    CHECK(p != nullptr);
    CHECK(reinterpret_cast<uintptr_t>(p) % 128 == 0);
    freeFn(handle, p);
    CHECK_EQ(destroy(handle), 0);
    CHECK(memalign(nullptr, 16, 8) == nullptr);  // strict: bad handle
}

TEST(mspace_largest_free_tracks_exhaustion_vs_fragmentation) {
    alignas(64) static uint8_t region[1 << 20];
    fl::hle::Mspace m(region, sizeof region);

    // Fresh arena: one free block spanning the region minus its header.
    const size_t fresh = m.LargestFree();
    CHECK(fresh > sizeof region - 256);

    // A big alloc must shrink the largest free block BELOW its own payload:
    // the remaining tail is strictly smaller, and the allocated block must
    // no longer appear in the free list (regression: stale head entries).
    void* big = m.Memalign(16, 512 * 1024);
    CHECK(big != nullptr);
    CHECK(m.LargestFree() < 512 * 1024);

    // Drain-refill cycle: everything freed must be reusable - a free-list
    // that leaks entries loses blocks and the refill fails early.
    std::vector<void*> ps;
    for (;;) {
        void* p = m.Memalign(16, 64 * 1024);
        if (p == nullptr) break;
        ps.push_back(p);
    }
    CHECK(ps.size() >= 7);  // 1 MiB arena minus the 512 KiB alloc
    for (void* p : ps) m.Free(p);
    m.Free(big);
    for (size_t i = 0; i < ps.size(); ++i) {
        CHECK(m.Memalign(16, 64 * 1024) != nullptr);
    }
}

TEST(mspace_reallocalign_call_site_contract_align_then_size) {
    // Contract pinned from the engine's OWN call site (session 28e,
    // PROGRESS E38-E40): the table-grow helper (guest 0x380fd0) passes
    // (mspace, ptr, ALIGNMENT, SIZE) - alignment in rdx, size in rcx -
    // and grow sizes are (2*cap|1)*8, NEVER powers of two. The stub must
    // grow to SIZE keeping ALIGNMENT. (It was pinned by analogy as
    // (size, alignment); every grow then returned NULL - a non-pot size
    // read as "alignment" - and the engine memset through it.)
    alignas(64) static uint8_t region[1 << 20];
    fl::nids::Registry reg;
    fl::hle::InstallLibcMspace(&reg);
    using CreateFn = void*(FL_SYSV_ABI*)(const char*, void*, size_t, void*);
    using MemalignFn = void*(FL_SYSV_ABI*)(void*, size_t, size_t);
    using RealignFn = void*(FL_SYSV_ABI*)(void*, void*, size_t, size_t);
    using UsableFn = size_t(FL_SYSV_ABI*)(void*, void*);
    auto fn = [&reg](const char* n) {
        return reg.Resolve({"libc", "libc", fl::nids::NidValue(n)});
    };
    auto create = As<CreateFn>(fn("sceLibcMspaceCreate"));
    auto memalign = As<MemalignFn>(fn("sceLibcMspaceMemalign"));
    auto reallocalign = As<RealignFn>(fn("sceLibcMspaceReallocalign"));
    auto usable = As<UsableFn>(fn("sceLibcMspaceMallocUsableSize"));
    void* handle = create("heap", region, sizeof region, nullptr);
    CHECK(handle != nullptr);

    // Engine shape: grow a small table to 0x358 bytes (0x6b*8), align 16.
    void* p = memalign(handle, 16, 32);
    CHECK(p != nullptr);
    std::memset(p, 0x5a, 32);
    void* q = reallocalign(handle, p, 16, 0x358);  // (alignment, size)
    CHECK(q != nullptr);  // non-pot size must not be rejected
    CHECK_EQ(reinterpret_cast<uintptr_t>(q) % 16u, 0u);
    CHECK(usable(handle, q) >= 0x358);
    CHECK_EQ(static_cast<int>(static_cast<uint8_t*>(q)[0]), 0x5a);  // moved
    std::memset(q, 0, 0x358);  // full-size write must be in-bounds
}
