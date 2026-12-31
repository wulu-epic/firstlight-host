#include "gpu/vulkan_draw.h"

#include <algorithm>
#include <cstring>

#include "base/log.h"
#include "hle/libgnm_queue.h"

namespace fl::gpu {
namespace {

VkFormat SceneBcFormat(uint32_t format, uint32_t numberFormat) {
    switch (format) {
    case 35: return numberFormat == 9 ? VK_FORMAT_BC1_RGBA_SRGB_BLOCK : VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case 37: return numberFormat == 9 ? VK_FORMAT_BC3_SRGB_BLOCK : VK_FORMAT_BC3_UNORM_BLOCK;
    case 38: return VK_FORMAT_BC4_UNORM_BLOCK;
    case 39: return VK_FORMAT_BC5_UNORM_BLOCK;
    case 40: return VK_FORMAT_BC6H_UFLOAT_BLOCK;
    default: return VK_FORMAT_UNDEFINED;
    }
}

VkComponentMapping SceneSwizzle(const GnmImageDescriptor& image) {
    constexpr VkComponentSwizzle components[] = {
        VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE,
        VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ZERO,
        VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G,
        VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_A,
    };
    const auto& swizzle = image.destinationSelect;
    return {components[swizzle[0]], components[swizzle[1]], components[swizzle[2]], components[swizzle[3]]};
}

VkSamplerCreateInfo SceneSampler(const std::array<uint32_t, 4>& words) {
    constexpr VkSamplerAddressMode modes[] = {
        VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT,
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
    };
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.addressModeU = modes[words[0] & 7];
    info.addressModeV = modes[(words[0] >> 3) & 7];
    info.addressModeW = modes[(words[0] >> 6) & 7];
    info.magFilter = ((words[2] >> 20) & 1) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    info.minFilter = ((words[2] >> 22) & 1) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    const auto mip = (words[2] >> 26) & 3;
    info.mipmapMode = mip == 2 ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.minLod = mip ? static_cast<float>(words[1] & 0xfff) / 256.f : 0.f;
    info.maxLod = mip ? static_cast<float>((words[1] >> 12) & 0xfff) / 256.f : 0.f;
    info.mipLodBias = static_cast<float>(static_cast<int>((words[2] & 0x3fff) ^ 0x2000) - 0x2000) / 256.f;
    constexpr VkBorderColor colors[] = {VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
        VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK, VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE,
        VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK};
    info.borderColor = colors[words[3] >> 30];
    return info;
}

}  // namespace

bool VulkanDrawRenderer::EnsureSceneLayout() {
    if (sceneLayout_) return true;
    std::array<VkDescriptorSetLayoutBinding, kSceneDepthBinding + 1> bindings{};
    for (unsigned i = 0; i < bindings.size(); ++i) {
        const auto type = i < kSceneSamplerStart ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE :
            i < kSceneScalarStart ? VK_DESCRIPTOR_TYPE_SAMPLER : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
        bindings[i] = {i, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    }
    bindings[kSceneDepthBinding].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    VkDescriptorSetLayoutCreateInfo dsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dsl.bindingCount = static_cast<uint32_t>(bindings.size());
    dsl.pBindings = bindings.data();
    if (rt_.vkCreateDescriptorSetLayout(device_, &dsl, nullptr, &sceneDsl_) != VK_SUCCESS) return false;
    const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kSceneImageBindings + 1},
        {VK_DESCRIPTOR_TYPE_SAMPLER, kSceneSamplerBindings},
        {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, kSceneScalarBindings}};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = 1;
    pool.poolSizeCount = static_cast<uint32_t>(std::size(sizes));
    pool.pPoolSizes = sizes;
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &sceneDsl_;
    const VkDescriptorSetLayout sets[] = {dsl_, sceneDsl_};
    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, kPushBytes};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 2;
    layout.pSetLayouts = sets;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    if (rt_.vkCreateDescriptorPool(device_, &pool, nullptr, &scenePool_) == VK_SUCCESS) {
        allocate.descriptorPool = scenePool_;
        if (rt_.vkAllocateDescriptorSets(device_, &allocate, &sceneSet_) == VK_SUCCESS &&
            rt_.vkCreatePipelineLayout(device_, &layout, nullptr, &sceneLayout_) == VK_SUCCESS) return true;
    }
    DestroySceneInputs();
    return false;
}

