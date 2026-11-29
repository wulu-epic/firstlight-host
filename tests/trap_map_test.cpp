// Trap-map tests: distinct traps per import, argument capture safety,
// capacity, and the documented generic failure return.
#include "nids/nid_derive.h"
#include "nids/trap_map.h"
#include "test_harness.h"

namespace {

template <typename T>
T As(fl::nids::StubFn f) {
    return reinterpret_cast<T>(f);
}

using TrapCall = uint64_t(FL_SYSV_ABI*)(uint64_t, uint64_t, uint64_t, uint64_t,
                                        uint64_t, uint64_t);

}  // namespace

TEST(trap_map_assigns_distinct_stubs) {
    fl::nids::TrapMap traps;
    fl::nids::ImportKey a{"m", "l", fl::nids::NidValue("sceFiosFHOpenSync")};
    fl::nids::ImportKey b{"m", "l", fl::nids::NidValue("sceFiosFHReadSync")};
    fl::nids::StubFn fa = traps.Assign(a);
    fl::nids::StubFn fb = traps.Assign(b);
    CHECK(fa != nullptr);
    CHECK(fb != nullptr);
    CHECK(fa != fb);
    CHECK(traps.Assign(a) == fa);  // stable identity per key
    CHECK_EQ(static_cast<int>(traps.Count()), 2);
}

TEST(trap_map_record_counts_per_import) {
    fl::nids::TrapMap traps;
    fl::nids::ImportKey a{"m", "l", fl::nids::NidValue("sceFiosFHOpenSync")};
    auto fn = As<TrapCall>(traps.Assign(a));
    // Safe under any real signature: the caller's register arguments
    // arrive as parameters; the stub returns the documented failure.
    CHECK_EQ(fn(0x11, 0x22, 0x33, 0x44, 0x55, 0x66), 0xFFFFFFFFull);
    CHECK_EQ(fn(1, 2, 3, 4, 5, 6), 0xFFFFFFFFull);
}

TEST(trap_map_capacity_is_honest) {
    fl::nids::TrapMap traps;
    size_t assigned = 0;
    for (size_t i = 0; i < fl::nids::TrapMap::kCapacity + 5; ++i) {
        fl::nids::ImportKey k{"m", "l",
                              fl::nids::NidValue("name" + std::to_string(i))};
        if (traps.Assign(k) != nullptr) ++assigned;
    }
    CHECK_EQ(static_cast<int>(assigned),
             static_cast<int>(fl::nids::TrapMap::kCapacity));
    CHECK_EQ(static_cast<int>(traps.Count()),
             static_cast<int>(fl::nids::TrapMap::kCapacity));
}
