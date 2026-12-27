#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Minimal logging. No silent failures: everything notable goes to stderr
// with a [fl] prefix so it is greppable in build/test output.
//
// One write per line: stderr is unbuffered for crash forensics, so every
// fprintf was a separate WriteFile syscall - three per log line, ~250us
// on the measured boot loop (G12-497). Format + args render once into a
// stack buffer, then a single fwrite carries the prefixed line.
namespace fl::base {

template <typename... A>
inline void FlLog(const char* fmt, A... args) {
    char line[1600];
    const int body = std::snprintf(line + 5, sizeof(line) - 6, fmt, args...);
    if (body < 0) return;
    std::memcpy(line, "[fl] ", 5);
    line[5 + body] = '\n';
    std::fwrite(line, 1, static_cast<size_t>(body) + 6, stderr);
}

inline void FlLog(const char* fmt) {
    char line[1600];
    const int body = std::snprintf(line + 5, sizeof(line) - 6, "%s", fmt);
    if (body < 0) return;
    std::memcpy(line, "[fl] ", 5);
    line[5 + body] = '\n';
    std::fwrite(line, 1, static_cast<size_t>(body) + 6, stderr);
}

}  // namespace fl::base

#define FL_LOG(...) fl::base::FlLog(__VA_ARGS__)

#define FL_FATAL(...) (FL_LOG(__VA_ARGS__), std::abort())

// Evidence-preserving rate limit for hot-loop log sites: log the first
// |first| hits, then every |every|-th hit. The counter lives at the call
// site (one static unsigned per site). Keeps the census shape (first
// sightings + a periodic sample) while dropping the per-frame spam.
inline bool LogSample(unsigned& hits, unsigned first, unsigned every) {
    ++hits;
    return hits <= first || (hits - first) % every == 0;
}
