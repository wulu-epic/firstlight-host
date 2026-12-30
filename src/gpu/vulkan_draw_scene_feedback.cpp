#include "gpu/vulkan_draw.h"

#include <algorithm>
#include <utility>

namespace fl::gpu {

void VulkanDrawRenderer::CopySceneTarget(ChainTarget& source, ChainTarget& destination) {
    if (source.layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
        Barrier(rt_, cmd_, source.img, source.layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        source.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    }
    const auto oldLayout = destination.valid ? destination.layout : VK_IMAGE_LAYOUT_UNDEFINED;
    Barrier(rt_, cmd_, destination.img, oldLayout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            destination.valid ? VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT : 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    destination.layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkImageCopy copy{};
    copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.extent = {static_cast<uint32_t>(destination.w), static_cast<uint32_t>(destination.h), 1};
    rt_.vkCmdCopyImage(cmd_, source.img, source.layout, destination.img, destination.layout, 1, &copy);
}

bool VulkanDrawRenderer::PublishSceneTargets(std::span<const uint64_t> previous,
                                              std::span<const uint64_t> rendered) {
    if (!alive() || dormant() || previous.empty() || previous.size() != rendered.size() ||
        previous.size() > job_.previousScenePages.size()) return false;
    std::lock_guard submitLock(submitM_);
    {
        std::lock_guard jobLock(jobM_);
        job_ = Job{};
        job_.kind = InputKind::ScenePublish;
        std::ranges::copy(previous, job_.previousScenePages.begin());
        std::ranges::copy(rendered, job_.renderedScenePages.begin());
        job_.scenePageCount = previous.size();
    }
    return PostJob();
}

bool VulkanDrawRenderer::PublishSceneTargetsOnGpu() {
    if (!FlushChainBatch()) return false;
    std::array<ChainTarget*, 3> previous{}, rendered{};
    for (size_t i = 0; i < job_.scenePageCount; ++i) {
        previous[i] = FindChainTarget(job_.previousScenePages[i]);
        rendered[i] = FindChainTarget(job_.renderedScenePages[i]);
        if (!previous[i] || !rendered[i] || !rendered[i]->valid || previous[i] == rendered[i] ||
            previous[i]->format != rendered[i]->format || previous[i]->w != rendered[i]->w ||
            previous[i]->h != rendered[i]->h) return false;
    }
    for (size_t i = 0; i < job_.scenePageCount; ++i) std::swap(previous[i]->page, rendered[i]->page);
    return true;
}

}  // namespace fl::gpu
