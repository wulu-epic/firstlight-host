#pragma once
#include <cstddef>

namespace fl::nids {

// GENERATED data (tools/dev/gen_nid_names.py) — platform API names from the
// OpenOrbis-PS4-Toolchain headers (GPL-3.0). Used to build the NID -> name
// table at startup via DeriveNid; see nid_db.h.
extern const char* const kNidNames[];
extern const size_t kNidNameCount;

}  // namespace fl::nids
