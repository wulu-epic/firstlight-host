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
