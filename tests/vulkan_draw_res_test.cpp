#include "gpu/vulkan_draw.h"
#include "gpu/nonzero_scan.h"
#include "gpu/texture_watch.h"
#include "gpu/vulkan_submit.h"
#include "gpu/readback_capacity.h"
#include "gpu/readback_format.h"
#include "gpu/ui_scalar_prepare.h"
#include "gpu/ui_texture_source.h"
#include "gpu/ui_effect_resources.h"
#include "gpu/ui_shader_interface.h"
#include "test_harness.h"
#include <vector>

TEST(vulkan_ui_compare_vertex_exports_second_varying) {
    CHECK_EQ(fl::gpu::UiShaderAdditionalParams(0x16da85100ull), 0x02u);
    CHECK_EQ(fl::gpu::UiShaderAdditionalParams(0x16daac500ull), 0x06u);
    CHECK_EQ(fl::gpu::UiShaderAdditionalParams(0x16da8de00ull), 0x7eu);
    CHECK_EQ(fl::gpu::UiShaderAdditionalParams(0x16da98300ull), 0u);
}

TEST(vulkan_readback_r32_is_diagnostic_only) {
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_R32_SFLOAT, false), 0u);
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_R32_SFLOAT, true), 4u);
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_R8_UNORM, false), 0u);
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_R8_UNORM, true), 1u);
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_R16G16_SFLOAT, true), 4u);
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_R16_SFLOAT, true), 2u);
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_R16G16_SFLOAT, false), 0u);
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_B8G8R8A8_UNORM, false), 4u);
    CHECK_EQ(fl::gpu::ReadbackPixelBytes(VK_FORMAT_R16G16B16A16_SFLOAT, false), 8u);
}

TEST(vulkan_flip_readback_preserves_display_target_after_small_ui_draws) {
    uint64_t page = 0;
    const auto consider = [&](uint64_t candidate, uint32_t w, uint32_t h, VkFormat format) {
        if (fl::gpu::CanReadbackDisplay(w, h, format)) page = candidate;
    };
    consider(1, 1920, 1080, VK_FORMAT_B8G8R8A8_UNORM);
    consider(2, 30, 16, VK_FORMAT_B8G8R8A8_UNORM);
    consider(3, 1920, 1080, VK_FORMAT_R16G16B16A16_SFLOAT);
    CHECK_EQ(page, 1u);
    consider(4, 1920, 1080, VK_FORMAT_UNDEFINED);
    CHECK_EQ(page, 4u);
}

TEST(vulkan_ui_effect_decodes_table_and_rejects_short_scalar) {
    uint32_t table[16] = {0x017a1f00, 0x00c00000, 0x710dc77f, 0x94e00f2e,
                          0x00efe000, 0, 0, 0,
                          0xca6babf0, 0x00100000, 58, 0x20077fac};
    const auto resources = fl::gpu::DecodeUiEffectTable(table);
    CHECK(resources.has_value());
    CHECK_EQ(resources->image.baseAddress, 0x17a1f0000ull);
    CHECK_EQ(resources->scalar.baseAddress, 0xca6babf0ull);
    CHECK_EQ(resources->scalar.ByteSize(), 928u);
    table[10] = 56;
    CHECK(!fl::gpu::DecodeUiEffectTable(table).has_value());
    CHECK(fl::gpu::DecodeUiEffectTable(table, 21).has_value());
    table[10] = 5;
    CHECK(!fl::gpu::DecodeUiEffectTable(table, 21).has_value());
}

TEST(vulkan_ui_mip_table_rejects_short_constants) {
    uint32_t words[32]{};
    for (unsigned i = 0; i < 3; ++i) {
        words[i * 8] = 0x10000 + i;
        words[i * 8 + 1] = 0x1cc00000;
        words[i * 8 + 3] = 0x94e00f2e;
    }
    words[24] = 0x200000;
    words[25] = 0x00100000;
    words[26] = 8;
    words[27] = 0x20077fac;
    const auto resources = fl::gpu::DecodeUiMipTable(words);
    CHECK(resources.has_value());
    CHECK_EQ(resources->images[1].baseAddress, 0x1000100u);
    CHECK_EQ(resources->scalar.ByteSize(), 128u);
    words[19] = 0;
    CHECK(!fl::gpu::DecodeUiMipTable(words).has_value());
    words[19] = 0x94e00f2e;
    words[26] = 7;
    CHECK(!fl::gpu::DecodeUiMipTable(words).has_value());
}

TEST(vulkan_ui_final_table_checks_degamma_sampler_and_image_formats) {
    uint32_t words[36]{};
    const uint32_t formats[] = {0x00a00000, 0x1c500000, 0x1c200000, 0x1c200000};
    const uint32_t selections[] = {0x94e00f2e, 0x94e0022c, 0x94e00204, 0x94e00204};
    for (unsigned i = 0; i < 4; ++i) {
        words[i * 8] = 0x10000 + i;
        words[i * 8 + 1] = formats[i];
        words[i * 8 + 3] = selections[i];
    }
    words[32] = 0x00100892;
    words[33] = 0x00fff000;
    words[34] = 0x05000000;
    const auto resources = fl::gpu::DecodeUiFinalTable(words);
    CHECK(resources.has_value());
    CHECK_EQ((*resources)[2].dataFormat, 2u);
    words[32] ^= 1u << 20;
    CHECK(!fl::gpu::DecodeUiFinalTable(words).has_value());
}

