// P2.5 tests: direct-memory allocation/mapping and protection queries.
#include <cstdio>
#include <cstring>

#include "hle/libkernel_memory.h"
#include "mem/direct_memory.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {

template <typename T>
T As(fl::nids::StubFn f) {
    return reinterpret_cast<T>(f);
}

struct MemFixture {
    fl::nids::Registry reg;
    MemFixture() { fl::hle::InstallLibkernelMemory(&reg); }
    fl::nids::StubFn Fn(const char* n) {
        return reg.Resolve({"libkernel", "libkernel", fl::nids::NidValue(n)});
    }
};

}  // namespace

TEST(direct_memory_first_fit_and_alignment) {
    fl::mem::DirectMemory dm(0x100000);  // small pool for the test
    uint64_t off = 0;
    CHECK_EQ(dm.Allocate(0, 0x100000, 0x1000, 0x1000, &off), 0u);
    CHECK_EQ(off, 0u);
    CHECK_EQ(dm.Allocate(0, 0x100000, 0x2000, 0x2000, &off), 0u);
    CHECK_EQ(off, 0x2000u);  // aligned after the first block
    CHECK_EQ(dm.Allocate(0, 0x100000, 0x1000, 0x1000, &off), 0u);
    CHECK_EQ(off, 0x1000u);  // first-fit reuses the [0x1000, 0x2000) gap
    // Window restriction: [0x8000, ...) only.
    CHECK_EQ(dm.Allocate(0x8000, 0x100000, 0x1000, 0x1000, &off), 0u);
    CHECK_EQ(off, 0x8000u);
    // Out of space in the window.
    CHECK_EQ(dm.Allocate(0x8000, 0x9000, 0x2000, 0x1000, &off), 0x8002000Cu);  // ENOMEM
    // Bad args.
    CHECK_EQ(dm.Allocate(0, 0x100000, 0, 0x1000, &off), 0x80020016u);
    CHECK_EQ(dm.Allocate(0, 0x100000, 0x1000, 3, &off), 0x80020016u);  // non-pow2 align
}

TEST(direct_memory_release_requires_exact_block) {
    fl::mem::DirectMemory dm(0x100000);
    uint64_t off = 0;
    CHECK_EQ(dm.Allocate(0, 0x100000, 0x1000, 0x1000, &off), 0u);
    CHECK(dm.IsAllocated(0, 0x1000));
    CHECK_FALSE(dm.IsAllocated(0, 0x2000));   // spills past the block
    CHECK_FALSE(dm.IsAllocated(0x800, 0x1000));  // starts inside but ends past? no: 0x800+0x1000 > 0x1000
    CHECK_EQ(dm.Release(0, 0x800), 0x80020016u);  // wrong len
    CHECK_EQ(dm.Release(0x100, 0x1000), 0x80020016u);  // wrong offset
    CHECK_EQ(dm.Release(0, 0x1000), 0u);
    CHECK_FALSE(dm.IsAllocated(0, 0x1000));
    CHECK_EQ(dm.Release(0, 0x1000), 0x80020016u);  // double release
}

// The DIRECT budget = base-console total (5248 MiB) minus the 64 MiB
// flexible base (see libkernel_memory_surface_works for the ground truth).
constexpr uint64_t kExpectedDms = (5248ull - 64ull) << 20;

// L140: the engine stores buffer addresses in 32-bit fields (the movie
// AU descriptor g183 crash: rdi=0x2b0ed281 = the scan buffer 0x12b0ed281
// with bit 32 lost). Valid on PS4, where direct-mapped buffers live
// below 4 GiB - so the port's direct maps must too.
TEST(direct_memory_maps_below_4gib) {
    MemFixture f;
    using AllocFn = uint32_t(FL_SYSV_ABI*)(uint64_t, uint64_t, uint64_t, uint64_t, int32_t,
                                           uint64_t*);
    using MapFn = uint32_t(FL_SYSV_ABI*)(void**, uint64_t, int32_t, int32_t, uint64_t,
                                         uint64_t);
    using ReleaseFn = uint32_t(FL_SYSV_ABI*)(uint64_t, uint64_t);
    auto alloc = As<AllocFn>(f.Fn("sceKernelAllocateDirectMemory"));
    auto map = As<MapFn>(f.Fn("sceKernelMapDirectMemory"));
    auto release = As<ReleaseFn>(f.Fn("sceKernelReleaseDirectMemory"));
    // Reserve a 0x4000 block but map only its SECOND page-pair: the
    // AddressSpace has no unmap, so the surface test below must still be
    // able to first-fit offset 0 without overlapping this test's leftover
    // mapping.
    uint64_t off = 0;
    CHECK_EQ(alloc(0, kExpectedDms, 0x4000, 0x4000, 0, &off), 0u);
    CHECK_EQ(off, 0u);
    void* addr = nullptr;
    CHECK_EQ(map(&addr, 0x2000, 3, 0, off + 0x2000, 0x1000), 0u);
    CHECK(addr != nullptr);
    CHECK(reinterpret_cast<uint64_t>(addr) < 0x100000000ull);
    CHECK_EQ(release(off, 0x4000), 0u);
}

