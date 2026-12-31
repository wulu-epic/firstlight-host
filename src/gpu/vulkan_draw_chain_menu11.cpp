// #11's descriptor-backed resources. Guest tiled data is accepted only
// when the copied span is zero; nonzero tiled input requires a detiler.
#include "gpu/vulkan_draw.h"

#include <cstring>
#include <span>

#include "gpu/menu11_resources.h"
#include "../base/log.h"
#include "../hle/libgnm_queue.h"

namespace fl::gpu {
namespace {
constexpr size_t kScalarCapacity = 65536;
constexpr size_t kMaxImageBytes = 32u * 1024u * 1024u;
}

bool VulkanDrawRenderer::EnsureMenu11Inputs(const DrawPlan& plan,
                                             const ChainRoute& route) {
    if (!fl::hle::ReadableRange(route.descPtrAddr, 128)) {
        job_.failureStage = "menu11 descriptor table unreadable";
        return false;
    }
    uint32_t table[32]{};
    std::memcpy(table, reinterpret_cast<const void*>(route.descPtrAddr), sizeof(table));
    const auto r = DecodeMenu11Resources(plan, table);
    if (!r) {
        job_.failureStage = "menu11 descriptor or sampler unsupported";
        return false;
    }
    if ((r->imagePrior.baseAddress >> 8) == plan.mrtBasePage ||
        (r->imageHistory.baseAddress >> 8) == plan.mrtBasePage) {
        job_.failureStage = "menu11 target aliases input";
        return false;
    }
    const auto priorPage = TitleFullHdrTargetPage(r->imagePrior.baseAddress >> 8,
        r->imagePrior.width, r->imagePrior.height, true);
    auto* prior = FindChainTarget(priorPage);
    if (!prior || !prior->valid || prior->format != VK_FORMAT_R16G16B16A16_SFLOAT ||
        prior->w != static_cast<int>(r->imagePrior.width) ||
        prior->h != static_cast<int>(r->imagePrior.height)) {
        job_.failureStage = "menu11 prior HDR input missing";
        return false;
    }
    if (prior->swapView == VK_NULL_HANDLE) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = prior->img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = prior->format;
        vi.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                         VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (rt_.vkCreateImageView(device_, &vi, nullptr, &prior->swapView) != VK_SUCCESS) {
            job_.failureStage = "menu11 prior swizzled view";
            return false;
        }
    }
    menu11PriorPage_ = priorPage;
    const GnmImageDescriptor* images[2] = {&r->imageEntry, &r->imageHistory};
    ProduceImage* targets[2] = {&menu11Entry_, &menu11History_};
    size_t sizes[2]{};
    VkImageView guestViews[2]{};
    size_t stageSize = 0;
    for (int i = 0; i < 2; ++i) {
        const auto& d = *images[i];
        const VkFormat format = i == 0 ? VK_FORMAT_R16G16B16A16_UNORM
                                       : VK_FORMAT_R16G16B16A16_SFLOAT;
        const uint64_t page = TitleFullHdrTargetPage(d.baseAddress >> 8, d.width, d.height,
            format == VK_FORMAT_R16G16B16A16_SFLOAT);
        menu11HostPages_[i] = 0;
        menu11StorageBytes_[i] = 0;
        if (auto* host = FindChainTarget(page); host && host->valid) {
            if (page == menu11PriorPage_ || (i == 1 && page == menu11HostPages_[0]) ||
                host->format != format || host->w != static_cast<int>(d.width) ||
                host->h != static_cast<int>(d.height)) {
                job_.failureStage = "menu11 host image incompatible or aliased";
                return false;
            }
            if (!host->swapView) {
                VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                vi.image = host->img;
                vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
                vi.format = host->format;
                vi.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                                 VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
                vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                if (rt_.vkCreateImageView(device_, &vi, nullptr, &host->swapView) != VK_SUCCESS) {
                    job_.failureStage = "menu11 host image view";
                    return false;
                }
            }
            menu11HostPages_[i] = page;
            static bool loggedHost[2] = {};
            if (!loggedHost[i]) {
                loggedHost[i] = true;
                FL_LOG("[g12-menu11] input=%d uses valid host target page=%llx", i,
                       static_cast<unsigned long long>(page));
            }
            guestViews[i] = host->swapView;
            continue;
        }
        sizes[i] = Menu11GuestStorageBytes(d);
        if (sizes[i] == 0 || sizes[i] > kMaxImageBytes ||
            !fl::hle::ReadableRange(d.baseAddress, sizes[i])) {
            job_.failureStage = "menu11 image guest range";
            return false;
        }
        auto& slot = *targets[i];
        if (slot.img == VK_NULL_HANDLE || slot.addr != d.baseAddress ||
            slot.w != d.width || slot.h != d.height || slot.pitch != d.pitch ||
            slot.format != format || slot.view == VK_NULL_HANDLE) {
            if (slot.view || slot.img)
                FlushChainBatch();
            // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
            if (slot.view) rt_.vkDestroyImageView(device_, slot.view, nullptr);
            if (slot.img) rt_.vkDestroyImage(device_, slot.img, nullptr);
            if (slot.mem) rt_.vkFreeMemory(device_, slot.mem, nullptr);
            slot = ProduceImage{};
            if (!AllocImage(d.width, d.height, format,
                            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            &slot.img, &slot.mem)) {
                job_.failureStage = "menu11 image allocation";
                return false;
            }
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = slot.img;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = format;
            vi.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                             VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            if (rt_.vkCreateImageView(device_, &vi, nullptr, &slot.view) != VK_SUCCESS) {
                job_.failureStage = "menu11 image view";
                return false;
            }
            slot.addr = d.baseAddress;
            slot.w = d.width;
            slot.h = d.height;
            slot.pitch = d.pitch;
            slot.format = format;
        }
        menu11StorageBytes_[i] = sizes[i];
        guestViews[i] = slot.view;
        stageSize += sizes[i];
    }
    if (stageSize && (produceStage_ == VK_NULL_HANDLE || produceStageBytes_ < stageSize)) {
        if (produceStage_) rt_.vkDestroyBuffer(device_, produceStage_, nullptr);
        if (produceStageMap_) rt_.vkUnmapMemory(device_, produceStageMem_);
        if (produceStageMem_) rt_.vkFreeMemory(device_, produceStageMem_, nullptr);
        produceStage_ = VK_NULL_HANDLE;
        produceStageMem_ = VK_NULL_HANDLE;
        produceStageMap_ = nullptr;
        produceStageBytes_ = 0;
        if (!AllocBuffer(stageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                         &produceStage_, &produceStageMem_, &produceStageMap_)) {
            job_.failureStage = "menu11 staging allocation";
            return false;
        }
        produceStageBytes_ = stageSize;
    }
    size_t offset = 0;
    for (int i = 0; i < 2; ++i) {
        if (menu11HostPages_[i]) continue;
        auto* dst = static_cast<uint8_t*>(produceStageMap_) + offset;
        std::memcpy(dst, reinterpret_cast<const void*>(images[i]->baseAddress), sizes[i]);
        if (!Menu11GuestImageIsUsable(*images[i], std::span(dst, sizes[i]))) {
            FL_LOG("[g12-menu11] guest input %d addr=%llx tile=%u bytes=%zu unsupported",
                   i, static_cast<unsigned long long>(images[i]->baseAddress),
                   images[i]->tileMode, sizes[i]);
            job_.failureStage = "menu11 nonzero tiled image needs detiling";
            return false;
        }
        offset += sizes[i];
    }
    const GnmBufferDescriptor* buffers[3] = {&r->scalar50, &r->scalar60, &r->scalar70};
    for (int i = 0; i < 3; ++i) {
        auto& slot = menu11Scalars_[i];
        if (!fl::hle::ReadableRange(buffers[i]->baseAddress, buffers[i]->ByteSize())) {
            job_.failureStage = "menu11 scalar guest range";
            return false;
        }
        if (slot.buffer == VK_NULL_HANDLE) {
            if (!AllocBuffer(kScalarCapacity, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                             &slot.buffer, &slot.memory, &slot.mapped)) {
                job_.failureStage = "menu11 scalar allocation";
                return false;
            }
            VkBufferViewCreateInfo vi{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
            vi.buffer = slot.buffer;
            vi.format = VK_FORMAT_R32_UINT;
            vi.range = kScalarCapacity;
            if (rt_.vkCreateBufferView(device_, &vi, nullptr, &slot.view) != VK_SUCCESS) {
                job_.failureStage = "menu11 scalar view";
                return false;
            }
        }
        if (!slot.view || !slot.mapped) return false;
        std::memcpy(slot.mapped, reinterpret_cast<const void*>(buffers[i]->baseAddress),
                    static_cast<size_t>(buffers[i]->ByteSize()));
    }
    for (int i = 0; i < 2; ++i) {
        VkSampler* out = i == 0 ? &menu11Point_ : &menu11Linear_;
        if (*out) continue;
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = i == 0 ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        si.minFilter = si.magFilter;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.maxLod = 15.99609375f;
        si.maxAnisotropy = 1.0f;
        if (rt_.vkCreateSampler(device_, &si, nullptr, out) != VK_SUCCESS) {
            job_.failureStage = "menu11 sampler allocation";
            return false;
        }
    }
    // Keep the table's SMRD reads coherent with the descriptors resolved above.
    std::memcpy(scalarMap_, table, sizeof(table));
    VkDescriptorImageInfo imageInfo[5]{};
    imageInfo[0] = {VK_NULL_HANDLE, guestViews[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfo[1] = {VK_NULL_HANDLE, prior->swapView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfo[2] = {VK_NULL_HANDLE, guestViews[1], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfo[3].sampler = menu11Point_;
    imageInfo[4].sampler = menu11Linear_;
    const uint32_t imageBindings[5] = {0, 6, 7, 1, 9};
    VkWriteDescriptorSet writes[8]{};
    for (int i = 0; i < 5; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = dset_;
        writes[i].dstBinding = imageBindings[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = i < 3 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLER;
        writes[i].pImageInfo = &imageInfo[i];
    }
    const uint32_t bufferBindings[3] = {8, 10, 11};
    for (int i = 0; i < 3; ++i) {
        auto& w = writes[i + 5];
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = dset_;
        w.dstBinding = bufferBindings[i];
        w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
        w.descriptorCount = 1;
        w.pTexelBufferView = &menu11Scalars_[i].view;
    }
    rt_.vkUpdateDescriptorSets(device_, 8, writes, 0, nullptr);
    return true;
}

bool VulkanDrawRenderer::RecordMenu11Uploads() {
    const ProduceImage* slots[2] = {&menu11Entry_, &menu11History_};
    size_t offset = 0;
    for (int i = 0; i < 2; ++i) {
        if (menu11HostPages_[i]) {
            auto* host = FindChainTarget(menu11HostPages_[i]);
            if (!host || !host->valid) return false;
            if (host->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
                Barrier(rt_, cmd_, host->img, host->layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                        VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            continue;
        }
        const auto* slot = slots[i];
        Barrier(rt_, cmd_, slot->img, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy copy{};
        copy.bufferOffset = offset;
        copy.bufferRowLength = slot->pitch;
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {slot->w, slot->h, 1};
        rt_.vkCmdCopyBufferToImage(cmd_, produceStage_, slot->img,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        Barrier(rt_, cmd_, slot->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        offset += menu11StorageBytes_[i];
    }
    auto* prior = FindChainTarget(menu11PriorPage_);
    if (!prior || !prior->valid) return false;
    if (prior->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        Barrier(rt_, cmd_, prior->img, prior->layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
    return true;
}

void VulkanDrawRenderer::DestroyMenu11Inputs() {
    for (auto* slot : {&menu11Entry_, &menu11History_}) {
        if (slot->view || slot->img) FlushChainBatch();
        // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
        if (slot->view) rt_.vkDestroyImageView(device_, slot->view, nullptr);
        if (slot->img) rt_.vkDestroyImage(device_, slot->img, nullptr);
        if (slot->mem) rt_.vkFreeMemory(device_, slot->mem, nullptr);
        *slot = ProduceImage{};
    }
    for (auto& slot : menu11Scalars_) {
        if (slot.view) rt_.vkDestroyBufferView(device_, slot.view, nullptr);
        if (slot.buffer) rt_.vkDestroyBuffer(device_, slot.buffer, nullptr);
        if (slot.mapped) rt_.vkUnmapMemory(device_, slot.memory);
        if (slot.memory) rt_.vkFreeMemory(device_, slot.memory, nullptr);
        slot = Menu11Buffer{};
    }
    if (menu11Point_) rt_.vkDestroySampler(device_, menu11Point_, nullptr);
    if (menu11Linear_) rt_.vkDestroySampler(device_, menu11Linear_, nullptr);
    menu11Point_ = menu11Linear_ = VK_NULL_HANDLE;
    menu11PriorPage_ = 0;
    menu11HostPages_[0] = menu11HostPages_[1] = 0;
    menu11StorageBytes_[0] = menu11StorageBytes_[1] = 0;
}

}  // namespace fl::gpu
