// G7 investigation 11: the atlas draw's sampled BC texture. The
// observed UI-atlas descriptors are BC1/BC3 (data formats 35/37,
// formats.md) - Vulkan samples BC natively, so the path uploads the
// guest's block data into a compressed image (linear byte size via
// ComputeGnmImageLinearLayout; the observed 1x1 BC1 is one block, so
// the tile-mode question cannot arise at the measured sizes).
#include "gpu/vulkan_draw.h"

#include <cstring>

#include "../base/log.h"
#include "../hle/libgnm_queue.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/ui_texture_source.h"

namespace fl::gpu {
namespace {
// The observed BC pair (formats.md "Observed BC image formats"): the
// helper supports exactly these data/number format pairs.
VkFormat ChainVulkanFormat(uint32_t dataFormat) {
    switch (dataFormat) {
        case 35: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
        case 37: return VK_FORMAT_BC3_UNORM_BLOCK;
        default: return VK_FORMAT_UNDEFINED;
    }
}

constexpr uint32_t kTexBlock = 4;

}  // namespace

bool VulkanDrawRenderer::EnsureChainTex(const ChainRoute& route,
                                        bool* outUpload, uint64_t* outAddr,
                                        uint32_t* outW, uint32_t* outH,
                                        size_t* outBytes) {
    *outUpload = false;
    const bool uiR32 = route.cls == ChainPassClass::kUiDraw &&
                       route.texDataFormat == 4 && route.texNumberFormat == 7 &&
                       route.texTileMode == 0;
    const bool bloomBc6 = route.texDataFormat == 40 && IsTitleHdrBloom(job_.plan);
    size_t r8Bytes = 0;
    if (route.cls == ChainPassClass::kUiDraw && route.texDataFormat == 1) {
        const auto desc = DecodeGnmImageDescriptor(std::span(job_.plan.userDataPs).first<8>());
        if (desc) r8Bytes = UiLinearR8Bytes(*desc);
    }
    if (!uiR32 && !r8Bytes && !bloomBc6 && ChainVulkanFormat(route.texDataFormat) == VK_FORMAT_UNDEFINED) {
        job_.failureStage = "unsupported atlas data format";
        return false;
    }
    if (route.texAddr == 0 || route.texWidth == 0 || route.texHeight == 0) {
        job_.failureStage = "invalid atlas address or dimensions";
        return false;
    }
    if (chainTexImage_ != VK_NULL_HANDLE && chainTexAddr_ == route.texAddr &&
        chainTexW_ == route.texWidth && chainTexH_ == route.texHeight &&
        chainTexFmt_ == route.texDataFormat) {
        *outAddr = chainTexAddr_;
        *outW = chainTexW_;
        *outH = chainTexH_;
        *outBytes = chainTexBytes_;
        *outUpload = r8Bytes != 0;
        return true;
    }
    // (Re)create for the draw's texture (the atlas descriptors rotate).
    if (chainTexImage_ != VK_NULL_HANDLE) {
        if (chainTexView_ != VK_NULL_HANDLE || chainTexImage_ != VK_NULL_HANDLE)
            FlushChainBatch();
        // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
        if (chainTexView_ != VK_NULL_HANDLE) {
            rt_.vkDestroyImageView(device_, chainTexView_, nullptr);
            chainTexView_ = VK_NULL_HANDLE;
        }
        rt_.vkDestroyImage(device_, chainTexImage_, nullptr);
        chainTexImage_ = VK_NULL_HANDLE;
        rt_.vkFreeMemory(device_, chainTexMem_, nullptr);
        chainTexMem_ = VK_NULL_HANDLE;
    }
    const VkFormat format = uiR32 ? VK_FORMAT_R32_SFLOAT :
                            r8Bytes ? VK_FORMAT_R8_UNORM :
                            bloomBc6 ? VK_FORMAT_BC6H_UFLOAT_BLOCK : ChainVulkanFormat(route.texDataFormat);
    if (uiR32) {
        if (!AllocImage(route.texWidth, route.texHeight, format,
                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                        &chainTexImage_, &chainTexMem_)) {
            job_.failureStage = "ui R32 image allocation";
            return false;
        }
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = chainTexImage_;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (rt_.vkCreateImageView(device_, &vi, nullptr, &chainTexView_) != VK_SUCCESS) {
            job_.failureStage = "ui R32 image view";
            return false;
        }
        chainTexAddr_ = route.texAddr;
        chainTexW_ = route.texWidth;
        chainTexH_ = route.texHeight;
        chainTexFmt_ = route.texDataFormat;
        chainTexBytes_ = 0;
        *outUpload = true;
        *outAddr = chainTexAddr_;
        *outW = chainTexW_;
        *outH = chainTexH_;
        *outBytes = 0;
        return true;
    }
    auto blocks = DescribeGnmImageFormat(route.texDataFormat, 0);
    if (r8Bytes) blocks = GnmImageFormatInfo{1, 1, 1};
    if (bloomBc6) blocks = GnmImageFormatInfo{4, 4, 16};
    if (!blocks) {
        job_.failureStage = "atlas format description";
        return false;
    }
    const auto linear = ComputeGnmImageLinearLayout(
        route.texWidth, route.texHeight, 1, *blocks);
    if (!linear) {
        job_.failureStage = "atlas linear layout";
        return false;
    }
    // Compressed images need block-aligned extents (round up; the
    // copy covers the whole image).
    const uint32_t blockExtent = r8Bytes ? 1 : kTexBlock;
    const uint32_t w = (route.texWidth + blockExtent - 1) / blockExtent * blockExtent;
    const uint32_t h = (route.texHeight + blockExtent - 1) / blockExtent * blockExtent;
    if (!AllocImage(w, h, format,
                    VK_IMAGE_USAGE_SAMPLED_BIT |
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    &chainTexImage_, &chainTexMem_)) {
        job_.failureStage = "atlas Vulkan image allocation";
        return false;
    }
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = chainTexImage_;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    if (r8Bytes) {
        vi.components = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R,
                         VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R};
    }
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (rt_.vkCreateImageView(device_, &vi, nullptr, &chainTexView_) !=
        VK_SUCCESS) {
        job_.failureStage = "atlas image-view creation";
        return false;
    }
    if (linear->byteSize > stageBytes()) {
        job_.failureStage = "atlas payload exceeds staging buffer";
        return false;
    }
    chainTexAddr_ = route.texAddr;
    chainTexW_ = w;
    chainTexH_ = h;
    chainTexFmt_ = route.texDataFormat;
    chainTexBytes_ = linear->byteSize;
    *outUpload = true;
    *outAddr = chainTexAddr_;
    *outW = chainTexW_;
    *outH = chainTexH_;
    *outBytes = chainTexBytes_;
    return true;
}

void VulkanDrawRenderer::DestroyChainTex() {
    if (device_ == VK_NULL_HANDLE) return;
    if (chainTexView_ != VK_NULL_HANDLE || chainTexImage_ != VK_NULL_HANDLE)
        FlushChainBatch();
    // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
    if (chainTexView_ != VK_NULL_HANDLE) {
        rt_.vkDestroyImageView(device_, chainTexView_, nullptr);
        chainTexView_ = VK_NULL_HANDLE;
    }
    if (chainTexImage_ != VK_NULL_HANDLE) {
        rt_.vkDestroyImage(device_, chainTexImage_, nullptr);
        chainTexImage_ = VK_NULL_HANDLE;
    }
    if (chainTexMem_ != VK_NULL_HANDLE) {
        rt_.vkFreeMemory(device_, chainTexMem_, nullptr);
        chainTexMem_ = VK_NULL_HANDLE;
    }
    chainTexAddr_ = 0;
    chainTexW_ = 0;
    chainTexH_ = 0;
    chainTexFmt_ = 0;
    chainTexBytes_ = 0;
}

}  // namespace fl::gpu
