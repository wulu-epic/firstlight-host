#include "gpu/vulkan_draw.h"
#include "test_harness.h"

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
