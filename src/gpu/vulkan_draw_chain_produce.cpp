// Investigation 12: the upstream HDR producer pass's input half
// (G12-104..133). The producer PS (16da8c900) samples three images
// across its two group0 descriptor epochs and one group3 epoch, plus
// two scalar buffers (the s8 V# and the s12 descriptor-pointer
// memory), and writes the float16 page the HDR composite consumes.
// The entry T#'s measured shape is a 1920x1080 R32_FLOAT image with
// tile mode 0 (DEPTH_2D_THIN_64 - opengnm second source; G12-112).
// Tiled inputs with NON-ZERO content fail closed (no detiler exists;
// sampling linear bytes of a tiled surface would fabricate pixels -
// the atlas reader's precedent). Zero content is tiling-invariant.
#include "gpu/vulkan_draw.h"

#include <cstring>

#include "../base/log.h"
#include "../hle/libgnm_queue.h"
#include "gpu/gnm_image_descriptor.h"

namespace fl::gpu {
namespace {
// The measured producer input formats (G12-112/130 + the opengnm SQ
// data-format numbering: 1 = 8, 3 = 8_8, 4 = 32, 12 = 16_16_16_16;
// number formats: 4 = uint, 7 = float).
VkFormat ProduceVkFormat(uint32_t dataFormat, uint32_t numberFormat) {
    if (dataFormat == 4 && numberFormat == 7)
        return VK_FORMAT_R32_SFLOAT;
    if (dataFormat == 1 && numberFormat == 4) return VK_FORMAT_R8_UINT;
    if (dataFormat == 12 && numberFormat == 7)
        return VK_FORMAT_R16G16B16A16_SFLOAT;
    return VK_FORMAT_UNDEFINED;
}

// Tile modes known to carry linear bytes in practice: the display
// linear pair. The video T#s (tile 14) carried linear decoder bytes -
// the tile field is not authoritative for CPU-written surfaces - so a
// tiled mode is a warning, not a rejection (the nonzero gate below is
// what refuses garbage).
bool TileModeLikelyLinear(uint32_t tileMode) {
    return tileMode == 8 || tileMode == 0x1f;
}

constexpr uint32_t kMaxProduceDim = 1920;
constexpr size_t kProduceS2Bytes = 256;

size_t RowBytes(uint32_t pitch, VkFormat format) {
    const uint32_t bpp = format == VK_FORMAT_R32_SFLOAT ? 4
        : format == VK_FORMAT_R16G16B16A16_SFLOAT ? 8
        : format == VK_FORMAT_R8_UINT ? 1 : 0;
    return static_cast<size_t>(pitch) * bpp;
}

bool FirstNonZero(const void* bytes, size_t count, size_t* outOffset) {
    const uint8_t* p = static_cast<const uint8_t*>(bytes);
    for (size_t i = 0; i < count; ++i) {
        if (p[i] != 0) {
            *outOffset = i;
            return true;
        }
    }
    return false;
}
}  // namespace

// Ensures the three producer input images (recreated when a decoded
// descriptor changes), refreshes both scalar buffers from guest
// memory, and stages the uploads. Fails closed on unsupported
// formats/extents, unreadable memory, or nonzero tiled content.
bool VulkanDrawRenderer::EnsureProduceInputs(const DrawPlan& plan,
                                             const ChainRoute& route,
                                             VkImageView* outEntryView) {
    const auto entry = DecodeGnmImageDescriptor(
        std::span(plan.userDataPs).first<8>());
    if (!entry) {
        job_.failureStage = "producer entry T#";
        return false;
    }
    if (route.descPtrAddr < 0x1000000ull ||
        !fl::hle::ReadableRange(route.descPtrAddr, 64)) {
        job_.failureStage = "producer descriptor pointer unreadable";
        return false;
    }
    uint32_t blocks[16] = {};
    std::memcpy(blocks, reinterpret_cast<const void*>(route.descPtrAddr),
                sizeof blocks);
    const auto epoch1 = DecodeGnmImageDescriptor(
        std::span<const uint32_t, 8>(blocks + 8, 8));   // SMRD d26: ptr +8 dwords -> s0:s7
    const auto group3 = DecodeGnmImageDescriptor(
        std::span<const uint32_t, 8>(blocks + 0, 8));   // SMRD d27: ptr +0 -> s12:s19
    if (!epoch1 || !group3) {
        job_.failureStage = "producer reloaded T# decode";
        return false;
    }
    const GnmImageDescriptor* descs[3] = {&*entry, &*epoch1, &*group3};
    ProduceImage* slots[3] = {&produceEntry_, &produceEpoch1_,
                              &produceGroup3_};
    size_t stageNeed = 0;
    struct Upload {
        VkFormat format;
        uint32_t w, h, pitch;
        uint64_t addr;
        size_t stageOffset;
        bool tiled;
    } uploads[3] = {};
    for (int i = 0; i < 3; ++i) {
        const auto& d = *descs[i];
        const VkFormat format = ProduceVkFormat(d.dataFormat, d.numberFormat);
        if (format == VK_FORMAT_UNDEFINED || d.width == 0 ||
            d.width > kMaxProduceDim || d.height == 0 ||
            d.height > kMaxProduceDim || d.pitch < d.width) {
            job_.failureStage = "producer input format or extent";
            return false;
        }
        const size_t bytes = RowBytes(d.pitch, format) * d.height;
        auto* slot = slots[i];
        if (!slot->ok() || slot->addr != d.baseAddress ||
            slot->w != d.width || slot->h != d.height ||
            slot->pitch != d.pitch || slot->format != format) {
            if (slot->ok()) {
                if (slot->view != VK_NULL_HANDLE)
                    rt_.vkDestroyImageView(device_, slot->view, nullptr);
                rt_.vkDestroyImage(device_, slot->img, nullptr);
                rt_.vkFreeMemory(device_, slot->mem, nullptr);
                *slot = ProduceImage{};
            }
            if (!AllocImage(d.width, d.height, format,
                            VK_IMAGE_USAGE_SAMPLED_BIT |
                                VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            &slot->img, &slot->mem)) {
                job_.failureStage = "producer input image allocation";
                return false;
            }
            VkImageViewCreateInfo vi{
                VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = slot->img;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = format;
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            if (rt_.vkCreateImageView(device_, &vi, nullptr, &slot->view) !=
                VK_SUCCESS) {
                job_.failureStage = "producer input image view";
                return false;
            }
            slot->addr = d.baseAddress;
            slot->w = d.width;
            slot->h = d.height;
            slot->pitch = d.pitch;
            slot->format = format;
        }
        if (!fl::hle::ReadableRange(d.baseAddress, bytes)) {
            job_.failureStage = "producer input guest range";
            return false;
        }
        uploads[i] = {format, d.width, d.height, d.pitch, d.baseAddress,
                      stageNeed, !TileModeLikelyLinear(d.tileMode)};
        stageNeed += bytes;
    }
    // The dedicated staging: the producer's inputs exceed the target-
    // sized shared stage (the 1920x1080 R32F entry alone is 8.6 MB).
    if (produceStage_ == VK_NULL_HANDLE ||
        produceStageBytes_ < stageNeed) {
        if (produceStage_ != VK_NULL_HANDLE) {
            rt_.vkDestroyBuffer(device_, produceStage_, nullptr);
            if (produceStageMap_ != nullptr)
                rt_.vkUnmapMemory(device_, produceStageMem_);
            rt_.vkFreeMemory(device_, produceStageMem_, nullptr);
            produceStage_ = VK_NULL_HANDLE;
            produceStageMap_ = nullptr;
        }
        if (!AllocBuffer(stageNeed, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                         &produceStage_, &produceStageMem_,
                         &produceStageMap_)) {
            job_.failureStage = "producer staging allocation";
            return false;
        }
        produceStageBytes_ = stageNeed;
    }
    // Stage + the nonzero gate: a tiled input with nonzero content
    // would sample as garbage without a detiler - refuse it loudly.
    for (int i = 0; i < 3; ++i) {
        const auto& u = uploads[i];
        std::memcpy(static_cast<uint8_t*>(produceStageMap_) + u.stageOffset,
                    reinterpret_cast<const void*>(u.addr),
                    RowBytes(u.pitch, u.format) * u.h);
        size_t nonzeroOffset = 0;
        if (u.tiled &&
            FirstNonZero(static_cast<uint8_t*>(produceStageMap_) +
                             u.stageOffset,
                         RowBytes(u.pitch, u.format) * u.h,
                         &nonzeroOffset)) {
            static bool tiledLogged = false;
            if (!tiledLogged) {
                tiledLogged = true;
                FL_LOG("[g12-produce] tiled input NONZERO - detile "
                       "unsupported, pass fails closed: addr=%llx "
                       "%ux%u pitch=%u tile bytes-nonzero-at=%zu",
                       static_cast<unsigned long long>(u.addr), u.w, u.h,
                       u.pitch, nonzeroOffset);
            }
            job_.failureStage = "producer tiled input nonzero";
            return false;
        }
    }
    // The s12 scalar buffer (binding 8): the SMRD s_load block memory.
    if (produceS2Buf_ == VK_NULL_HANDLE) {
        if (!AllocBuffer(kProduceS2Bytes,
                         VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                         &produceS2Buf_, &produceS2Mem_, &produceS2Map_)) {
            job_.failureStage = "producer s2 buffer allocation";
            return false;
        }
        VkBufferViewCreateInfo view{
            VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
        view.buffer = produceS2Buf_;
        view.format = VK_FORMAT_R32_UINT;
        view.range = kProduceS2Bytes;
        if (rt_.vkCreateBufferView(device_, &view, nullptr,
                                   &produceS2View_) != VK_SUCCESS) {
            job_.failureStage = "producer s2 buffer view";
            return false;
        }
    }
    std::memcpy(produceS2Map_, reinterpret_cast<const void*>(
                                   route.descPtrAddr),
                size_t{64});
    // Descriptor writes: 6 = epoch1 view, 7 = group3 view, 8 = the
    // s12 memory (binding 0 = entry and 3 = s8 ride EnsureChainInputs).
    VkWriteDescriptorSet writes[3] = {};
    VkDescriptorImageInfo infos[2] = {};
    const VkImageView views[2] = {produceEpoch1_.view, produceGroup3_.view};
    for (int i = 0; i < 2; ++i) {
        infos[i].imageView = views[i];
        infos[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = dset_;
        writes[i].dstBinding = i == 0 ? 6 : 7;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[i].descriptorCount = 1;
        writes[i].pImageInfo = &infos[i];
    }
    VkBufferView s2View = produceS2View_;
    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = dset_;
    writes[2].dstBinding = 8;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[2].descriptorCount = 1;
    writes[2].pTexelBufferView = &s2View;
    rt_.vkUpdateDescriptorSets(device_, 3, writes, 0, nullptr);
    if (outEntryView != nullptr) *outEntryView = produceEntry_.view;
    return true;
}

// Records the three staged uploads + sampling barriers. Called inside
// the chain command recording, after the render-pass-independent work.
bool VulkanDrawRenderer::RecordProduceUploads(const ChainRoute& route) {
    (void)route;
    const ProduceImage* slots[3] = {&produceEntry_, &produceEpoch1_,
                                    &produceGroup3_};
    size_t stageOffset = 0;
    for (int i = 0; i < 3; ++i) {
        const auto& s = *slots[i];
        const size_t bytes = RowBytes(s.pitch, s.format) * s.h;
        Barrier(rt_, cmd_, s.img, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {s.w, s.h, 1};
        copy.bufferRowLength = s.pitch;
        copy.bufferOffset = static_cast<VkDeviceSize>(stageOffset);
        rt_.vkCmdCopyBufferToImage(cmd_, produceStage_, s.img,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                                   &copy);
        Barrier(rt_, cmd_, s.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        stageOffset += bytes;
    }
    return true;
}

void VulkanDrawRenderer::DestroyProduceInputs() {
    if (device_ == VK_NULL_HANDLE) return;
    for (auto* slot : {&produceEntry_, &produceEpoch1_, &produceGroup3_}) {
        if (slot->view != VK_NULL_HANDLE)
            rt_.vkDestroyImageView(device_, slot->view, nullptr);
        if (slot->img != VK_NULL_HANDLE)
            rt_.vkDestroyImage(device_, slot->img, nullptr);
        if (slot->mem != VK_NULL_HANDLE)
            rt_.vkFreeMemory(device_, slot->mem, nullptr);
        *slot = ProduceImage{};
    }
    if (produceStage_ != VK_NULL_HANDLE) {
        rt_.vkDestroyBuffer(device_, produceStage_, nullptr);
        produceStage_ = VK_NULL_HANDLE;
    }
    if (produceStageMap_ != nullptr) {
        rt_.vkUnmapMemory(device_, produceStageMem_);
        rt_.vkFreeMemory(device_, produceStageMem_, nullptr);
        produceStageMem_ = VK_NULL_HANDLE;
        produceStageMap_ = nullptr;
    }
    if (produceS2View_ != VK_NULL_HANDLE) {
        rt_.vkDestroyBufferView(device_, produceS2View_, nullptr);
        produceS2View_ = VK_NULL_HANDLE;
    }
    if (produceS2Buf_ != VK_NULL_HANDLE) {
        rt_.vkDestroyBuffer(device_, produceS2Buf_, nullptr);
        produceS2Buf_ = VK_NULL_HANDLE;
    }
    if (produceS2Map_ != nullptr) {
        rt_.vkUnmapMemory(device_, produceS2Mem_);
        produceS2Map_ = nullptr;
    }
    if (produceS2Mem_ != VK_NULL_HANDLE) {
        rt_.vkFreeMemory(device_, produceS2Mem_, nullptr);
        produceS2Mem_ = VK_NULL_HANDLE;
    }
    produceStageBytes_ = 0;
}

}  // namespace fl::gpu
