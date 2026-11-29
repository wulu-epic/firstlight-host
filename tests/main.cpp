#include "test_harness.h"

#include <cstdio>

int main() {
    int count = 0;
    for (const auto& [name, fn] : fl::test::all()) {
        ++count;
        std::printf("[ RUN  ] %s\n", name);
        fn();
        std::printf("[  OK  ] %s\n", name);
    }
    std::printf("%d tests passed\n", count);
    return 0;
}
