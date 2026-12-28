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
#include "gpu/nonzero_scan.h"
#include "gpu/ui_texture_source.h"

namespace fl::gpu {
namespace {
// The measured producer input formats (G12-112/130 + the opengnm SQ
// data-format numbering: 1 = 8, 3 = 8_8, 4 = 32, 12 = 16_16_16_16;
// number formats: 4 = uint, 7 = float).
// Tile modes known to carry linear bytes in practice: the display
// linear pair. The video T#s (tile 14) carried linear decoder bytes -
// the tile field is not authoritative for CPU-written surfaces - so a
// tiled mode is a warning, not a rejection (the nonzero gate below is
// what refuses garbage).
bool TileModeLikelyLinear(uint32_t tileMode) {
    return tileMode == 8 || tileMode == 0x1f;
}

constexpr uint32_t kMaxProduceDim = 1920;
constexpr uint32_t kMaxWriterDim = 4096;
constexpr size_t kProduceS2Bytes = 256;

void DetileGlyphAtlas(uint8_t* linear, const uint8_t* tiled, uint32_t w, uint32_t h) {
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const uint32_t morton = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) |
                ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
            const size_t tile = size_t{y / 8} * (w / 8) + x / 8;
            std::memcpy(linear + (size_t{y} * w + x) * 4, tiled + (tile * 64 + morton) * 4, 4);
        }
    }
}

size_t RowBytes(uint32_t pitch, VkFormat format) {
    const uint32_t bpp = format == VK_FORMAT_R32_SFLOAT ? 4
        : format == VK_FORMAT_R16G16B16A16_SFLOAT ? 8
        : format == VK_FORMAT_R16G16B16A16_UNORM ? 8
        : format == VK_FORMAT_R8_UINT ? 1
        : format == VK_FORMAT_R8_UNORM ? 1
        : format == VK_FORMAT_B8G8R8A8_UNORM ? 4
        : format == VK_FORMAT_R8G8B8A8_UNORM ? 4
        : format == VK_FORMAT_R16_SFLOAT ? 2
        : format == VK_FORMAT_R16G16_SFLOAT ? 4 : 0;
    return static_cast<size_t>(pitch) * bpp;
}

}  // namespace

// Declared in vulkan_draw.h: the opengnm data/number format pair ->
// the VkFormat (UNDEFINED = unsupported).
VkFormat ProduceVkFormat(uint32_t dataFormat, uint32_t numberFormat) {
    if (dataFormat == 2 && numberFormat == 7)
        return VK_FORMAT_R16_SFLOAT;
    if (dataFormat == 4 && numberFormat == 7)
        return VK_FORMAT_R32_SFLOAT;
    if (dataFormat == 1 && numberFormat == 4) return VK_FORMAT_R8_UINT;
    if (dataFormat == 1 && numberFormat == 0)
        return VK_FORMAT_R8_UNORM;  // the copy's 64x64 table slot
                                    // (cbf9d0, G12-348)
    if (dataFormat == 3 && numberFormat == 0)
        return VK_FORMAT_R8G8_UNORM;  // the video's UV plane (the
                                      // present composite's second
                                      // table image, G12-349)
    if (dataFormat == 12 && numberFormat == 7)
        return VK_FORMAT_R16G16B16A16_SFLOAT;
    // The LDR display chain (G12-331): the entry storage is 16_16_16_16
    // with numberFormat 0, the display pages are 8_8_8_8 (BGRA-ordered
    // - the measured swizzle [6,5,4,7] rides the format), and the
    // writer's second texture is 16_16 float.
    if (dataFormat == 12 && numberFormat == 0)
        return VK_FORMAT_R16G16B16A16_UNORM;
    if (dataFormat == 10 && numberFormat == 0)
        return VK_FORMAT_B8G8R8A8_UNORM;
    if (dataFormat == 5 && numberFormat == 7)
        return VK_FORMAT_R16G16_SFLOAT;
    return VK_FORMAT_UNDEFINED;
}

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
                if (slot->view != VK_NULL_HANDLE || slot->img != VK_NULL_HANDLE)
                    FlushChainBatch();
                // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
                if (slot->view != VK_NULL_HANDLE)
                    rt_.vkDestroyImageView(device_, slot->view, nullptr);
                if (slot->img != VK_NULL_HANDLE)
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