TEST(vulkan_ui_tile_validates_both_indirect_scalar_ranges) {
    uint32_t words[8] = {0x10001000, 0x00100000, 15, 0x20077fac,
                         0x10002000, 0x00100000, 5, 0x20077fac};
    const auto buffers = fl::gpu::DecodeUiTileScalars(words);
    CHECK(buffers.has_value());
    CHECK_EQ((*buffers)[0].ByteSize(), 240u);
    CHECK_EQ((*buffers)[1].ByteSize(), 80u);
    words[6] = 4;
    CHECK(!fl::gpu::DecodeUiTileScalars(words));
    words[6] = 5;
    words[2] = 14;
    CHECK(!fl::gpu::DecodeUiTileScalars(words));
}

TEST(vulkan_ui_linear_r8_requires_tightly_packed_untiled_storage) {
    fl::gpu::GnmImageDescriptor image{.width = 64, .height = 64, .depth = 1,
        .pitch = 64, .dataFormat = 1, .numberFormat = 0, .type = 9, .tileMode = 8,
        .destinationSelect = {4, 4, 4, 4}};
    CHECK_EQ(fl::gpu::UiLinearR8Bytes(image), 4096u);
    image.pitch = 128;
    CHECK_EQ(fl::gpu::UiLinearR8Bytes(image), 0u);
    image.pitch = 64;
    image.tileMode = 14;
    CHECK_EQ(fl::gpu::UiLinearR8Bytes(image), 0u);
}

TEST(vulkan_ui_gather_table_decodes_both_images_and_scalar) {
    uint32_t table[24] = {0x01852100, 0x1c400000, 0x7086c3bf, 0x94e00204,
                          0x007fe000, 0, 0, 0,
                          0x01854500, 0x00100000, 0x7086c3bf, 0x94e00204,
                          0x007fe000, 0, 0, 0,
                          0x892, 0xfff000, 0x06500000, 0,
                          0xc8ebc760, 0x00100000, 58, 0x20077fac};
    const auto resources = fl::gpu::DecodeUiGatherTable(table);
    CHECK(resources.has_value());
    CHECK_EQ(resources->images[0].baseAddress, 0x185210000ull);
    CHECK_EQ(resources->images[1].baseAddress, 0x185450000ull);
    CHECK_EQ(resources->images[1].dataFormat, 1u);
    CHECK_EQ(resources->images[1].numberFormat, 0u);
    CHECK_EQ(resources->scalar.ByteSize(), 928u);
    table[22] = 57;
    CHECK(!fl::gpu::DecodeUiGatherTable(table).has_value());
}

TEST(vulkan_ui_r32_tiled_payload_includes_pitch_padding) {
    CHECK_EQ(fl::gpu::UiTiledR32Bytes(4, 7, 0, 1920, 1080, 2048), 8847360u);
    CHECK_EQ(fl::gpu::UiTiledR32Bytes(4, 7, 0, 1920, 1080, 1919), 0u);
    CHECK_EQ(fl::gpu::UiTiledR32Bytes(4, 0, 0, 1920, 1080, 2048), 0u);
    CHECK_EQ(fl::gpu::UiTiledR32Bytes(4, 7, 8, 1920, 1080, 2048), 0u);
    CHECK_EQ(fl::gpu::UiTiledR32PaddedBytes(4, 7, 0, 1920, 1080, 2048), 8912896u);
}

TEST(vulkan_ui_effect_zero_scan_covers_padded_tile_footprint) {
    CHECK_EQ(fl::gpu::UiEffectTiledFootprint(12, 0, 14, 1920, 1080, 1920),
             16711680u);
    CHECK_EQ(fl::gpu::UiEffectTiledFootprint(12, 0, 14, 1920, 1080, 1919), 0u);
    CHECK_EQ(fl::gpu::UiEffectTiledFootprint(12, 0, 8, 1920, 1080, 1920), 0u);
}

TEST(vulkan_ui_scalar_is_prepared_without_prior_writer) {
    int ensure = 0, upload = 0, bind = 0;
    CHECK(fl::gpu::PrepareUiScalar(true, [&] { ++ensure; return true; },
                                   [&] { ++upload; }, [&] { ++bind; }));
    CHECK_EQ(ensure, 1);
    CHECK_EQ(upload, 1);
    CHECK_EQ(bind, 1);
    CHECK(!fl::gpu::PrepareUiScalar(true, [&] { ++ensure; return false; },
                                    [&] { ++upload; }, [&] { ++bind; }));
    CHECK_EQ(upload, 1);
    CHECK_EQ(bind, 1);
    CHECK(!fl::gpu::PrepareUiScalar(false, [&] { ++ensure; return true; },
                                    [&] { ++upload; }, [&] { ++bind; }));
    CHECK_EQ(ensure, 2);
}

