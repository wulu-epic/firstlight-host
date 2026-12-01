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

// GUEST STACK ARGUMENTS through the tp_shim trampoline (E68).  The
// trampoline (`push rax; rdfsbase rax; xchg [rsp],rax; call target`)
// adds TWO 8-byte slots between the guest's return slot and the stub's
// return slot (its own return + the fsbase save).  A direct SysV call
// puts guest stack arg n (0-based) at [RetSlot + 8*(1+n)]; through the
// trampoline it is [RetSlot + 8*(3+n)].  Stubs that take 7+ args must
// read them via GuestStackArg() instead of compiler-emitted stack
// reads - the compiler assumes the direct layout and would read the
// trampoline's fsbase slot (observed: the TCB 0x20000030 appeared as
// the "buffer index", E68).  flboot sets the base to 3 after wiring
// the tp_shim; tests call stubs directly and keep the default 1.
#include <cstdint>
namespace fl::sysv {
// Direct-call base per the HOST compiler's ABI (tests call stubs
// directly and self-consistently): SysV arg7 at [rsp+8] (base 1);
// Win64 (MSVC) arg7 at [rsp+0x28] (base 5).  flboot overwrites this
// with 3: the guest is SysV and the tp_shim trampoline adds its two
// slots (E68).
#if defined(_MSC_VER) && !defined(__clang__)
inline uint64_t g_guestStackArgBase = 5;
#else
inline uint64_t g_guestStackArgBase = 1;
#endif
inline void SetGuestStackArgBase(uint64_t base) { g_guestStackArgBase = base; }
// n = 0-based guest stack argument index (arg7 is n=0).
inline uint64_t GuestStackArg(const void* retSlot, uint64_t n) {
    return reinterpret_cast<const uint64_t*>(
        static_cast<const char*>(retSlot) +
        8 * (g_guestStackArgBase + n))[0];
}
}  // namespace fl::sysv

// The stub's return-address slot (base for GuestStackArg).
#if defined(_MSC_VER) || defined(__clang__)
#include <intrin.h>
#define FL_RET_SLOT() _AddressOfReturnAddress()
#else
#define FL_RET_SLOT() __builtin_frame_address(0)
#endif
