#include "hle/libgnm_pm4_census.h"

#include <cstring>

namespace fl::hle {
namespace {

constexpr int kMaxEntries = 32;
constexpr uint32_t kPm4NopHeader = 0xC0001000u;  // NOP: expected, exempt

struct Entry {
    uint32_t header;
    uint32_t count;
};
Entry g_table[kMaxEntries];
int g_used = 0;

bool IsType3(uint32_t header) { return (header >> 30) == 3; }

}  // namespace

bool Pm4CensusRecord(uint32_t header) {
    // Non-packet dword patterns and NOPs are expected noise, not holes.
    if (!IsType3(header) || header == kPm4NopHeader) return false;
    for (int i = 0; i < g_used; ++i) {
        if (g_table[i].header == header) {
            ++g_table[i].count;
            return false;
        }
    }
    if (g_used >= kMaxEntries) return false;  // table full: counted as known
    g_table[g_used].header = header;
    g_table[g_used].count = 1;
    ++g_used;
    return true;
}

int Pm4CensusRead(uint32_t* outHeaders, uint32_t* outCounts, int maxOut) {
    if (outHeaders == nullptr || maxOut <= 0) return 0;
    const int n = g_used < maxOut ? g_used : maxOut;
    for (int i = 0; i < n; ++i) {
        outHeaders[i] = g_table[i].header;
        if (outCounts != nullptr) outCounts[i] = g_table[i].count;
    }
    return n;
}

void Pm4CensusReset() {
    g_used = 0;
    std::memset(g_table, 0, sizeof g_table);
}

}  // namespace fl::hle