bool VulkanDrawRenderer::EnsureSceneTexture(SceneTexture& slot, const GnmImageDescriptor& image,
                                            size_t& stageOffset) {
    if (slot.valid && slot.descriptor == image) return true;
    DestroySceneTexture(slot);
    const auto bc = DescribeGnmImageFormat(image.dataFormat, image.numberFormat);
    const bool byteCube = IsTitleActorByteCube(image);
    const auto format = byteCube ? VK_FORMAT_R8G8B8A8_UNORM : bc ? SceneBcFormat(image.dataFormat, image.numberFormat) :
        ProduceVkFormat(image.dataFormat, image.numberFormat);
    auto levels = SceneBcMips(image);
    const bool lookup = format == VK_FORMAT_R16G16B16A16_SFLOAT && image.width == 8 && image.height == 2 && image.tileMode == 13;
    const bool cube = IsTitleActorHdrCube(image);
    const bool tiny = format == VK_FORMAT_B8G8R8A8_UNORM && image.width == 1 && image.height == 1;
    const bool byteMask = format == VK_FORMAT_R8_UINT && image.width == 1920 && image.height == 1080 && image.tileMode == 14;
    // The compositor's byte mask also appears LINEAR (tile 0, G12-543:
    // ebb00000, pitch 2048) - the honest row-strided copy needs no
    // all-zero assumption, unlike the tile-14 fast path.
    const bool linearMask = format == VK_FORMAT_R8_UINT && image.width == 1920 &&
        image.height == 1080 && image.tileMode == 0;
    if (lookup) levels.push_back({8, 2, 0, 512, 128});
    if (cube) levels.push_back({8, 48, 0, 3072, 3072});
    if (byteCube) levels.push_back({1, 6, 0, 6 * 64 * 4, 6 * 4});
    if (tiny) levels.push_back({1, 1, 0, 4, 4});
    if (byteMask) levels.push_back({1920, 1080, 0, size_t{image.pitch} * 1088, 1920 * 1080});
    if (linearMask) levels.push_back({1920, 1080, 0, size_t{image.pitch} * image.height, 1920 * 1080});
    if (format == VK_FORMAT_UNDEFINED || levels.empty() || !image.baseAddress) return false;
    const auto& tail = levels.back();
    if (!fl::hle::ReadableRange(image.baseAddress, tail.sourceOffset + tail.sourceBytes)) return false;
    const auto* source = reinterpret_cast<const uint8_t*>(image.baseAddress);
    for (unsigned i = 0; i < levels.size(); ++i) {
        const auto& mip = levels[i];
        stageOffset = (stageOffset + 15) & ~size_t{15};
        if (stageOffset > stageBytes_ || mip.linearBytes > stageBytes_ - stageOffset) return false;
        auto* dest = static_cast<uint8_t*>(stageMap_) + stageOffset;
        if (bc) {
            if (!DetileSceneBcMip(mip, bc->bytesPerBlock, {source + mip.sourceOffset, mip.sourceBytes},
                                 {dest, mip.linearBytes})) return false;
        } else if (byteCube) {
            for (unsigned face = 0; face < 6; ++face)
                std::memcpy(dest + face * 4, source + face * 64 * 4, 4);
        } else if (linearMask) {
            if (!CopyLinearSceneRows({dest, mip.linearBytes},
                                     {source + mip.sourceOffset, mip.sourceBytes},
                                     mip.width, mip.height, image.pitch)) return false;
            // TEMP G12-543 discriminator: force the mask opaque to test
            // whether the empty mask drives the MRT0 composite to black.
            if (std::getenv("FL_MASK_FILL")) std::memset(dest, 0xff, mip.linearBytes);
        } else if (lookup) {
            for (unsigned y = 0; y < 2; ++y) {
                for (unsigned x = 0; x < 8; ++x) {
                    const unsigned morton = (x & 1) | (y << 1) | ((x & 2) << 1) | ((x & 4) << 2);
                    std::memcpy(dest + (y * 8 + x) * 8, source + morton * 8, 8);
                }
            }
        } else if (byteMask) {
            if (!std::ranges::all_of(std::span(source, mip.sourceBytes), [](uint8_t value) { return value == 0; }))
                return false;
            std::memset(dest, 0, mip.linearBytes);
        } else {
            std::memcpy(dest, source, mip.linearBytes);
        }
        VkBufferImageCopy copy{};
        copy.bufferOffset = stageOffset;
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
        copy.imageExtent = {mip.width, mip.height, 1};
        slot.upload.push_back(copy);
        stageOffset += mip.linearBytes;
    }
    const uint32_t count = static_cast<uint32_t>(levels.size());
    const uint32_t height = cube || byteCube ? 6 * image.height : image.height;
    if (!AllocImage(image.width, height, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    &slot.image, &slot.memory, 0, count)) return false;
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = slot.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.components = SceneSwizzle(image);
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, count, 0, 1};
    if (rt_.vkCreateImageView(device_, &view, nullptr, &slot.view) != VK_SUCCESS) return false;
    slot.descriptor = image;
    return true;
}

