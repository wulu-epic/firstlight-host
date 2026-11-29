#pragma once
// ~30-line test harness: TEST(name) { CHECK(...); CHECK_EQ(a, b); }
// Auto-registration, no external dependencies (see docs/testing.md).
// CHECK failures exit(1) immediately — fail fast, fail loud.
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

namespace fl::test {

using TestFn = void (*)();

inline std::vector<std::pair<const char*, TestFn>>& all() {
    static std::vector<std::pair<const char*, TestFn>> tests;
    return tests;
}

struct Registrar {
    Registrar(const char* name, TestFn fn) { all().push_back({name, fn}); }
};

}  // namespace fl::test

#define TEST(name)                                                  \
    static void name();                                             \
    static ::fl::test::Registrar reg_##name(#name, name);           \
    static void name()

#define CHECK(expr)                                                     \
    do {                                                                \
        if (!(expr)) {                                                  \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
            std::exit(1);                                               \
        }                                                               \
    } while (0)

#define CHECK_EQ(a, b) CHECK((a) == (b))
#define CHECK_TRUE(a) CHECK(a)
#define CHECK_FALSE(a) CHECK(!(a))
