#pragma once

// Orbis (PS4) x86-64 code calls into our stubs with the SysV x86-64 calling
// convention. Every function that receives calls FROM game code must be
// declared FL_SYSV_ABI. clang-cl and GCC implement this attribute; MSVC does
// not (ADR-003): MSVC builds are tolerated for Phase 1 only, where all stubs
// take zero arguments and the ABIs happen to agree.

#if defined(__GNUC__) || defined(__clang__)
#define FL_SYSV_ABI __attribute__((sysv_abi))
#else
#define FL_SYSV_ABI
#endif
