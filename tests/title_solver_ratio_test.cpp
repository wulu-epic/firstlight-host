#include "title_solver_ratio.h"

#include <array>
#include <cstring>
#include <limits>
#include <windows.h>

#include "test_harness.h"

#if defined(__clang__) && defined(_M_X64)
TEST(title_solver_ratio_patch_runs_and_preserves_inputs) {
    // The fixture loads two vectors, executes the original pair, then
    // stores the result and original input from XMM0 for comparison.
    constexpr std::array<uint8_t, 27> program{
        0xc5, 0xf8, 0x10, 0x01,                         // vmovups xmm0,[rcx]
        0xc5, 0xf8, 0x10, 0x0a,                         // vmovups xmm1,[rdx]
        0xc5, 0x70, 0x5d, 0xd0, 0xc5, 0xc0, 0x59, 0xd2, // guest instruction pair
        0xc4, 0x41, 0x78, 0x11, 0x10,                   // vmovups [r8],xmm10
        0xc4, 0xc1, 0x78, 0x11, 0x01,                   // vmovups [r9],xmm0
        0xc3};                                         // ret
    auto* code = static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(0x69000000),
        program.size(), MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    CHECK(code != nullptr);
    if (!code) return;
    std::memcpy(code, program.data(), program.size());
    CHECK(!fl::boot::PatchTitleSolverRatios(std::span(code, program.size()).first(8)));
    const bool installed = fl::boot::PatchTitleSolverRatios(std::span(code, program.size()).subspan(8));
    CHECK(installed);
    if (installed) {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        const float input0[] = {nan, 0.25f, nan, inf};
        const float input1[] = {0.75f, nan, nan, 2.0f};
        std::array<float, 4> result{}, saved{};
        using Fixture = void (*)(const float*, const float*, float*, float*);
        reinterpret_cast<Fixture>(code)(input0, input1, result.data(), saved.data());
        CHECK(result == (std::array{0.75f, 0.25f, 1.0f, 2.0f}));
        CHECK(std::memcmp(input0, saved.data(), sizeof(input0)) == 0);
    }
    VirtualFree(code, 0, MEM_RELEASE);
}
#endif
