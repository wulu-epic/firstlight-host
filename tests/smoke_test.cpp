#include "test_harness.h"

#include "base/version.h"

TEST(smoke_arithmetic) { CHECK_EQ(2 + 2, 4); }

TEST(smoke_version_is_set) {
    const char* v = fl::version();
    CHECK(v != nullptr);
    CHECK(v[0] != '\0');
}