bool VulkanDrawRenderer::EnsureSceneInputs(const SceneMaterial& material, const ChainTarget& output) {
    if (material.images.size() > kSceneImageBindings || material.samplers.size() > kSceneSamplerBindings ||
        material.scalars.size() > kSceneScalarBindings) return false;
    sceneLive_.fill(nullptr);
    sceneDepth_ = nullptr;
    std::array<VkWriteDescriptorSet, kSceneDepthBinding + 1> writes{};
    std::array<VkDescriptorImageInfo, kSceneSamplerStart + kSceneSamplerBindings> infos{};
    unsigned count = 0;
    size_t stageOffset = 0;
    for (unsigned i = 0; i < material.images.size(); ++i) {
        const auto& image = material.images[i];
        auto& slot = sceneTextures_[material.fullscreen][i];
        VkImageView view = VK_NULL_HANDLE;
        auto* live = FindChainTarget(image.baseAddress >> 8);
        if (live && live->valid) {
            const auto format = ProduceVkFormat(image.dataFormat, image.numberFormat);
            if (live == &output || live->format != format || live->w != static_cast<int>(image.width) ||
                live->h != static_cast<int>(image.height)) return false;
            sceneLive_[i] = live;
            view = live->view;
            const bool fullTitleHdr = (image.baseAddress >> 8) == kTitleFullHdrHostPage &&
                format == VK_FORMAT_R16G16B16A16_SFLOAT;
            const bool needsSwap = (format == VK_FORMAT_R16G16B16A16_UNORM || fullTitleHdr) &&
                image.destinationSelect == std::array<uint32_t, 4>{6, 5, 4, 7};
            if (needsSwap) {
                if (!live->swapView) {
                    VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                    info.image = live->img;
                    info.viewType = VK_IMAGE_VIEW_TYPE_2D;
                    info.format = format;
                    info.components = SceneSwizzle(image);
                    info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    if (rt_.vkCreateImageView(device_, &info, nullptr, &live->swapView) != VK_SUCCESS) return false;
                }
                view = live->swapView;
            }
        } else {
            if (!EnsureSceneTexture(slot, image, stageOffset)) {
                FL_LOG("[title-material] image %u addr=%llx extent=%ux%u pitch=%u fmt=%u/%u tile=%u mips=%u-%u",
                       i, static_cast<unsigned long long>(image.baseAddress), image.width, image.height,
                       image.pitch, image.dataFormat, image.numberFormat, image.tileMode, image.baseLevel, image.lastLevel);
                return false;
            }
            view = slot.view;
        }
        infos[i] = {VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[count++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, sceneSet_, i, 0, 1,
                           VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &infos[i]};
    }
    for (unsigned i = 0; i < material.samplers.size(); ++i) {
        const auto& words = material.samplers[i];
        if (!sceneSamplers_[i] || words != sceneSamplerWords_[i]) {
            if (sceneSamplers_[i]) rt_.vkDestroySampler(device_, sceneSamplers_[i], nullptr);
            sceneSamplers_[i] = VK_NULL_HANDLE;
            const auto info = SceneSampler(words);
            if (rt_.vkCreateSampler(device_, &info, nullptr, &sceneSamplers_[i]) != VK_SUCCESS) return false;
            sceneSamplerWords_[i] = words;
        }
        const unsigned binding = kSceneSamplerStart + i;
        infos[binding].sampler = sceneSamplers_[i];
        writes[count++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, sceneSet_, binding, 0, 1,
                           VK_DESCRIPTOR_TYPE_SAMPLER, &infos[binding]};
    }
    for (unsigned i = 0; i < material.scalars.size(); ++i) {
        auto& slot = sceneScalars_[i];
        if (!UpdateSceneScalar(slot, material.scalars[i])) return false;
        auto& write = writes[count++];
        write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, sceneSet_, kSceneScalarStart + i, 0, 1,
                 VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER};
        write.pTexelBufferView = &slot.view;
    }
    VkDescriptorImageInfo depthInfo{};
    if (material.screenDepthPage) {
        sceneDepth_ = FindChainTarget(material.screenDepthPage);
        if (!sceneDepth_ || !sceneDepth_->valid || sceneDepth_ == &output ||
            sceneDepth_->format != VK_FORMAT_R32_SFLOAT ||
            sceneDepth_->w != output.w || sceneDepth_->h != output.h) return false;
        depthInfo = {VK_NULL_HANDLE, sceneDepth_->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[count++] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, sceneSet_, kSceneDepthBinding, 0, 1,
                           VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &depthInfo};
    }
    rt_.vkUpdateDescriptorSets(device_, count, writes.data(), 0, nullptr);
    if (material.vertexScalar.bytes) {
        if (!UpdateSceneScalar(sceneVertexScalar_, material.vertexScalar)) return false;
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset_, 16, 0, 1,
                                   VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER};
        write.pTexelBufferView = &sceneVertexScalar_.view;
        rt_.vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    }
    return true;
}