TEST(libkernel_memory_surface_works) {
    MemFixture f;
    using AllocFn = uint32_t(FL_SYSV_ABI*)(uint64_t, uint64_t, uint64_t, uint64_t, int32_t,
                                           uint64_t*);
    using ReleaseFn = uint32_t(FL_SYSV_ABI*)(uint64_t, uint64_t);
    using MapFn = uint32_t(FL_SYSV_ABI*)(void**, uint64_t, int32_t, int32_t, uint64_t,
                                         uint64_t);
    using SizeFn = uint64_t(FL_SYSV_ABI*)();
    using ApertureFn = uint32_t(FL_SYSV_ABI*)(int32_t, void**, uint64_t*);
    using MprotFn = uint32_t(FL_SYSV_ABI*)(const void*, uint64_t, int32_t);
    using QueryFn = uint32_t(FL_SYSV_ABI*)(void*, void**, void**, int32_t*);
    auto alloc = As<AllocFn>(f.Fn("sceKernelAllocateDirectMemory"));
    auto release = As<ReleaseFn>(f.Fn("sceKernelReleaseDirectMemory"));
    auto map = As<MapFn>(f.Fn("sceKernelMapDirectMemory"));
    auto size = As<SizeFn>(f.Fn("sceKernelGetDirectMemorySize"));
    auto aperture = As<ApertureFn>(f.Fn("sceKernelGetPrtAperture"));
    auto mprotect = As<MprotFn>(f.Fn("sceKernelMprotect"));
    auto query = As<QueryFn>(f.Fn("sceKernelQueryMemoryProtection"));
    CHECK(alloc != nullptr);
    CHECK(map != nullptr);

    // Contract: sceKernelGetDirectMemorySize returns the DIRECT budget =
    // base-console total (5248 MiB) minus the 64 MiB flexible base.
    // Ground truth: shadPS4 memory.h (ORBIS_KERNEL_TOTAL_MEM = 5248_MB,
    // ORBIS_KERNEL_FLEXIBLE_MEMORY_BASE = 64_MB - verified
    // hardware-accurate there) and the TLOU2 verifier math (shadPS4
    // issue #789: expected DMS = total - flexible base - flexible set).
    // CUSA00575 sets no flexible memory (none of the 25 sceKernel NIDs
    // in the worklist is a flexible-memory call), so flexible set = 0.
    // Session 29 (E47): the old 4 GiB budget was carved to exhaustion by
    // the engine's video pool; its 16-64 MiB surface requests failed and
    // every surface base stayed 0.
    CHECK_EQ(size(), kExpectedDms);
    uint64_t off = 0;
    CHECK_EQ(alloc(0, kExpectedDms, 0x2000, 0x1000, 0, &off), 0u);
    void* addr = nullptr;
    CHECK_EQ(map(&addr, 0x2000, 3, 0, off, 0x1000), 0u);
    CHECK(addr != nullptr);
    // Fixed-address guest mapping: memory is usable at that vaddr.
    std::memset(addr, 0xAB, 0x2000);
    CHECK_EQ(static_cast<uint8_t*>(addr)[0x1FFF], 0xABu);

    void* base = nullptr;
    void* end = nullptr;
    int32_t prot = 0;
    CHECK_EQ(query(addr, &base, &end, &prot), 0u);
    CHECK_EQ(reinterpret_cast<uint64_t>(base) & 0xFFF, 0u);
    CHECK(reinterpret_cast<uint64_t>(end) > reinterpret_cast<uint64_t>(addr));
    CHECK_EQ(prot, 3);  // R|W
    CHECK_EQ(mprotect(addr, 0x1000, 5), 0u);  // R|X
    // Query reports the containing mapping's protection (whole-mapping
    // granularity): the partial mprotect above doesn't split the record.
    CHECK_EQ(query(static_cast<uint8_t*>(addr) + 0x800, nullptr, nullptr, &prot), 0u);
    CHECK_EQ(prot, 3);
    CHECK_EQ(mprotect(addr, 0x2000, 5), 0u);  // whole mapping
    CHECK_EQ(query(addr, nullptr, nullptr, &prot), 0u);
    CHECK_EQ(prot, 5);

    void* apBase = nullptr;
    uint64_t apSize = 0;
    CHECK_EQ(aperture(0, &apBase, &apSize), 0u);
    CHECK(apBase != nullptr);
    CHECK_EQ(apSize, 1ull << 30);
    CHECK_EQ(aperture(2, &apBase, &apSize), 0x80020016u);

    CHECK_EQ(map(&addr, 0x2000, 3, 0, off + 0x1800, 0x1000), 0x80020016u);  // not allocated
    CHECK_EQ(release(off, 0x2000), 0u);
}
