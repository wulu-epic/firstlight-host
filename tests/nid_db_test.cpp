// Tests for nids/nid_db.h — lookup against known name->NID pairs from the
// OpenOrbis wiki (sanctioned source, zero game data).
#include <string>

#include "nids/nid_db.h"
#include "test_harness.h"

namespace {

TEST(nid_db_resolves_wiki_pairs) {
    CHECK_EQ(std::string(fl::nids::NidDb::FindName("hcuQgD53UxM")), std::string("printf"));
    CHECK_EQ(std::string(fl::nids::NidDb::FindName("1jfXLRVzisc")),
             std::string("sceKernelUsleep"));
    CHECK_EQ(std::string(fl::nids::NidDb::FindName("uMei1W9uyNo")), std::string("exit"));
}

TEST(nid_db_unknown_is_null) {
    CHECK(fl::nids::NidDb::FindName("AAAAAAAAAAA") == nullptr);
    CHECK(fl::nids::NidDb::FindName("") == nullptr);
}

TEST(nid_db_has_bulk_entries) {
    // The generated table carries the platform API surface (order of
    // thousands); exact count varies with the toolchain revision.
    CHECK(fl::nids::NidDb::Size() > 1000);
}

}  // namespace