bool VulkanDrawRenderer::UpdateSceneScalar(SceneBuffer& slot, const SceneScalarSource& source) {
    constexpr size_t capacity = 16384;
    if (!source.bytes || source.bytes > capacity || !fl::hle::ReadableRange(source.address, source.bytes)) return false;
    if (!slot.view) {
        if (!slot.buffer && !AllocBuffer(capacity, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                                         &slot.buffer, &slot.memory, &slot.mapped)) return false;
        if (!slot.mapped) return false;
        VkBufferViewCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
        info.buffer = slot.buffer;
        info.format = VK_FORMAT_R32_UINT;
        info.range = capacity;
        if (rt_.vkCreateBufferView(device_, &info, nullptr, &slot.view) != VK_SUCCESS) return false;
    }
    std::memcpy(slot.mapped, reinterpret_cast<const void*>(source.address), source.bytes);
    return true;
}

void VulkanDrawRenderer::RecordSceneInputs() {
    const auto& material = *job_.quad.sceneMaterial;
    const auto prepareLiveInput = [&](ChainTarget& target) {
        if (target.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            Barrier(rt_, cmd_, target.img, target.layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            target.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
    };
    if (sceneDepth_) prepareLiveInput(*sceneDepth_);
    for (unsigned i = 0; i < material.images.size(); ++i) {
        if (auto* live = sceneLive_[i]) {
            prepareLiveInput(*live);
            continue;
        }
        auto& slot = sceneTextures_[material.fullscreen][i];
        if (slot.upload.empty()) continue;
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = slot.image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, static_cast<uint32_t>(slot.upload.size()), 0, 1};
        rt_.vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &barrier);
        rt_.vkCmdCopyBufferToImage(cmd_, stageBuf_, slot.image, barrier.newLayout,
                                   static_cast<uint32_t>(slot.upload.size()), slot.upload.data());
        barrier.oldLayout = barrier.newLayout;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        rt_.vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &barrier);
        slot.upload.clear();
        slot.valid = true;
    }
}

void VulkanDrawRenderer::DestroySceneTexture(SceneTexture& slot) {
    if (slot.view) rt_.vkDestroyImageView(device_, slot.view, nullptr);
    if (slot.image) rt_.vkDestroyImage(device_, slot.image, nullptr);
    if (slot.memory) rt_.vkFreeMemory(device_, slot.memory, nullptr);
    slot = {};
}

void VulkanDrawRenderer::DestroySceneInputs() {
    if (sceneLayout_) rt_.vkDestroyPipelineLayout(device_, sceneLayout_, nullptr);
    if (scenePool_) rt_.vkDestroyDescriptorPool(device_, scenePool_, nullptr);
    if (sceneDsl_) rt_.vkDestroyDescriptorSetLayout(device_, sceneDsl_, nullptr);
    sceneLayout_ = VK_NULL_HANDLE;
    scenePool_ = VK_NULL_HANDLE;
    sceneSet_ = VK_NULL_HANDLE;
    sceneDsl_ = VK_NULL_HANDLE;
    for (auto& family : sceneTextures_)
        for (auto& texture : family) DestroySceneTexture(texture);
    for (auto& sampler : sceneSamplers_) {
        if (sampler) rt_.vkDestroySampler(device_, sampler, nullptr);
        sampler = VK_NULL_HANDLE;
    }
    const auto release = [&](SceneBuffer& scalar) {
        if (scalar.view) rt_.vkDestroyBufferView(device_, scalar.view, nullptr);
        if (scalar.mapped) rt_.vkUnmapMemory(device_, scalar.memory);
        if (scalar.buffer) rt_.vkDestroyBuffer(device_, scalar.buffer, nullptr);
        if (scalar.memory) rt_.vkFreeMemory(device_, scalar.memory, nullptr);
        scalar = {};
    };
    for (auto& scalar : sceneScalars_) release(scalar);
    release(sceneVertexScalar_);
}

}  // namespace fl::gpu
