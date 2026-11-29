// Tests for nids/nid_derive.h — Orbis NID derivation against the OpenOrbis
// wiki's worked example pairs (sanctioned-source vectors, zero game data).
#include <cstdint>
#include <cstring>
#include <string>

#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {

// OpenOrbis wiki worked example ("usleep" sample) — name -> NID pairs.
TEST(nid_derive_wiki_pairs) {
    struct V {
        const char* name;
        const char* nid;
    };
    const V vs[] = {
        {"printf", "hcuQgD53UxM"},
        {"sceKernelUsleep", "1jfXLRVzisc"},
        {"catchReturnFromMain", "XKRegsFpEpk"},
        {"exit", "uMei1W9uyNo"},
        {"_init_env", "bzQExy189ZI"},
        {"atexit", "8G2LB+A3rzg"},
        {"Need_sceLibc", "P330P3dFF68"},
    };
    for (const auto& v : vs) {
        CHECK_EQ(fl::nids::DeriveNid(v.name), std::string(v.nid));
    }
}

TEST(nid_string_codec_roundtrip) {
    const uint8_t raw[8] = {0xE9, 0x0D, 0xEB, 0x09, 0x51, 0x3E, 0x7D, 0x35};
    const std::string s = fl::nids::EncodeNidString(raw);
    CHECK_EQ(s.size(), 11u);
    uint8_t back[8];
    CHECK(fl::nids::DecodeNidString(s, back));
    CHECK_EQ(std::memcmp(raw, back, 8), 0);
    // 11 chars in A-Za-z0-9+- — reject wrong length/characters.
    CHECK_FALSE(fl::nids::DecodeNidString("short", back));
    CHECK_FALSE(fl::nids::DecodeNidString("AAAAAAAAAAA!", back));
}

TEST(nid_u64_value) {
    // printf -> hcuQgD53UxM; the u64 table form is the 8 hash bytes LE.
    CHECK_EQ(fl::nids::NidValue("printf"), 1392587820116265861ull);
    uint64_t v = 0;
    CHECK(fl::nids::NidValueFrom11("hcuQgD53UxM", &v));
    CHECK_EQ(v, 1392587820116265861ull);
    CHECK_FALSE(fl::nids::NidValueFrom11("bad!", &v));
}

TEST(nid_entry_name_parsing) {
    fl::nids::NidEntryName e;
    CHECK(fl::nids::ParseNidEntryName("Ou3iL1abvng#g#T", &e));
    CHECK_EQ(e.nid, std::string("Ou3iL1abvng"));
    CHECK_EQ(e.libIndex, 32);      // 'g' in the alphabet
    CHECK_EQ(e.moduleIndex, 19);   // 'T'
    fl::nids::NidEntryName e2;
    CHECK(fl::nids::ParseNidEntryName("1jfXLRVzisc#A#B", &e2));
    CHECK_EQ(e2.libIndex, 0);
    CHECK_EQ(e2.moduleIndex, 1);
    fl::nids::NidEntryName bad;
    CHECK_FALSE(fl::nids::ParseNidEntryName("1jfXLRVzisc#A", &bad));
    CHECK_FALSE(fl::nids::ParseNidEntryName("1jfXLRVzis!#A#B", &bad));
    CHECK_FALSE(fl::nids::ParseNidEntryName("tooshort#A#B", &bad));
}

}  // namespace