TEST(vulkan_readback_grows_for_larger_previous_target) {
    size_t capacity = 960u * 540u * 4u;
    int allocations = 0;
    const auto grow = [&](size_t bytes) { ++allocations; return bytes == 1920u * 1080u * 4u; };
    CHECK(fl::gpu::EnsureReadbackCapacity(capacity, 1920u * 1080u * 4u, grow));
    CHECK_EQ(capacity, 1920u * 1080u * 4u);
    CHECK(fl::gpu::EnsureReadbackCapacity(capacity, 960u * 540u * 4u, grow));
    CHECK_EQ(allocations, 1);
    CHECK(!fl::gpu::EnsureReadbackCapacity(capacity, 1920u * 1080u * 8u, grow));
    CHECK_EQ(capacity, 1920u * 1080u * 4u);
}

TEST(vulkan_upload_reports_submit_and_wait_failures) {
    using namespace fl::gpu;
    int waits = 0;
    const auto wait = [&] { ++waits; return VK_SUCCESS; };
    const auto rejected = SubmitAndWait([] { return VK_ERROR_DEVICE_LOST; }, wait);
    CHECK_EQ(rejected.result, VK_ERROR_DEVICE_LOST);
    CHECK(rejected.stage == QueueSubmitStage::Submit);
    CHECK_EQ(waits, 0);
    const auto lost = SubmitAndWait([] { return VK_SUCCESS; },
                                    [] { return VK_ERROR_DEVICE_LOST; });
    CHECK_EQ(lost.result, VK_ERROR_DEVICE_LOST);
    CHECK(lost.stage == QueueSubmitStage::Wait);
    const auto done = SubmitAndWait([] { return VK_SUCCESS; }, wait);
    CHECK_EQ(done.result, VK_SUCCESS);
    CHECK(done.stage == QueueSubmitStage::Complete);
    CHECK_EQ(waits, 1);
}

TEST(vulkan_producer_nonzero_scan_finds_exact_first_byte) {
    std::vector<uint8_t> bytes(8195, 0);
    size_t offset = 77;
    CHECK(!fl::gpu::FirstNonZero(bytes.data() + 1, 8194, &offset));
    CHECK_EQ(offset, 77u);
    bytes[4097] = 2;
    bytes[8194] = 1;
    CHECK(fl::gpu::FirstNonZero(bytes.data() + 1, 8194, &offset));
    CHECK_EQ(offset, 4096u);
    bytes[4097] = 0;
    CHECK(fl::gpu::FirstNonZero(bytes.data() + 1, 8194, &offset));
    CHECK_EQ(offset, 8193u);
    CHECK(!fl::gpu::FirstNonZero(bytes.data(), 0, &offset));
}

TEST(vulkan_draw_readback_prefers_cached_coherent_memory) {
    constexpr VkMemoryPropertyFlags required =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    constexpr VkMemoryPropertyFlags cached = VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    VkPhysicalDeviceMemoryProperties memory{};
    memory.memoryTypeCount = 3;
    memory.memoryTypes[0].propertyFlags = required;
    memory.memoryTypes[1].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | cached;
    memory.memoryTypes[2].propertyFlags = required | cached;

    CHECK_EQ(fl::gpu::FindDrawMemoryType(memory, 0b111, required, cached), 2u);
    CHECK_EQ(fl::gpu::FindDrawMemoryType(memory, 0b011, required, cached), 0u);
    CHECK_EQ(fl::gpu::FindDrawMemoryType(memory, 0b010, required, cached), UINT32_MAX);
    CHECK_EQ(fl::gpu::FindDrawMemoryType(memory, 0b111, required), 0u);
}

TEST(vulkan_title_probe_uses_eight_bytes_for_float16_target) {
    fl::gpu::DrawPlan plan{};
    plan.color0.info = 0x40f30;
    CHECK_EQ(fl::gpu::VulkanDrawRenderer::ScalarProbePixelBytes(plan), 8u);
    plan.color0.info = 0x8828;
    CHECK_EQ(fl::gpu::VulkanDrawRenderer::ScalarProbePixelBytes(plan), 4u);
    plan.color0.info = 0;
    CHECK_EQ(fl::gpu::VulkanDrawRenderer::ScalarProbePixelBytes(plan), 0u);
}
TEST(texture_watch_checks_both_windows_before_reading) {
    constexpr size_t mid = 4096;
    std::vector<uint32_t> words(mid / 4 + 16, 0);
    const auto base = reinterpret_cast<uintptr_t>(words.data());
    auto truncated = [&](uintptr_t address, size_t bytes) {
        return address - base + bytes <= mid + 4;
    };
    CHECK(!fl::gpu::ReadTextureWatch(base, mid, truncated).has_value());
    auto complete = [&](uintptr_t address, size_t bytes) {
        return address - base + bytes <= words.size() * sizeof(uint32_t);
    };
    CHECK(fl::gpu::ReadTextureWatch(base, mid, complete)->zero);
    words.back() = 1;
    const auto sample = fl::gpu::ReadTextureWatch(base, mid, complete);
    CHECK(sample.has_value());
    CHECK(!sample->zero);
    CHECK_EQ(sample->mid, 1u);
}
