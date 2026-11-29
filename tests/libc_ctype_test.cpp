// Tests for hle/libc_ctype.h — the CRT ctype/tolower/toupper table family
// (MSVC-internal API shape: _Getptolower/_Getptoupper/_Getpctype return
// pointer-to-table with index -1 valid, i.e. the classic `table + 1`).
#include <cstdint>

#include "hle/libc_ctype.h"
#include "test_harness.h"

namespace {

TEST(libc_ctype_tolower_table_maps_uppercase) {
    const uint16_t* t = fl::hle::Getptolower();
    CHECK(t != nullptr);
    CHECK_EQ(t['A'], (uint16_t)'a');
    CHECK_EQ(t['Z'], (uint16_t)'z');
    CHECK_EQ(t['a'], (uint16_t)'a');
    CHECK_EQ(t['0'], (uint16_t)'0');
    CHECK_EQ(t[255], (uint16_t)255);
    // Index -1 is valid (EOF slot) and stable across calls.
    (void)t[-1];
    CHECK(fl::hle::Getptolower() == t);
}

TEST(libc_ctype_toupper_table_maps_lowercase) {
    const uint16_t* t = fl::hle::Getptoupper();
    CHECK_EQ(t['a'], (uint16_t)'A');
    CHECK_EQ(t['z'], (uint16_t)'Z');
    CHECK_EQ(t['A'], (uint16_t)'A');
    CHECK_EQ(t['!'], (uint16_t)'!');
    CHECK(fl::hle::Getptoupper() != fl::hle::Getptolower());
}

TEST(libc_ctype_classify_bits_and_iswctype) {
    const uint16_t* t = fl::hle::Getpctype();
    CHECK(t != nullptr);
    CHECK((t['A'] & fl::hle::kCtypeUpper) != 0);
    CHECK((t['a'] & fl::hle::kCtypeLower) != 0);
    CHECK((t['7'] & fl::hle::kCtypeDigit) != 0);
    CHECK((t[' '] & fl::hle::kCtypeSpace) != 0);
    CHECK((t['\n'] & fl::hle::kCtypeControl) != 0);
    // _Iswctype(c, desc) classifies against descriptor bit masks.
    CHECK(fl::hle::Iswctype('Q', fl::hle::kCtypeUpper) != 0);
    CHECK(fl::hle::Iswctype('q', fl::hle::kCtypeUpper) == 0);
    CHECK(fl::hle::Iswctype('5', fl::hle::kCtypeDigit) != 0);
    CHECK(fl::hle::Iswctype('x', fl::hle::kCtypeDigit) == 0);
}

}  // namespace
