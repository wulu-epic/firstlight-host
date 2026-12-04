#pragma once
// Archive-op completion plan (Investigation 7 L58-L60): the engine's loader
// machine submissions ({music,english}_{a,b}.psarc into the dead engine queue)
// stall the whole splash-request cascade. This layer decides, per loader slot,
// whether deliverer code may post the ENGINE's own completion (bless+step
// kick). The gate is data-honest: a completion is planned ONLY when the
// requested psarc resolves through Fios2Mount - never for data we lack.
// Pure logic (snapshot in -> action out); the live glue (guest memory, the
// FL_SYSV_ABI kick) lives in tools/flboot/archive_ops and rides the
// live-image contract. Reserved for fl_host (pc-01b: format/pure layer).
#include <cstdint>
#include <string>

#include "hle/fios2_mount.h"

namespace fl::hle {

// One loader slot's op state, captured from engine memory by the deliverer.
struct ArchiveOpSnapshot {
    uint64_t item = 0;   // engine item pointer (0 = empty slot)
    int32_t state = 0;   // item+0x58 (>= 5 = completed L52)
    int32_t result = 0;  // item+0x54 (nonzero = engine error code)
    char url[80] = {};   // item+0xc5 buffer (" /app0/art/cache/psarc/...")
};

// Decided course of action for one slot.
struct ArchiveOpAction {
    enum class Kind {
        SkipEmpty,     // no item in the slot
        SkipDone,      // already completed (replays stay guarded - ADR-006)
        Complete,      // deliver the engine's completion (relPath is valid)
        GapMissing,    // requested psarc does not resolve (data gap!)
        GapBadUrl,     // unparsable / non-psarc / hostile URL
    };
    Kind kind = Kind::SkipEmpty;
    int slot = -1;
    uint64_t item = 0;
    std::string relPath;  // Fios2Mount-relative for Complete
};

// Maps the engine's op URL to a Fios2Mount-relative psarc path. False for
// empty strings, traversal attempts, and non-psarc requests (those are gaps,
// never completions).
bool ArchiveOpRelPath(const char* url, std::string* out);

// Pure decision for one slot. Consults mount for the data-quality gate
// (existence is enough here; the deliverer re-reads the bytes before the
// kick so the completion stands on actually-read data).
ArchiveOpAction PlanArchiveOp(int slot, const ArchiveOpSnapshot& snap,
                              const Fios2Mount& mount);

}  // namespace fl::hle