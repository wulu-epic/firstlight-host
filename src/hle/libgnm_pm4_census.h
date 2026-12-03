// PM4 unknown-family census (ADR-006: never-ignore contract for the
// instant-GPU's packet scanner). The scanner understands a few PM4
// type-3 families (fence 0x54902, event-write 0x44700, EOP 0x55000);
// anything else used to be skipped silently, which made missing GPU
// semantics invisible (chapter 33: the boot quiescence hunt). This
// module records each unhandled type-3 header (first sight is
// flagged, repeats only counted) so tools can surface them.
#pragma once

#include <cstdint>

namespace fl::hle {

// Record a skipped packet header. Returns TRUE on FIRST sight of the
// header (the caller logs), FALSE when it was already known.
bool Pm4CensusRecord(uint32_t header);

// Copy up to maxOut (header, count) pairs in first-sight order.
// Returns the number of entries copied. Passing outHeaders=nullptr
// just reports the entry count.
int Pm4CensusRead(uint32_t* outHeaders, uint32_t* outCounts, int maxOut);

// Clear the census (tests; between runs).
void Pm4CensusReset();

}  // namespace fl::hle