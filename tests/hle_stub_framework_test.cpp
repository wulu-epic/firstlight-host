#include "test_harness.h"

#include "hle/stub.h"
#include "nids/import_registry.h"

namespace {
int g_stub_calls = 0;
FL_STUB(test_only_stub) { ++g_stub_calls; }
}  // namespace

TEST(hle_stub_macro_produces_sysv_function) {
    fl::nids::StubFn fn = &test_only_stub;
    fn();
    fn();
    CHECK_EQ(g_stub_calls, 2);
}
