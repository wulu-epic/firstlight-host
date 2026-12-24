#include "gpu/draw_topology.h"
#include "gpu/ui_blend.h"

#include "test_harness.h"

#include <array>
#include <cstdint>

using fl::gpu::ResolveDrawTopology;
using fl::gpu::DrawPipelineKey;

TEST(vulkan_ui_blend_decodes_additive_and_separate_alpha_draws) {
    using fl::gpu::DecodeGnmUiBlend;
    const auto additive = DecodeGnmUiBlend(0x40000104);
    CHECK(additive.has_value());
    CHECK_EQ(additive->blendEnable, VK_TRUE);
    CHECK_EQ(additive->srcColorBlendFactor, VK_BLEND_FACTOR_SRC_ALPHA);
    CHECK_EQ(additive->dstColorBlendFactor, VK_BLEND_FACTOR_ONE);
    CHECK_EQ(additive->colorBlendOp, VK_BLEND_OP_ADD);
    CHECK_EQ(additive->srcAlphaBlendFactor, VK_BLEND_FACTOR_SRC_ALPHA);
    const auto quad = DecodeGnmUiBlend(0x61000501);
    CHECK(quad.has_value());
    CHECK_EQ(quad->srcColorBlendFactor, VK_BLEND_FACTOR_ONE);
    CHECK_EQ(quad->dstColorBlendFactor, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
    CHECK_EQ(quad->srcAlphaBlendFactor, VK_BLEND_FACTOR_ZERO);
    CHECK_EQ(quad->dstAlphaBlendFactor, VK_BLEND_FACTOR_ONE);
    CHECK_EQ(DecodeGnmUiBlend(0)->blendEnable, VK_FALSE);
    CHECK(!DecodeGnmUiBlend(0x4000010f));
}

TEST(vulkan_title_topology_maps_observed_guest_modes) {
    const auto triangleList = ResolveDrawTopology(4, false);
    const auto triangleStrip = ResolveDrawTopology(6, false);

    CHECK_TRUE(triangleList.has_value());
    CHECK_EQ(*triangleList, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    CHECK_TRUE(triangleStrip.has_value());
    CHECK_EQ(*triangleStrip, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP);
    CHECK_TRUE(DrawPipelineKey(0x10, 0x20, 0, *triangleList) !=
               DrawPipelineKey(0x10, 0x20, 0, *triangleStrip));
}

TEST(vulkan_title_topology_rejects_unsupported_guest_modes) {
    constexpr std::array<uint32_t, 7> unsupported = {0, 1, 2, 3, 5, 7,
                                                     UINT32_MAX};
    for (const uint32_t primitiveType : unsupported) {
        CHECK_FALSE(ResolveDrawTopology(primitiveType, false).has_value());
    }
}

TEST(vulkan_movie_topology_preserves_legacy_triangle_strip) {
    constexpr std::array<uint32_t, 4> guestModes = {0, 4, 6, UINT32_MAX};
    for (const uint32_t primitiveType : guestModes) {
        const auto topology = ResolveDrawTopology(primitiveType, true);
        CHECK_TRUE(topology.has_value());
        CHECK_EQ(*topology, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP);
    }
}

TEST(vulkan_pipeline_key_distinguishes_shader_address_and_topology) {
    const auto list = DrawPipelineKey(0x16da9dc00ull, 0x16da9f100ull, 1,
                                      VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    const auto strip = DrawPipelineKey(0x66da9dc00ull, 0x16da9f100ull, 1,
                                       VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP);
    CHECK_TRUE(list != strip);
}
