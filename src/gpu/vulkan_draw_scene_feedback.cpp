#include "gpu/vulkan_draw.h"

#include <utility>

namespace fl::gpu {

void VulkanDrawRenderer::CopySceneTarget(ChainTarget& source, ChainTarget& destination) {
    if (source.layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        Barrier(rt_, cmd_, source.img, source.layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        source.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    }
    Barrier(rt_, cmd_, destination.img, destination.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            destination.valid ? VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT : 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    destination.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkImageCopy copy{};
    copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.extent = {static_cast<uint32_t>(destination.w), static_cast<uint32_t>(destination.h), 1};
    rt_.vkCmdCopyImage(cmd_, source.img, source.layout, destination.img, destination.layout, 1, &copy);
}

bool VulkanDrawRenderer::PublishSceneTargets(const std::array<uint64_t, 3>& previous,
                                              const std::array<uint64_t, 3>& rendered) {
    if (!alive() || dormant()) return false;
    std::lock_guard submitLock(submitM_);
    {
        std::lock_guard jobLock(jobM_);
        job_ = Job{};
        job_.kind = InputKind::ScenePublish;
        job_.previousScenePages = previous;
        job_.renderedScenePages = rendered;
    }
    return PostJob();
}

bool VulkanDrawRenderer::PublishSceneTargetsOnGpu() {
    if (!FlushChainBatch()) return false;
    std::array<ChainTarget*, 3> previous{}, rendered{};
    for (unsigned i = 0; i < previous.size(); ++i) {
        previous[i] = FindChainTarget(job_.previousScenePages[i]);
        rendered[i] = FindChainTarget(job_.renderedScenePages[i]);
        if (!previous[i] || !rendered[i] || !rendered[i]->valid || previous[i] == rendered[i] ||
            previous[i]->format != rendered[i]->format || previous[i]->w != rendered[i]->w ||
            previous[i]->h != rendered[i]->h) return false;
    }
    for (unsigned i = 0; i < previous.size(); ++i) std::swap(previous[i]->page, rendered[i]->page);
    return true;
}

}  // namespace fl::gpu
