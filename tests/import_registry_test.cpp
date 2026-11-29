#include "test_harness.h"

#include "nids/import_registry.h"

namespace {
int g_calls = 0;
void FL_SYSV_ABI stubA() { ++g_calls; }
void FL_SYSV_ABI stubB() {}
}  // namespace

TEST(registry_resolves_registered) {
    fl::nids::Registry reg;
    fl::nids::ImportKey k{"libkernel", "libkernel", 0x1122334455667788ull};
    reg.Register(k, stubA);
    CHECK(reg.Resolve(k) == &stubA);
    g_calls = 0;
    reg.Resolve(k)();
    CHECK_EQ(g_calls, 1);
}

TEST(registry_unknown_resolves_null_never_default) {
    fl::nids::Registry reg;
    reg.Register({"libA", "libA", 1}, stubA);
    CHECK(reg.Resolve({"libA", "libA", 2}) == nullptr);       // different nid
    CHECK(reg.Resolve({"libB", "libA", 1}) == nullptr);       // different module
    CHECK(reg.Resolve({"libA", "libB", 1}) == nullptr);       // different library
}

TEST(registry_lists_registered_sorted) {
    fl::nids::Registry reg;
    reg.Register({"libB", "libB", 2}, stubB);
    reg.Register({"libA", "libA", 1}, stubA);
    auto all = reg.Registered();
    CHECK_EQ(all.size(), 2u);
    CHECK_EQ(all[0].module, std::string("libA"));  // sorted by key
    CHECK_EQ(all[1].module, std::string("libB"));
    CHECK_EQ(reg.Count(), 2u);
}

namespace {
int32_t FL_SYSV_ABI typedAddOne(uint32_t x) {
    return static_cast<int32_t>(x) + 1;
}
}  // namespace

TEST(registry_registers_typed_stub) {
    fl::nids::Registry reg;
    reg.RegisterFn({"m", "l", 7}, &typedAddOne);
    using Fn = int32_t(FL_SYSV_ABI*)(uint32_t);
    auto fn = reg.Resolve({"m", "l", 7});
    CHECK(fn != nullptr);
    CHECK_EQ(reinterpret_cast<Fn>(fn)(41), 42);
}
