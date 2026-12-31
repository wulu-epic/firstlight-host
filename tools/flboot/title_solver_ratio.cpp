#include "title_solver_ratio.h"

#if defined(__clang__) && defined(_M_X64)

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <windows.h>

extern "C" const uint8_t fl_title_ratio_bridge[], fl_title_ratio_resume[];

// Copied as a unit so the local RIP-relative operands remain valid. The
// return pointer follows the blob and is set before it becomes executable.
// The only outputs are XMM10 and XMM2, as at the original site. The spill
// preserves both input YMM registers and stays below the guest red zone.
__asm__(R"(
    .section .rdata,"dr"
    .intel_syntax noprefix
    .p2align 4
    .globl fl_title_ratio_bridge
fl_title_ratio_bridge:
    lea rsp, [rsp - 192]
    vmovups [rsp], ymm0
    vmovups [rsp + 32], ymm1
    vcmpunordps xmm10, xmm0, xmm0
    vblendvps xmm0, xmm0, [rip + .Lneutral_ratio], xmm10
    vcmpunordps xmm10, xmm1, xmm1
    vblendvps xmm1, xmm1, [rip + .Lneutral_ratio], xmm10
    vminps xmm10, xmm1, xmm0
    vmovups ymm0, [rsp]
    vmovups ymm1, [rsp + 32]
    lea rsp, [rsp + 192]
    vmulps xmm2, xmm7, xmm2
    jmp qword ptr [rip + fl_title_ratio_resume]
    .p2align 4
.Lneutral_ratio:
    .float 1, 1, 1, 1
    .globl fl_title_ratio_resume
fl_title_ratio_resume:
    .quad 0
    .att_syntax prefix
    .text
)");

namespace fl::boot {

bool PatchTitleSolverRatios(std::span<uint8_t> site) {
    // This exact sequence is the minimum of the two normalization ratios
    // followed by a velocity multiply. A 0/0 ratio should apply no scaling.
    constexpr std::array<uint8_t, 8> expected{
        0xc5, 0x70, 0x5d, 0xd0, 0xc5, 0xc0, 0x59, 0xd2};
    if (site.size() < expected.size() ||
        !std::ranges::equal(site.first(expected.size()), expected)) return false;

    const auto bridgeSize = reinterpret_cast<uintptr_t>(fl_title_ratio_resume) -
                            reinterpret_cast<uintptr_t>(fl_title_ratio_bridge);
    const auto allocationSize = bridgeSize + sizeof(uintptr_t);
    const auto nextInstruction = reinterpret_cast<uintptr_t>(site.data() + 5);
    constexpr uintptr_t kNearRangeStart = 0x68000000;
    constexpr uintptr_t kAllocationGranularity = 0x10000;
    for (uintptr_t offset = 0; offset < 0x200000; offset += kAllocationGranularity) {
        const auto address = kNearRangeStart + offset;
        const auto distance = static_cast<int64_t>(address) - static_cast<int64_t>(nextInstruction);
        if (distance < (std::numeric_limits<int32_t>::min)() ||
            distance > (std::numeric_limits<int32_t>::max)()) return false;
        auto* bridge = static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(address),
            allocationSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!bridge) continue;

        const auto resume = reinterpret_cast<uintptr_t>(site.data() + expected.size());
        std::memcpy(bridge, fl_title_ratio_bridge, bridgeSize);
        std::memcpy(bridge + bridgeSize, &resume, sizeof(resume));
        DWORD previous{};
        if (!VirtualProtect(bridge, allocationSize, PAGE_EXECUTE_READ, &previous) ||
            !FlushInstructionCache(GetCurrentProcess(), bridge, allocationSize) ||
            !VirtualProtect(site.data(), expected.size(), PAGE_EXECUTE_READWRITE, &previous)) {
            VirtualFree(bridge, 0, MEM_RELEASE);
            return false;
        }
        std::array<uint8_t, expected.size()> jump{0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
        const auto displacement = static_cast<int32_t>(distance);
        std::memcpy(jump.data() + 1, &displacement, sizeof(displacement));
        std::memcpy(site.data(), jump.data(), jump.size());
        const bool flushed = FlushInstructionCache(GetCurrentProcess(), site.data(), jump.size()) != 0;
        DWORD ignored{};
        const bool restored = VirtualProtect(site.data(), jump.size(), previous, &ignored) != 0;
        return flushed && restored;
    }
    return false;
}

}  // namespace fl::boot

#else

bool fl::boot::PatchTitleSolverRatios(std::span<uint8_t>) { return false; }

#endif
