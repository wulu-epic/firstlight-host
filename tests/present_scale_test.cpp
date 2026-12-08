#include "gpu/present_scale.h"
#include "test_harness.h"

#include <array>

TEST(present_scale_fits_full_frame_inside_wider_surface) {
    const std::array<uint32_t, 8> source{1, 2, 3, 4, 5, 6, 7, 8};
    std::array<uint32_t, 6> output{};
    fl::gpu::ScaleBgraToFit(source.data(), 4, 2, output.data(), 6, 1);
    const std::array<uint32_t, 6> expected{0, 0, 6, 8, 0, 0};
    CHECK_EQ(output, expected);
}

TEST(present_scale_centers_frame_on_taller_surface) {
    const std::array<uint32_t, 2> source{1, 2};
    std::array<uint32_t, 16> output{};
    fl::gpu::ScaleBgraToFit(source.data(), 2, 1, output.data(), 4, 4);
    const std::array<uint32_t, 16> expected{
        0, 0, 0, 0, 1, 1, 2, 2, 1, 1, 2, 2, 0, 0, 0, 0};
    CHECK_EQ(output, expected);
}
