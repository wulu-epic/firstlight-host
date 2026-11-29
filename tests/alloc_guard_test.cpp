// Allocation-guard tests: the guest/host heap interop contract. Unknown
// frees are dropped (never forwarded), aligned blocks route through the
// aligned free path, and misuse is logged instead of corrupting the heap.
#include "hle/alloc_guard.h"
#include "test_harness.h"

TEST(alloc_guard_roundtrips) {
    void* p = fl::hle::GuardedMalloc(64);
    CHECK(p != nullptr);
    CHECK(fl::hle::GuardedUsableSize(p) >= 64);
    fl::hle::GuardedFree(p);
    CHECK_EQ(static_cast<int>(fl::hle::GuardedUsableSize(p)), 0);  // untracked after free

    void* q = fl::hle::GuardedMemalign(64, 128);
    CHECK(q != nullptr);
    CHECK_EQ(reinterpret_cast<uintptr_t>(q) % 64, 0u);
    fl::hle::GuardedFree(q);  // routed through the aligned path
}

TEST(alloc_guard_drops_unknown_frees) {
    // The first real-eboot smoke died to guest heap misuse; unknown
    // frees must never reach the host free().
    int stackValue = 0;
    fl::hle::GuardedFree(&stackValue);  // foreign pointer: dropped, no crash
    fl::hle::GuardedFree(nullptr);      // benign
    CHECK(fl::hle::GuardedUsableSize(&stackValue) == 0);
    CHECK(fl::hle::GuardedRealloc(&stackValue, 8) == nullptr);  // dropped
}

TEST(alloc_guard_calloc_realloc) {
    void* p = fl::hle::GuardedCalloc(4, 32);
    CHECK(p != nullptr);
    CHECK_EQ(static_cast<unsigned char*>(p)[0], 0);
    void* q = fl::hle::GuardedRealloc(p, 256);
    CHECK(q != nullptr);
    fl::hle::GuardedFree(q);
}