// The LDR display-writer inputs (G12-331): the producer machinery
// generalized to the measured table shapes of the chain root
// (16da8c000) and the shifting writer pair (16da88700/16da91000).
//
// Slot map (from the SMRD bases + the descriptor tables):
//   binding 0  = the entry T# (ud[0..7])            -> outEntryView
//   binding 4  = the table's T# at words 0..7 (t0)
//   binding 6  = the table's T# at words 8..15 (t8)
//   binding 7  = the root's T# at words 16..23 (t16); the writer
//                rebinds t0 (res code s4 e1 in the writer iface)
//   binding 8  = the s12 block: 256 bytes of the table (both
//                families walk bases 0/8/16/20/24)
//   binding 9  = the loaded sampler descs (s20/s24) - approximated
//                by the host sampler (the config words differ only in
//                LOD bits the host sampler already clamps)
//   binding 11 = the second scalar V#: the writer's table words
//                24..27 (c8f1b800); the root's table words 28..31
//                (ca6d5d20, the S_BUFFER at SMRD site d065)
//
// Each image slot first tries a live chain target (the desc's page
// naming a rendered target binds its view - no upload); the owned
// fallback uploads with the producer's nonzero-tiled gate. The swap
// law: a [6,5,4,7] desc swizzle on a channel-ordered format rides the
// view components; for B8G8R8A8 the format itself carries the swap.
// The LDR display copy (16da80000, G12-348): the executor path for
// the chain's 17c9d00 -> 1799f00 link. Measured def-use census (the
// offline harness, 10,844 SPIR-V words):
//   binding 0  = the ud entry T# (17c9d00, live or owned)
//   b4/b6/b12  = the table's words 0..7 / 8..15 / 32..39 images
//   b7         = the table's words 16..23 image (the group-0 epoch-7
//                reload; the S_BUFFER destinations bump the version
//                tracker)
//   b13        = the table's words 24..31 image (the group-4 epoch-1
//                reload at i131)
//   b1/b9/b14  = the ud inline sampler / words 44..47 / words 40..43
//                (sgpr28 and the i143-reloaded sgpr4 share the same
//                table words - one host-sampler slot)
//   binding 8  = the 256-byte table texel (shared produceS2_)
//   b11/b10    = the V#s at table words 52..55 / 48..51 (writerS11_
//                is re-memcpy'd per pass - one submit per pass, so
//                sharing with the root/writer is safe; copyS10_ is
//                the copy's own)
// The live/owned slot law and the swap law are the writer's.
bool VulkanDrawRenderer::EnsureDisplayCopyInputs(const ChainRoute& route,
                                                 VkImageView* outEntryView) {
    const bool titlePost = job_.psAddr == kTitleHdrPostPs;
    const size_t tableBytes = titlePost ? 48 * sizeof(uint32_t) : kProduceS2Bytes;
    const int slotCount = titlePost ? 5 : 6;
    if (route.descPtrAddr < 0x1000000ull ||
        !fl::hle::ReadableRange(route.descPtrAddr, tableBytes)) {
        job_.failureStage = "copy table unreadable";
        return false;
    }
    uint32_t blocks[64] = {};
    std::memcpy(blocks,
                reinterpret_cast<const void*>(route.descPtrAddr),
                tableBytes);
    if (titlePost && (blocks[32] != 0x892 || blocks[33] != 0xfff000 ||
        blocks[34] != 0x05000000 || blocks[35] != 0 ||
        blocks[36] != 0x892 || blocks[37] != 0xfff000 ||
        blocks[38] != 0x06500000 || blocks[39] != 0)) {
        job_.failureStage = "HDR post sampler descriptors";
        return false;
    }
    const auto entry = DecodeGnmImageDescriptor(
        std::span<const uint32_t, 8>(job_.plan.userDataPs, 8));
    if (!entry || entry->type != 9) {
        job_.failureStage = "copy entry T#";
        return false;
    }
    // Slot decode in binding order (see the comment above). Type 10
    // (3D) appears too: the measured table names a 4x4x4 BGRA8
    // constant texture (words 24..31 and 32..39, same descriptor). The
    // translator's image model is 2D, so the slot binds slice 0 as a
    // 2D view and the approximation is logged once - a solid/ramp
    // constant texture is the observed shape; anything larger fails
    // closed.
    GnmImageDescriptor descs[6] = {};
    descs[0] = *entry;
    const int wordOffs[5] = {0, 8, 16, 24, 32};
    const int slotFor[5] = {1, 5, 3, 4, 2};  // t0->b4 slot1, t8->b13
                                             // slot5, t16->b7 slot3,
                                             // t24->b6 slot4, t32->b12
                                             // slot2
    constexpr int titlePostWords[] = {24, 0, 16, 8};
    for (int i = 0; i < slotCount - 1; ++i) {
        const int wordOffset = titlePost ? titlePostWords[i] : wordOffs[i];
        auto d = DecodeGnmImageDescriptor(
            std::span<const uint32_t, 8>(blocks + wordOffset, 8));
        if (!d || (d->type != 9 && d->type != 10) ||
            (titlePost && (d->type != 9 || d->depth != 1 || d->baseLevel || d->lastLevel)) ||
            (d->type == 10 &&
             (d->width > 8 || d->height > 8 || d->depth > 8))) {
            job_.failureStage = "copy table T#";
            return false;
        }
        if (d->type == 10 && !copyApproxLogged_) {
            copyApproxLogged_ = true;
            FL_LOG("[g12-copy] type-10 (3D) table texture %llx "
                   "%ux%ux%u fmt=%u/%u - bound as a 2D slice-0 view "
                   "(constant-texture approximation)",
                   static_cast<unsigned long long>(d->baseAddress),
                   d->width, d->height, d->depth, d->dataFormat,
                   d->numberFormat);
        }
        descs[titlePost ? i + 1 : slotFor[i]] = *d;
    }
    std::memset(copyLive_, 0, sizeof(copyLive_));
    size_t stageNeed = 0;
    struct Upload {
        VkFormat format;
        uint32_t w;
        uint32_t h;
        uint32_t pitch;
        uint64_t addr;
        size_t stageOffset;
        bool tiled;
    };
    Upload uploads[6] = {};
    for (int i = 0; i < slotCount; ++i) {
        const auto& d = descs[i];
        const VkFormat format =
            ProduceVkFormat(d.dataFormat, d.numberFormat);
        if (format == VK_FORMAT_UNDEFINED || d.width == 0 ||
            d.width > kMaxWriterDim || d.height == 0 ||
            d.height > kMaxWriterDim || d.pitch < d.width) {
            job_.failureStage = "copy slot format";
            return false;
        }
        const uint64_t page = titlePost && i == 0 ? route.inputPage : d.baseAddress >> 8;
        auto* live = FindChainTarget(page);
        const bool liveOk = live != nullptr && live->valid &&
                            page != job_.chainTargetPage &&
                            live->format == format &&
                            live->w == static_cast<int>(d.width) &&
                            live->h == static_cast<int>(d.height);
        if (liveOk) {
            VkImageView view = live->view;
            const auto& s = d.destinationSelect;
            const bool swap = s[0] == 6 && s[1] == 5 && s[2] == 4 &&
                              s[3] == 7 &&
                              format != VK_FORMAT_B8G8R8A8_UNORM;
            if (swap) {
                if (live->swapView == VK_NULL_HANDLE) {
                    VkImageViewCreateInfo vi{
                        VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                    vi.image = live->img;
                    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
                    vi.format = live->format;
                    vi.components = {
                        VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                        VK_COMPONENT_SWIZZLE_R,
                        VK_COMPONENT_SWIZZLE_A};
                    vi.subresourceRange = {
                        VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    if (rt_.vkCreateImageView(device_, &vi, nullptr,
                                              &live->swapView) !=
                        VK_SUCCESS) {
                        job_.failureStage = "copy live swap view";
                        return false;
                    }
                }
                view = live->swapView;
            }
            copyLive_[i] = live;
            copyViews_[i] = view;
            if (copyOwned_[i].img != VK_NULL_HANDLE) {
                if (copyOwned_[i].view != VK_NULL_HANDLE ||
                    copyOwned_[i].img != VK_NULL_HANDLE)
                    FlushChainBatch();
                // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
                if (copyOwned_[i].view != VK_NULL_HANDLE)
                    rt_.vkDestroyImageView(device_, copyOwned_[i].view,
                                           nullptr);
                if (copyOwned_[i].img != VK_NULL_HANDLE)
                    rt_.vkDestroyImage(device_, copyOwned_[i].img, nullptr);
                rt_.vkFreeMemory(device_, copyOwned_[i].mem, nullptr);
                copyOwned_[i] = ProduceImage{};
            }
            continue;
        }
        if (titlePost && i < 3) {
            job_.deferredInputs = !live || !live->valid;
            job_.failureStage = "HDR post live texture unavailable";
            static bool logged[3]{};
            if (!logged[i]) {
                logged[i] = true;
                FL_LOG("[title-hdr-post] missing slot=%d guest=%llx host=%llx valid=%d expected=%d",
                       i, static_cast<unsigned long long>(d.baseAddress >> 8),
                       static_cast<unsigned long long>(page), live && live->valid, format);
            }
            return false;
        }
        if (titlePost && i == 4) {
            const size_t padded = UiTiledR32PaddedBytes(d.dataFormat, d.numberFormat,
                d.tileMode, d.width, d.height, d.pitch);
            size_t first = 0;
            if (!padded || !fl::hle::ReadableRange(d.baseAddress, padded) ||
                FirstNonZero(reinterpret_cast<const void*>(d.baseAddress), padded, &first)) {
                job_.deferredInputs = true;
                job_.failureStage = "HDR post tiled R32 source not available";
                return false;
            }
        }
        auto& slot = copyOwned_[i];
        if (slot.img != VK_NULL_HANDLE &&
            (slot.addr != d.baseAddress || slot.w != d.width ||
             slot.h != d.height || slot.pitch != d.pitch ||
             slot.format != format)) {
            if (slot.view != VK_NULL_HANDLE || slot.img != VK_NULL_HANDLE)
                FlushChainBatch();
            // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
            if (slot.view != VK_NULL_HANDLE)
                rt_.vkDestroyImageView(device_, slot.view, nullptr);
            if (slot.img != VK_NULL_HANDLE)
                rt_.vkDestroyImage(device_, slot.img, nullptr);
            rt_.vkFreeMemory(device_, slot.mem, nullptr);
            slot = ProduceImage{};
        }
        if (slot.img == VK_NULL_HANDLE) {
            if (!AllocImage(d.width, d.height, format,
                            VK_IMAGE_USAGE_SAMPLED_BIT |
                                VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            &slot.img, &slot.mem)) {
                job_.failureStage = "copy slot image allocation";
                return false;
            }
            VkImageViewCreateInfo vi{
                VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = slot.img;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = format;
            const auto& s = d.destinationSelect;
            if (s[0] == 6 && s[1] == 5 && s[2] == 4 && s[3] == 7 &&
                format != VK_FORMAT_B8G8R8A8_UNORM) {
                vi.components = {
                    VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                    VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
            } else if (titlePost && s == std::array<uint32_t, 4>{4, 4, 4, 4}) {
                vi.components = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R,
                                 VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R};
            }
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1,
                                   0, 1};
            if (rt_.vkCreateImageView(device_, &vi, nullptr,
                                      &slot.view) != VK_SUCCESS) {
                job_.failureStage = "copy slot image view";
                return false;
            }
            slot.addr = d.baseAddress;
            slot.w = d.width;
            slot.h = d.height;
            slot.pitch = d.pitch;
            slot.format = format;
        }
        const size_t bytes = RowBytes(d.pitch, format) * d.height;
        if (!fl::hle::ReadableRange(d.baseAddress, bytes)) {
            static char stageScratch[64];
            std::snprintf(stageScratch, sizeof(stageScratch),
                          "copy slot guest range slot=%d addr=%llx "
                          "bytes=%zu",
                          i, static_cast<unsigned long long>(d.baseAddress),
                          bytes);
            job_.failureStage = stageScratch;
            return false;
        }
        uploads[i] = {format, d.width, d.height, d.pitch, d.baseAddress,
                      stageNeed,
                      !TileModeLikelyLinear(d.tileMode)};
        stageNeed += bytes;
        copyViews_[i] = slot.view;
    }
    // The staging + the nonzero gate (the producer's law): a tiled
    // input with nonzero content would sample as garbage without a
    // detiler - refuse it loudly.
    if (stageNeed > 0) {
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
            if (!AllocBuffer(stageNeed,
                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                             &produceStage_, &produceStageMem_,
                             &produceStageMap_)) {
                job_.failureStage = "copy staging allocation";
                return false;
            }
            produceStageBytes_ = stageNeed;
        }
        for (int i = 0; i < slotCount; ++i) {
            const auto& u = uploads[i];
            if (u.addr == 0) continue;
            std::memcpy(
                static_cast<uint8_t*>(produceStageMap_) +
                    u.stageOffset,
                reinterpret_cast<const void*>(u.addr),
                RowBytes(u.pitch, u.format) * u.h);
            size_t nonzeroOffset = 0;
            if (u.tiled &&
                FirstNonZero(
                    static_cast<uint8_t*>(produceStageMap_) +
                        u.stageOffset,
                    RowBytes(u.pitch, u.format) * u.h,
                    &nonzeroOffset)) {
                FL_LOG(
                    "[g12-copy] tiled input NONZERO - detile "
                    "unsupported, pass fails closed: addr=%llx "
                    "%ux%u pitch=%u bytes-nonzero-at=%zu",
                    static_cast<unsigned long long>(u.addr), u.w,
                    u.h, u.pitch, nonzeroOffset);
                job_.failureStage = "copy tiled input nonzero";
                job_.deferredInputs = titlePost;
                return false;
            }
        }
    }
    // The two scalar V#s. b11 (writerS11_, re-memcpy'd per pass - the
    // one-submit-per-pass law) = the V# at table words 52..55; b10
    // (copyS10_, the copy's own) = the V# at words 48..51.
    struct VSite {
        int wordOff;
        Menu11Buffer* buf;
        const char* stage;
    };
    const VSite vsites[2] = {{titlePost ? 44 : 52, &writerS11_, "copy s11 range"},
                             {titlePost ? 40 : 48, &copyS10_, "copy s10 range"}};
    for (const auto& v : vsites) {
        const uint64_t addr =
            static_cast<uint64_t>(blocks[v.wordOff]) |
            (static_cast<uint64_t>(blocks[v.wordOff + 1] & 0xFFu)
             << 32);
        size_t bytes = kProduceS2Bytes;
        if (titlePost) {
            const auto desc = DecodeGnmBufferDescriptor(
                std::span<const uint32_t, 4>(blocks + v.wordOff, 4));
            const size_t required = (v.wordOff == 44 ? 22 : 48) * sizeof(uint32_t);
            if (!desc || desc->ByteSize() < required || desc->ByteSize() > bytes) {
                job_.failureStage = v.stage;
                return false;
            }
            bytes = static_cast<size_t>(desc->ByteSize());
        }
        if (addr < 0x1000000ull || !fl::hle::ReadableRange(addr, bytes)) {
            job_.failureStage = v.stage;
            return false;
        }
        if (v.buf->buffer == VK_NULL_HANDLE) {
            if (!AllocBuffer(kProduceS2Bytes,
                             VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                             &v.buf->buffer, &v.buf->memory,
                             &v.buf->mapped)) {
                job_.failureStage = "copy scalar buffer allocation";
                return false;
            }
            VkBufferViewCreateInfo view{
                VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
            view.buffer = v.buf->buffer;
            view.format = VK_FORMAT_R32_UINT;
            view.range = kProduceS2Bytes;
            if (rt_.vkCreateBufferView(device_, &view, nullptr,
                                       &v.buf->view) != VK_SUCCESS) {
                job_.failureStage = "copy scalar buffer view";
                return false;
            }
        }
        std::memcpy(v.buf->mapped, reinterpret_cast<const void*>(addr), bytes);
    }
    // The table texel (binding 8) shares the writer's produceS2_
    // (also re-memcpy'd per pass).
    if (produceS2Buf_ == VK_NULL_HANDLE) {
        if (!AllocBuffer(kProduceS2Bytes,
                         VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                         &produceS2Buf_, &produceS2Mem_,
                         &produceS2Map_)) {
            job_.failureStage = "copy s2 buffer allocation";
            return false;
        }
        VkBufferViewCreateInfo view{
            VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
        view.buffer = produceS2Buf_;
        view.format = VK_FORMAT_R32_UINT;
        view.range = kProduceS2Bytes;
        if (rt_.vkCreateBufferView(device_, &view, nullptr,
                                   &produceS2View_) != VK_SUCCESS) {
            job_.failureStage = "copy s2 buffer view";
            return false;
        }
    }
    std::memcpy(produceS2Map_, blocks, tableBytes);

    // The descriptor writes. b0 (the entry) rides EnsureChainInputs's
    // inputView slot; the rest land here.
    const int imgBinding[6] = {-1, 4, 6, 7, 12, 13};
    VkDescriptorImageInfo infos[6] = {};
    VkWriteDescriptorSet writes[10] = {};
    int n = 0;
    for (int i = 1; i < slotCount; ++i) {
        infos[i].imageView = copyViews_[i];
        infos[i].imageLayout =
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[n].dstSet = dset_;
        writes[n].dstBinding = imgBinding[i];
        writes[n].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[n].descriptorCount = 1;
        writes[n].pImageInfo = &infos[i];
        ++n;
    }
    VkDescriptorImageInfo samplers[2]{};
    samplers[0].sampler = titlePost ? menu11Point_ : sampler_;
    samplers[1].sampler = titlePost ? menu11Linear_ : sampler_;
    if (!samplers[0].sampler || !samplers[1].sampler) {
        job_.deferredInputs = titlePost;
        job_.failureStage = "HDR post samplers pending";
        return false;
    }
    constexpr int samplerBindings[] = {9, 14};
    for (size_t i = 0; i < std::size(samplers); ++i) {
        writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[n].dstSet = dset_;
        writes[n].dstBinding = samplerBindings[i];
        writes[n].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        writes[n].descriptorCount = 1;
        writes[n].pImageInfo = &samplers[i];
        ++n;
    }
    writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[n].dstSet = dset_;
    writes[n].dstBinding = 8;
    writes[n].descriptorType =
        VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[n].descriptorCount = 1;
    writes[n].pTexelBufferView = &produceS2View_;
    ++n;
    writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[n].dstSet = dset_;
    writes[n].dstBinding = 11;
    writes[n].descriptorType =
        VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[n].descriptorCount = 1;
    writes[n].pTexelBufferView = &writerS11_.view;
    ++n;
    writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[n].dstSet = dset_;
    writes[n].dstBinding = 10;
    writes[n].descriptorType =
        VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[n].descriptorCount = 1;
    writes[n].pTexelBufferView = &copyS10_.view;
    ++n;
    rt_.vkUpdateDescriptorSets(device_, n, writes, 0, nullptr);
    *outEntryView = copyViews_[0];
    return true;
}

bool VulkanDrawRenderer::EnsureDisplayWriterInputs(const DrawPlan& plan,
                                                   const ChainRoute& route,
                                                   VkImageView* outEntryView) {
    const bool isRoot = plan.psProgramAddress == kLdrCombinePs;
    const bool isQuad = route.cls == ChainPassClass::kUiQuad;
    const bool isGlyph = isQuad && plan.psProgramAddress == kUiGlyphPs;
    const bool hasFourth = isRoot || (isQuad && !isGlyph);
    if (isGlyph && !EnsureTransparentBorderSampler()) {
        job_.failureStage = "glyph atlas sampler";
        return false;
    }
    const auto entry = DecodeGnmImageDescriptor(
        std::span<const uint32_t, 8>(plan.userDataPs, 8));
    if (!entry || entry->type != 9) {
        job_.failureStage = "writer entry T#";
        return false;
    }
    if (route.descPtrAddr < 0x1000000ull ||
        !fl::hle::ReadableRange(route.descPtrAddr, 256)) {
        job_.failureStage = "writer table unreadable";
        return false;
    }
    uint32_t blocks[64] = {};
    std::memcpy(blocks,
                reinterpret_cast<const void*>(route.descPtrAddr),
                sizeof(blocks));
    // TEMP G12-543: one table dump per writer program.
    {
        static uint64_t seenTable[8] = {};
        bool logged = false;
        for (auto& s : seenTable) if (s == plan.psProgramAddress) logged = true;
        if (!logged) {
            for (auto& s : seenTable) if (!s) { s = plan.psProgramAddress; break; }
            FL_LOG("[writer-table] ps=%llx table=%llx w0-15=%08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x",
                   static_cast<unsigned long long>(plan.psProgramAddress),
                   static_cast<unsigned long long>(route.descPtrAddr),
                   blocks[0], blocks[1], blocks[2], blocks[3],
                   blocks[4], blocks[5], blocks[6], blocks[7],
                   blocks[8], blocks[9], blocks[10], blocks[11],
                   blocks[12], blocks[13], blocks[14], blocks[15]);
            FL_LOG("[writer-table] ps=%llx w16-31=%08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x",
                   static_cast<unsigned long long>(plan.psProgramAddress),
                   blocks[16], blocks[17], blocks[18], blocks[19],
                   blocks[20], blocks[21], blocks[22], blocks[23],
                   blocks[24], blocks[25], blocks[26], blocks[27],
                   blocks[28], blocks[29], blocks[30], blocks[31]);
            // G12-543: the s11 constants as raw floats (the shader's
            // multipliers ride there).
            const uint64_t s11Base =
                static_cast<uint64_t>(blocks[(isRoot || (isQuad && !isGlyph)) ? 28 : 24]) |
                (static_cast<uint64_t>(blocks[(isRoot || (isQuad && !isGlyph)) ? 25 : 25] & 0xFFu) << 32);
            if (s11Base >= 0x1000000ull &&
                fl::hle::ReadableRange(s11Base, 128)) {
                float cv[32];
                std::memcpy(cv, reinterpret_cast<const void*>(s11Base), sizeof(cv));
                FL_LOG("[writer-table] ps=%llx s11@%llx floats: %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       static_cast<unsigned long long>(s11Base),
                       cv[0], cv[1], cv[2], cv[3], cv[4], cv[5], cv[6], cv[7],
                       cv[8], cv[9], cv[10], cv[11], cv[12], cv[13], cv[14], cv[15]);
            }
        }
    }

    // Slot decode. order = the stage-offset order Record uploads in.
    struct SlotDec {
        GnmImageDescriptor d;
        bool present;
    };
    const SlotDec decs[4] = {
        {*entry, true},
        {GnmImageDescriptor{}, true},
        {GnmImageDescriptor{}, true},
        {GnmImageDescriptor{}, hasFourth},
    };
    // t8/t0/t16 decode from the table words.
    const auto decodeAt = [&](int wordOff, SlotDec& out) {
        auto d = DecodeGnmImageDescriptor(
            std::span<const uint32_t, 8>(blocks + wordOff, 8));
        if (!d || d->type != 9) return false;
        out.d = *d;
        out.present = true;
        return true;
    };
    SlotDec t0 = decs[2];
    SlotDec t8 = decs[1];
    SlotDec t16 = decs[3];
    if (!decodeAt(0, t0) || !decodeAt(8, t8) ||
        (hasFourth && !decodeAt(16, t16))) {
        job_.failureStage = "writer table T#";
        return false;
    }
    const SlotDec slots[4] = {{*entry, true}, t8, t0, t16};

    ProduceImage* owned[4] = {&produceEntry_, &produceEpoch1_,
                              &produceGroup3_, &produceT16_};
    std::memset(writerLive_, 0, sizeof(writerLive_));
    size_t stageNeed = 0;
    struct Upload {
        VkFormat format;
        uint32_t w;
        uint32_t h;
        uint32_t pitch;
        uint64_t addr;
        size_t stageOffset;
        bool tiled;
        bool glyphAtlas;
    };
    Upload uploads[4] = {};
    for (int i = 0; i < 4; ++i) {
        if (!slots[i].present) {
            // A slot the program doesn't walk: release any owned
            // image from a previous program variant and move on.
            if (owned[i]->img != VK_NULL_HANDLE) {
                if (owned[i]->view != VK_NULL_HANDLE)
                    FlushChainBatch();
                // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
                if (owned[i]->view != VK_NULL_HANDLE)
                    rt_.vkDestroyImageView(device_, owned[i]->view,
                                           nullptr);
                if (owned[i]->img != VK_NULL_HANDLE)
                    rt_.vkDestroyImage(device_, owned[i]->img, nullptr);
                rt_.vkFreeMemory(device_, owned[i]->mem, nullptr);
                *owned[i] = ProduceImage{};
            }
            continue;
        }
        const auto& d = slots[i].d;
        const VkFormat format =
            isGlyph && d.dataFormat == 10 && d.numberFormat == 0
                ? VK_FORMAT_R8G8B8A8_UNORM : ProduceVkFormat(d.dataFormat, d.numberFormat);
        if (format == VK_FORMAT_UNDEFINED || d.width == 0 ||
            d.width > kMaxWriterDim || d.height == 0 ||
            d.height > kMaxWriterDim || d.pitch < d.width) {
            job_.failureStage = "writer slot format";
            return false;
        }
        const uint64_t page = d.baseAddress >> 8;
        auto* live = FindChainTarget(page);
        // Never sample the pass's own output (a write-after-write
        // hazard); such a slot falls back to the owned upload.
        const bool liveOk = live != nullptr && live->valid &&
                            page != job_.chainTargetPage &&
                            live->format == format &&
                            live->w == static_cast<int>(d.width) &&
                            live->h == static_cast<int>(d.height);
        if (liveOk) {
            // Ride the live target's view (swap-view when the desc
            // demands it - the kHdrCombine combineSecond pattern).
            VkImageView view = live->view;
            const auto& s = d.destinationSelect;
            const bool swap = s[0] == 6 && s[1] == 5 && s[2] == 4 &&
                              s[3] == 7 &&
                              format != VK_FORMAT_B8G8R8A8_UNORM;
            if (swap) {
                if (live->swapView == VK_NULL_HANDLE) {
                    VkImageViewCreateInfo vi{
                        VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                    vi.image = live->img;
                    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
                    vi.format = live->format;
                    vi.components = {
                        VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                        VK_COMPONENT_SWIZZLE_R,
                        VK_COMPONENT_SWIZZLE_A};
                    vi.subresourceRange = {
                        VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    if (rt_.vkCreateImageView(device_, &vi, nullptr,
                                              &live->swapView) !=
                        VK_SUCCESS) {
                        job_.failureStage = "writer live swap view";
                        return false;
                    }
                }
                view = live->swapView;
            }
            writerLive_[i] = live;
            writerViews_[i] = view;
            // TEMP G12-543: which slots ride live targets vs uploads.
            {
                static uint64_t seenLive[8] = {};
                bool logged = false;
                for (auto& s : seenLive) if (s == plan.psProgramAddress) logged = true;
                if (!logged) {
                    for (auto& s : seenLive) if (!s) { s = plan.psProgramAddress; break; }
                    FL_LOG("[writer-slot] ps=%llx slot=%d page=%llx source=live",
                           static_cast<unsigned long long>(plan.psProgramAddress),
                           i, static_cast<unsigned long long>(page));
                }
            }
            if (isQuad) FL_LOG("[g12-quad-texture] slot=%d page=%llx source=live extent=%ux%u",
                              i, static_cast<unsigned long long>(page), d.width, d.height);
            // Release any owned image this slot no longer uses.
            if (owned[i]->img != VK_NULL_HANDLE) {
                if (owned[i]->view != VK_NULL_HANDLE)
                    FlushChainBatch();
                // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
                if (owned[i]->view != VK_NULL_HANDLE)
                    rt_.vkDestroyImageView(device_, owned[i]->view,
                                           nullptr);
                if (owned[i]->img != VK_NULL_HANDLE)
                    rt_.vkDestroyImage(device_, owned[i]->img, nullptr);
                rt_.vkFreeMemory(device_, owned[i]->mem, nullptr);
                *owned[i] = ProduceImage{};
            }
            continue;
        }
        // Owned upload slot: recreate on any descriptor change.
        auto& slot = *owned[i];
        if (slot.img != VK_NULL_HANDLE &&
            (slot.addr != d.baseAddress || slot.w != d.width ||
             slot.h != d.height || slot.pitch != d.pitch ||
             slot.format != format)) {
            if (slot.view != VK_NULL_HANDLE || slot.img != VK_NULL_HANDLE)
                FlushChainBatch();
            // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
            if (slot.view != VK_NULL_HANDLE)
                rt_.vkDestroyImageView(device_, slot.view, nullptr);
            if (slot.img != VK_NULL_HANDLE)
                rt_.vkDestroyImage(device_, slot.img, nullptr);
            rt_.vkFreeMemory(device_, slot.mem, nullptr);
            slot = ProduceImage{};
        }
        if (slot.img == VK_NULL_HANDLE) {
            if (!AllocImage(d.width, d.height, format,
                            VK_IMAGE_USAGE_SAMPLED_BIT |
                                VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            &slot.img, &slot.mem)) {
                job_.failureStage = "writer slot image allocation";
                return false;
            }
            VkImageViewCreateInfo vi{
                VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = slot.img;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = format;
            // The swap law: [6,5,4,7] on a channel-ordered format
            // rides the view; B8G8R8A8 carries the swap in the format
            // (default components).
            const auto& s = d.destinationSelect;
            if (s[0] == 6 && s[1] == 5 && s[2] == 4 && s[3] == 7 &&
                format != VK_FORMAT_B8G8R8A8_UNORM) {
                vi.components = {
                    VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                    VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
            }
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1,
                                   0, 1};
            if (rt_.vkCreateImageView(device_, &vi, nullptr,
                                      &slot.view) != VK_SUCCESS) {
                job_.failureStage = "writer slot image view";
                return false;
            }
            slot.addr = d.baseAddress;
            slot.w = d.width;
            slot.h = d.height;
            slot.pitch = d.pitch;
            slot.format = format;
        }
        const size_t bytes = RowBytes(d.pitch, format) * d.height;
        if (!fl::hle::ReadableRange(d.baseAddress, bytes)) {
            job_.failureStage = "writer slot guest range";
            return false;
        }
        if (isQuad) {
            size_t first = 0;
            const auto* data = reinterpret_cast<const void*>(d.baseAddress);
            const bool nonzero = FirstNonZero(data, bytes, &first);
            uint32_t head = 0;
            std::memcpy(&head, data, (std::min)(bytes, sizeof(head)));
            FL_LOG("[g12-quad-texture] slot=%d addr=%llx extent=%ux%u tile=%u nonzero=%d first=%zu head=%08x",
                   i, static_cast<unsigned long long>(d.baseAddress), d.width, d.height,
                   d.tileMode, nonzero, first, head);
        }
        const bool glyphAtlas = isGlyph && d.tileMode == 13 && d.pitch == d.width &&
            d.width % 8 == 0 && d.height % 8 == 0 && format == VK_FORMAT_R8G8B8A8_UNORM;
        uploads[i] = {format, d.width, d.height, d.pitch, d.baseAddress,
                      stageNeed,
                      !TileModeLikelyLinear(d.tileMode) && !(isQuad && d.width == 1 && d.height == 1),
                      glyphAtlas};
        stageNeed += bytes;
        writerViews_[i] = slot.view;
        // TEMP G12-543: which slots fall back to guest-memory uploads.
        {
            static uint64_t seenUp[8] = {};
            bool logged = false;
            for (auto& s : seenUp) if (s == plan.psProgramAddress) logged = true;
            if (!logged) {
                for (auto& s : seenUp) if (!s) { s = plan.psProgramAddress; break; }
                FL_LOG("[writer-slot] ps=%llx slot=%d page=%llx source=upload tile=%u",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       i, static_cast<unsigned long long>(page), d.tileMode);
            }
        }
    }
    // The staging + the nonzero gate (the producer's law): a tiled
    // input with nonzero content would sample as garbage without a
    // detiler - refuse it loudly.
    if (stageNeed > 0) {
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
            if (!AllocBuffer(stageNeed,
                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                             &produceStage_, &produceStageMem_,
                             &produceStageMap_)) {
                job_.failureStage = "writer staging allocation";
                return false;
            }
            produceStageBytes_ = stageNeed;
        }
        for (int i = 0; i < 4; ++i) {
            const auto& u = uploads[i];
            if (u.addr == 0) continue;
            if (u.glyphAtlas) {
                DetileGlyphAtlas(static_cast<uint8_t*>(produceStageMap_) + u.stageOffset,
                                reinterpret_cast<const uint8_t*>(u.addr), u.w, u.h);
                continue;
            }
            std::memcpy(
                static_cast<uint8_t*>(produceStageMap_) +
                    u.stageOffset,
                reinterpret_cast<const void*>(u.addr),
                RowBytes(u.pitch, u.format) * u.h);
            size_t nonzeroOffset = 0;
            if (u.tiled &&
                FirstNonZero(
                    static_cast<uint8_t*>(produceStageMap_) +
                        u.stageOffset,
                    RowBytes(u.pitch, u.format) * u.h,
                    &nonzeroOffset)) {
                FL_LOG(
                    "[g12-writer] tiled input NONZERO - detile "
                    "unsupported, pass fails closed: addr=%llx "
                    "%ux%u pitch=%u bytes-nonzero-at=%zu",
                    static_cast<unsigned long long>(u.addr), u.w,
                    u.h, u.pitch, nonzeroOffset);
                job_.failureStage = "writer tiled input nonzero";
                return false;
            }
        }
    }
    // The s12 table texel (binding 8): 256 bytes of the descriptor
    // table (both families' SMRD bases walk 0..27).
    if (produceS2Buf_ == VK_NULL_HANDLE) {
        if (!AllocBuffer(kProduceS2Bytes,
                         VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                         &produceS2Buf_, &produceS2Mem_,
                         &produceS2Map_)) {
            job_.failureStage = "writer s2 buffer allocation";
            return false;
        }
        VkBufferViewCreateInfo view{
            VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
        view.buffer = produceS2Buf_;
        view.format = VK_FORMAT_R32_UINT;
        view.range = kProduceS2Bytes;
        if (rt_.vkCreateBufferView(device_, &view, nullptr,
                                   &produceS2View_) != VK_SUCCESS) {
            job_.failureStage = "writer s2 buffer view";
            return false;
        }
    }
    std::memcpy(produceS2Map_,
                reinterpret_cast<const void*>(route.descPtrAddr),
                kProduceS2Bytes);
    // The writer's VS scalar texel (binding 16): the V# at the VS ud
    // words 4..5 (G12-348 - the VS's S_BUFFER site dereferences it,
    // same texel law as the PS's sites).
    if (!isQuad) {
    const uint64_t vsAddr =
        static_cast<uint64_t>(plan.userDataVs[4]) |
        (static_cast<uint64_t>(plan.userDataVs[5] & 0xFFu) << 32);
    if (vsAddr < 0x1000000ull ||
        !fl::hle::ReadableRange(vsAddr, kProduceS2Bytes)) {
        job_.failureStage = "writer vs scalar range";
        return false;
    }
    if (writerVsScalar_.buffer == VK_NULL_HANDLE) {
        if (!AllocBuffer(kProduceS2Bytes,
                         VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                         &writerVsScalar_.buffer, &writerVsScalar_.memory,
                         &writerVsScalar_.mapped)) {
            job_.failureStage = "writer vs scalar allocation";
            return false;
        }
        VkBufferViewCreateInfo view{
            VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
        view.buffer = writerVsScalar_.buffer;
        view.format = VK_FORMAT_R32_UINT;
        view.range = kProduceS2Bytes;
        if (rt_.vkCreateBufferView(device_, &view, nullptr,
                                   &writerVsScalar_.view) != VK_SUCCESS) {
            job_.failureStage = "writer vs scalar view";
            return false;
        }
    }
    std::memcpy(writerVsScalar_.mapped,
                reinterpret_cast<const void*>(vsAddr), kProduceS2Bytes);
    }
    // The second scalar V# (binding 11): the writer's S_BUFFER site
    // (d064) reads the buffer descriptor at table words 24..27; the
    // root's S_BUFFER site (d065) reads the one at words 28..31. The
    // desc words are decoded manually (the T#-shaped words would
    // reject DecodeGnmBufferDescriptor: 0x94e00f2e>>30 = 2).
    const uint32_t s11Off = hasFourth ? 28 : 24;
    uint64_t s11Addr =
        static_cast<uint64_t>(blocks[s11Off]) |
        (static_cast<uint64_t>(blocks[s11Off + 1] & 0xFFu) << 32);
    // G12-543: the shifted writer families (16da8ae00/16da8e400) keep
    // the table's s11 slot empty because BOTH families' SMRD bases walk
    // the descriptor table itself - the s12:s13 table doubles as the
    // scalar buffer. Fall back to it when the slot is empty. The filter
    // family's real constants sit at 0xf1268c-class pages BELOW 16MB,
    // so the validity floor is 1MB, not 16MB.
    if (s11Addr < 0x100000ull) s11Addr = route.descPtrAddr;
    size_t s11Bytes = kProduceS2Bytes;
    if (isQuad) {
        const auto scalar = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(blocks + s11Off, 4));
        const size_t minimum = (isGlyph ? 35u : 59u) * sizeof(uint32_t);
        if (!scalar || scalar->ByteSize() < minimum) return false;
        s11Bytes = static_cast<size_t>((std::min)(uint64_t{kProduceS2Bytes}, scalar->ByteSize()));
    }
    if (s11Addr < 0x100000ull || !fl::hle::ReadableRange(s11Addr, s11Bytes)) {
        // G12-543: the signature-admitted writer shapes include shifted
        // ui-effect tables with an empty s11 slot - defer them (the
        // dispatcher continues the frame) instead of failing the pass
        // and stalling the display chain at this writer.
        job_.deferredInputs = true;
        job_.failureStage = "writer s11 range";
        return false;
    }
    if (writerS11_.buffer == VK_NULL_HANDLE) {
        if (!AllocBuffer(kProduceS2Bytes,
                         VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                         &writerS11_.buffer, &writerS11_.memory,
                         &writerS11_.mapped)) {
            job_.failureStage = "writer s11 buffer allocation";
            return false;
        }
        VkBufferViewCreateInfo view{
            VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
        view.buffer = writerS11_.buffer;
        view.format = VK_FORMAT_R32_UINT;
        view.range = kProduceS2Bytes;
        if (rt_.vkCreateBufferView(device_, &view, nullptr,
                                   &writerS11_.view) != VK_SUCCESS) {
            job_.failureStage = "writer s11 buffer view";
            return false;
        }
    }
    std::memcpy(writerS11_.mapped,
                reinterpret_cast<const void*>(s11Addr), s11Bytes);
    // TEMP G12-543: the game never fills the display writer's scalar
    // buffer in our port (its fill path is still unknown), leaving the
    // layer weights at zero and the composite black. Experiment: inject
    // candidate patterns when the buffer reads all-zero.
    {
        static const char* fixMode = std::getenv("FL_WRITER_CONST_FIX");
        {
            static bool probed = false;
            if (!probed) {
                probed = true;
                FL_LOG("[writer-const-fix] probe ps=%llx mode=%c",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       fixMode ? fixMode[0] : '-');
            }
        }
        if (fixMode && fixMode[0] && plan.psProgramAddress == 0x16da88700ull) {
            const auto* raw = reinterpret_cast<const uint32_t*>(writerS11_.mapped);
            bool allZero = true;
            for (size_t k = 0; k < kProduceS2Bytes / 4; ++k)
                if (raw[k]) { allZero = false; break; }
            static unsigned dbgLogged = 0;
            if (dbgLogged++ < 4)
                FL_LOG("[writer-const-fix] dbg ps=%llx w: %08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x",
                       static_cast<unsigned long long>(plan.psProgramAddress),
                       raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6], raw[7],
                       raw[8], raw[9], raw[10], raw[11], raw[12], raw[13], raw[14], raw[15],
                       raw[16], raw[17], raw[18], raw[19], raw[20], raw[21], raw[22], raw[23],
                       raw[24], raw[25], raw[26], raw[27], raw[28], raw[29], raw[30], raw[31],
                       raw[32], raw[33], raw[34], raw[35], raw[36], raw[37], raw[38], raw[39],
                       raw[40], raw[41], raw[42], raw[43], raw[44], raw[45], raw[46], raw[47]);
            bool headZero = true;
            for (size_t k = 0; k < 16; ++k)  // the first four scalar records
                if (raw[k]) { headZero = false; break; }
            if (headZero && fixMode[0] != '4') {
                auto* w = reinterpret_cast<uint32_t*>(writerS11_.mapped);
                for (size_t k = 0; k < 16; ++k) w[k] = 0x3F800000u;  // 1.0f
                static unsigned fixLogged = 0;
                if (fixLogged++ < 4)
                    FL_LOG("[writer-const-fix] mode=%c injected ps=%llx",
                           fixMode[0], static_cast<unsigned long long>(plan.psProgramAddress));
            }
            // Mode 4: the mix weights ride texels 8-15 (words 32-63); the
            // game's fill never lands there, leaving descriptor bytes as
            // garbage weights (~0.0006) that kill the scene layer.
            if (headZero && fixMode[0] == '4') {
                auto* w = reinterpret_cast<uint32_t*>(writerS11_.mapped);
                for (size_t k = 0; k < 16; ++k) w[k] = 0x3F800000u;   // records 0-1 = 1.0f
                for (size_t k = 32; k < 64; ++k) w[k] = 0x3F800000u;  // texels 8-15 = 1.0f
                static unsigned fix4Logged = 0;
                if (fix4Logged++ < 4)
                    FL_LOG("[writer-const-fix] mode=4 injected ps=%llx",
                           static_cast<unsigned long long>(plan.psProgramAddress));
            }
        }
    }
    // TEMP G12-543: sample the scalar constants LATE (the game fills
    // the cbuffer per state; the first-call snapshot is all-zero).
    {
        static uint64_t count[8] = {};
        static uint64_t who[8] = {};
        size_t ix = SIZE_MAX;
        for (size_t k = 0; k < 8; ++k) {
            if (who[k] == plan.psProgramAddress) { ix = k; break; }
            if (!who[k]) { who[k] = plan.psProgramAddress; ix = k; break; }
        }
        if (ix != SIZE_MAX && ++count[ix] % 512 == 0) {
            const float* cv = reinterpret_cast<const float*>(writerS11_.mapped);
            FL_LOG("[writer-const] ps=%llx n=%llu s11@%llx f: %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g",
                   static_cast<unsigned long long>(plan.psProgramAddress),
                   static_cast<unsigned long long>(count[ix]),
                   static_cast<unsigned long long>(s11Addr),
                   cv[0], cv[1], cv[2], cv[3], cv[4], cv[5], cv[6], cv[7],
                   cv[8], cv[9], cv[10], cv[11]);
        }
    }
    if (s11Bytes < kProduceS2Bytes)
        std::memset(static_cast<uint8_t*>(writerS11_.mapped) + s11Bytes, 0, kProduceS2Bytes - s11Bytes);
    if (isQuad) {
        const auto raw = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(blocks + (isGlyph ? 20 : 24), 4));
        if (!raw || raw->baseAddress < 0x1000000ull || !raw->ByteSize() || raw->ByteSize() > kProduceS2Bytes ||
            (isGlyph && raw->ByteSize() < 59 * sizeof(uint32_t)) ||
            !fl::hle::ReadableRange(raw->baseAddress, raw->ByteSize())) {
            job_.failureStage = "quad raw buffer range";
            return false;
        }
        if (copyS10_.buffer == VK_NULL_HANDLE &&
            !AllocBuffer(kProduceS2Bytes, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                         &copyS10_.buffer, &copyS10_.memory, &copyS10_.mapped)) return false;
        if (copyS10_.view == VK_NULL_HANDLE) {
            VkBufferViewCreateInfo view{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
            view.buffer = copyS10_.buffer;
            view.format = VK_FORMAT_R32_UINT;
            view.range = kProduceS2Bytes;
            if (rt_.vkCreateBufferView(device_, &view, nullptr, &copyS10_.view) != VK_SUCCESS) return false;
        }
        std::memcpy(copyS10_.mapped, reinterpret_cast<const void*>(raw->baseAddress), raw->ByteSize());
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = dset_;
        write.dstBinding = 10;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
        write.pTexelBufferView = &copyS10_.view;
        rt_.vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    }

    // The descriptor writes: the writer family (16da88700/16da91000)
    // walks images 0/t8/t0(+t0 again at binding 7), the root walks
    // 0/t8/t0-as-b4/t16-as-b7. Binding 0 (the entry) rides
    // EnsureChainInputs via outEntryView.
    VkImageView b4 = writerViews_[isQuad && !isGlyph ? 3 : 2];
    VkImageView b6 = writerViews_[isQuad ? 2 : 1];
    VkImageView b7 = writerViews_[isQuad ? 1 : isRoot ? 3 : 2];
    VkDescriptorImageInfo infos[3] = {};
    const VkImageView views[3] = {b4, b6, b7};
    for (int i = 0; i < 3; ++i) {
        infos[i].imageView = views[i];
        infos[i].imageLayout =
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    VkDescriptorImageInfo smpInfo{};
    smpInfo.sampler = sampler_;
    VkWriteDescriptorSet writes[5] = {};
    for (int i = 0; i < 3; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = dset_;
        writes[i].dstBinding = i == 0 ? 4 : (i == 1 ? 6 : 7);
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[i].descriptorCount = 1;
        writes[i].pImageInfo = &infos[i];
    }
    writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[3].dstSet = dset_;
    writes[3].dstBinding = 9;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[3].descriptorCount = 1;
    writes[3].pImageInfo = &smpInfo;
    writes[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[4].dstSet = dset_;
    writes[4].dstBinding = 8;
    writes[4].descriptorType =
        VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[4].descriptorCount = 1;
    writes[4].pTexelBufferView = &produceS2View_;
    rt_.vkUpdateDescriptorSets(device_, 5, writes, 0, nullptr);
    VkWriteDescriptorSet w11{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w11.dstSet = dset_;
    w11.dstBinding = 11;
    w11.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    w11.descriptorCount = 1;
    w11.pTexelBufferView = &writerS11_.view;
    rt_.vkUpdateDescriptorSets(device_, 1, &w11, 0, nullptr);
    VkWriteDescriptorSet w16{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w16.dstSet = dset_;
    w16.dstBinding = 16;
    w16.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    w16.descriptorCount = 1;
    w16.pTexelBufferView = &writerVsScalar_.view;
    if (!isQuad) rt_.vkUpdateDescriptorSets(device_, 1, &w16, 0, nullptr);
    *outEntryView = writerViews_[0];
    return true;
}

// The owned display-writer slots' uploads: the same
// UNDEFINED -> TRANSFER_DST -> SHADER_READ barrier chain as the
// producer, in the same slot order the ensure pass staged.
bool VulkanDrawRenderer::RecordDisplayCopyUploads() {
    const int slotCount = job_.psAddr == kTitleHdrPostPs ? 5 : 6;
    for (int i = 0; i < slotCount; ++i) {
        const auto& s = copyOwned_[i];
        if (s.img == VK_NULL_HANDLE) continue;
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
        copy.bufferOffset = static_cast<VkDeviceSize>(
            i == 0 ? 0 : [&] {
                size_t off = 0;
                for (int j = 0; j < i; ++j) {
                    const auto& p = copyOwned_[j];
                    if (p.img != VK_NULL_HANDLE)
                        off += RowBytes(p.pitch, p.format) * p.h;
                }
                return off;
            }());
        rt_.vkCmdCopyBufferToImage(cmd_, produceStage_, s.img,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   1, &copy);
        Barrier(rt_, cmd_, s.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
    return true;
}

bool VulkanDrawRenderer::RecordDisplayWriterUploads(
    const ChainRoute& route) {
    (void)route;
    const ProduceImage* slots[4] = {&produceEntry_, &produceEpoch1_,
                                    &produceGroup3_, &produceT16_};
    size_t stageOffset = 0;
    for (int i = 0; i < 4; ++i) {
        const auto& s = *slots[i];
        if (s.img == VK_NULL_HANDLE) continue;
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
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   1, &copy);
        Barrier(rt_, cmd_, s.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        stageOffset += bytes;
    }
    return true;
}

void VulkanDrawRenderer::DestroyProduceInputs() {
    if (device_ == VK_NULL_HANDLE) return;
    if (uiCompareTyped_.view != VK_NULL_HANDLE)
        rt_.vkDestroyBufferView(device_, uiCompareTyped_.view, nullptr);
    if (uiCompareTyped_.buffer != VK_NULL_HANDLE)
        rt_.vkDestroyBuffer(device_, uiCompareTyped_.buffer, nullptr);
    if (uiCompareTyped_.mapped != nullptr)
        rt_.vkUnmapMemory(device_, uiCompareTyped_.memory);
    if (uiCompareTyped_.memory != VK_NULL_HANDLE)
        rt_.vkFreeMemory(device_, uiCompareTyped_.memory, nullptr);
    uiCompareTyped_ = {};
    if (uiEffectSwapView_ != VK_NULL_HANDLE)
        rt_.vkDestroyImageView(device_, uiEffectSwapView_, nullptr);
    if (uiEffectImage_.view != VK_NULL_HANDLE ||
        uiEffectImage_.img != VK_NULL_HANDLE)
        FlushChainBatch();
    // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
    if (uiEffectImage_.view != VK_NULL_HANDLE)
        rt_.vkDestroyImageView(device_, uiEffectImage_.view, nullptr);
    if (uiEffectImage_.img != VK_NULL_HANDLE)
        rt_.vkDestroyImage(device_, uiEffectImage_.img, nullptr);
    if (uiEffectImage_.mem != VK_NULL_HANDLE)
        rt_.vkFreeMemory(device_, uiEffectImage_.mem, nullptr);
    uiEffectSwapView_ = VK_NULL_HANDLE;
    uiEffectImage_ = {};
    if (uiEffectScalar_.view != VK_NULL_HANDLE)
        rt_.vkDestroyBufferView(device_, uiEffectScalar_.view, nullptr);
    if (uiEffectScalar_.buffer != VK_NULL_HANDLE)
        rt_.vkDestroyBuffer(device_, uiEffectScalar_.buffer, nullptr);
    if (uiEffectScalar_.mapped != nullptr)
        rt_.vkUnmapMemory(device_, uiEffectScalar_.memory);
    if (uiEffectScalar_.memory != VK_NULL_HANDLE)
        rt_.vkFreeMemory(device_, uiEffectScalar_.memory, nullptr);
    uiEffectScalar_ = {};
    for (auto* slot :
         {&produceEntry_, &produceEpoch1_, &produceGroup3_,
          &produceT16_}) {
        if (slot->view != VK_NULL_HANDLE || slot->img != VK_NULL_HANDLE)
            FlushChainBatch();
        // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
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
    if (writerS11_.view != VK_NULL_HANDLE) {
        rt_.vkDestroyBufferView(device_, writerS11_.view, nullptr);
        writerS11_.view = VK_NULL_HANDLE;
    }
    if (writerS11_.buffer != VK_NULL_HANDLE) {
        rt_.vkDestroyBuffer(device_, writerS11_.buffer, nullptr);
        writerS11_.buffer = VK_NULL_HANDLE;
    }
    if (writerS11_.mapped != nullptr) {
        rt_.vkUnmapMemory(device_, writerS11_.memory);
        writerS11_.mapped = nullptr;
    }
    if (writerS11_.memory != VK_NULL_HANDLE) {
        rt_.vkFreeMemory(device_, writerS11_.memory, nullptr);
        writerS11_.memory = VK_NULL_HANDLE;
    }
    if (writerVsScalar_.view != VK_NULL_HANDLE) {
        rt_.vkDestroyBufferView(device_, writerVsScalar_.view, nullptr);
        writerVsScalar_.view = VK_NULL_HANDLE;
    }
    if (writerVsScalar_.buffer != VK_NULL_HANDLE) {
        rt_.vkDestroyBuffer(device_, writerVsScalar_.buffer, nullptr);
        writerVsScalar_.buffer = VK_NULL_HANDLE;
    }
    if (writerVsScalar_.mapped != nullptr) {
        rt_.vkUnmapMemory(device_, writerVsScalar_.memory);
        writerVsScalar_.mapped = nullptr;
    }
    if (writerVsScalar_.memory != VK_NULL_HANDLE) {
        rt_.vkFreeMemory(device_, writerVsScalar_.memory, nullptr);
        writerVsScalar_.memory = VK_NULL_HANDLE;
    }
    for (auto& slot : copyOwned_) {
        if (slot.view != VK_NULL_HANDLE || slot.img != VK_NULL_HANDLE)
            FlushChainBatch();
        // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
        if (slot.view != VK_NULL_HANDLE)
            rt_.vkDestroyImageView(device_, slot.view, nullptr);
        if (slot.img != VK_NULL_HANDLE)
            rt_.vkDestroyImage(device_, slot.img, nullptr);
        if (slot.mem != VK_NULL_HANDLE)
            rt_.vkFreeMemory(device_, slot.mem, nullptr);
        slot = ProduceImage{};
    }
    if (copyS10_.view != VK_NULL_HANDLE) {
        rt_.vkDestroyBufferView(device_, copyS10_.view, nullptr);
        copyS10_.view = VK_NULL_HANDLE;
    }
    if (copyS10_.buffer != VK_NULL_HANDLE) {
        rt_.vkDestroyBuffer(device_, copyS10_.buffer, nullptr);
        copyS10_.buffer = VK_NULL_HANDLE;
    }
    if (copyS10_.mapped != nullptr) {
        rt_.vkUnmapMemory(device_, copyS10_.memory);
        copyS10_.mapped = nullptr;
    }
    if (copyS10_.memory != VK_NULL_HANDLE) {
        rt_.vkFreeMemory(device_, copyS10_.memory, nullptr);
        copyS10_.memory = VK_NULL_HANDLE;
    }
    produceStageBytes_ = 0;
}

}  // namespace fl::gpu
