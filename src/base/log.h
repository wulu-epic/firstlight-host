#pragma once
#include <cstdio>
#include <cstdlib>

// Minimal logging. No silent failures: everything notable goes to stderr
// with a [fl] prefix so it is greppable in build/test output.
#define FL_LOG(...)                       \
    (std::fprintf(stderr, "[fl] "),       \
     std::fprintf(stderr, __VA_ARGS__),   \
     std::fprintf(stderr, "\n"))

#define FL_FATAL(...) (FL_LOG(__VA_ARGS__), std::abort())
