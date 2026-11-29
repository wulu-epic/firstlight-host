#pragma once
#include <cstddef>
#include <string_view>

namespace fl::nids {

// NID -> platform API name lookup. The table is derived at startup from the
// generated name list (nid_names_data.h, GPL-3.0 OpenOrbis toolchain
// headers) via the verified DeriveNid algorithm (docs/formats.md).
//
// This covers the common Orbis API surface; it is NOT exhaustive — unknown
// NIDs return nullptr and callers must treat that as "unnamed", never as an
// error (ADR-006). A user-supplied database may extend coverage later.
class NidDb {
public:
    // Returns the name for an 11-char NID string, or nullptr if unknown.
    // Thread-safe; the table is built on first use.
    static const char* FindName(std::string_view nid);
    static size_t Size();
};

}  // namespace fl::nids
