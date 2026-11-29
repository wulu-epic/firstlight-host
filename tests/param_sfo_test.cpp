#include "test_harness.h"

#include <string>

#include "fixtures/fixture_pkg.h"
#include "pkg/param_sfo.h"

TEST(sfo_parses_fixture) {
    std::string err;
    fl::pkg::Sfo sfo;
    auto span = std::span<const uint8_t>(kFixturePkg + kFixturePkgSfoOffset,
                                         kFixturePkgSfoSize);
    CHECK(fl::pkg::ParseSfo(span, &sfo, &err));
    CHECK_EQ(sfo.entries.size(), 4u);
    const auto* titleId = sfo.Find("TITLE_ID");
    const auto* title = sfo.Find("TITLE");
    const auto* appVer = sfo.Find("APP_VER");
    CHECK(titleId != nullptr);
    CHECK(title != nullptr);
    CHECK(appVer != nullptr);
    CHECK_EQ(titleId->AsString(), std::string("CUSA00575"));
    CHECK_EQ(title->AsString(), std::string("Fixture Game"));
    CHECK_EQ(appVer->AsString(), std::string("01.04"));
    CHECK(sfo.Find("NOPE") == nullptr);
}

TEST(sfo_rejects_bad_magic) {
    std::vector<uint8_t> bad(0x20, 0);
    fl::pkg::Sfo sfo;
    std::string err;
    CHECK(!fl::pkg::ParseSfo(bad, &sfo, &err));
    CHECK(!err.empty());
}

TEST(sfo_rejects_out_of_range_data) {
    std::vector<uint8_t> bytes(kFixturePkg + kFixturePkgSfoOffset,
                               kFixturePkg + kFixturePkgSfoOffset + kFixturePkgSfoSize);
    // corrupt first index entry's data offset (index starts at 0x14)
    bytes[0x14 + 12] = 0xFF;
    bytes[0x14 + 13] = 0xFF;
    bytes[0x14 + 14] = 0xFF;
    bytes[0x14 + 15] = 0x7F;
    fl::pkg::Sfo sfo;
    std::string err;
    CHECK(!fl::pkg::ParseSfo(bytes, &sfo, &err));
}
