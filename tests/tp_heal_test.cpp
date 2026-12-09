#include "host/tp_heal.h"
#include "test_harness.h"

namespace {
using fl::host::IsFsPrefixedCode;

TEST(tp_heal_plain_fs_prefixed_access_is_healable) {
    const unsigned char movFs[] = {0x64, 0x48, 0x8b, 0x00};  // mov rax, fs:[rax]
    CHECK(IsFsPrefixedCode(movFs));
}

TEST(tp_heal_fs_after_legacy_prefixes) {
    const unsigned char withRex[] = {0x64, 0x48, 0x8b, 0x0c, 0x25, 0x00, 0x00, 0x00, 0x00};
    const unsigned char withOpsz[] = {0x66, 0x64, 0x8b, 0x00};
    CHECK(IsFsPrefixedCode(withRex));
    CHECK(IsFsPrefixedCode(withOpsz));
}

TEST(tp_heal_plain_instructions_are_not_healable) {
    const unsigned char movReg[] = {0x48, 0x8b, 0x00};   // mov rax, [rax]
    const unsigned char int3[] = {0xcc};
    const unsigned char ret[] = {0xc3};
    CHECK(!IsFsPrefixedCode(movReg));
    CHECK(!IsFsPrefixedCode(int3));
    CHECK(!IsFsPrefixedCode(ret));
}

TEST(tp_heal_operand_bytes_never_mistaken_for_prefixes) {
    // call rel32 whose displacement CONTAINS 0x64: the scan must stop at
    // the first non-prefix opcode byte (0xe8), not fish for 0x64 inside.
    const unsigned char callRel[] = {0xe8, 0x64, 0x00, 0x00, 0x00};
    const unsigned char junk[] = {0x90, 0x64, 0x8b, 0x00};  // nop; then fs op
    CHECK(!IsFsPrefixedCode(callRel));
    CHECK(!IsFsPrefixedCode(junk));  // scan window ends at the 0x90
}

#ifdef _WIN32
TEST(tp_heal_fs_scan_on_unmapped_code_returns_false_not_crash) {
    // G7: the crash filter calls IsFsPrefixedCode with the FAULTING
    // thread's rip; a corrupted rip (observed 0x00007ffcffffffff after a
    // torn code pointer) sits inside the address-range sanity check but
    // its page is unmapped. The scan must return false through
    // ReadProcessMemory instead of faulting inside the filter (the
    // nested exception killed the whole report path, g7_f).
    const void* bad = reinterpret_cast<const void*>(0x00007ffcffffffffull);
    CHECK(!IsFsPrefixedCode(static_cast<const unsigned char*>(bad)));
    const void* kernelHole =
        reinterpret_cast<const void*>(0x0000300000000000ull);
    CHECK(!IsFsPrefixedCode(static_cast<const unsigned char*>(kernelHole)));
}
#endif

}  // namespace
