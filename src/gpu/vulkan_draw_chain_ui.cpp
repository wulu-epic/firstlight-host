#include "gpu/vulkan_draw.h"

#include <array>
#include <cstring>

#include "base/log.h"
#include "gpu/nonzero_scan.h"
#include "gpu/ui_effect_resources.h"
#include "hle/libgnm_queue.h"

namespace fl::gpu {

bool VulkanDrawRenderer::EnsureUiTileScalars() {
  const auto& ud = job_.plan.userDataPs;
  const uint64_t table = ud[12] | (uint64_t{ud[13]} << 32);
  uint32_t words[8]{};
  if (ud[8] != 0x880 || ud[9] != 0xfff000 || ud[10] != 0x0a500000 || ud[11] ||
      !fl::hle::ReadableRange(table, sizeof(words))) {
    job_.failureStage = "ui tile sampler or descriptor table";
    return false;
  }
  std::memcpy(words, reinterpret_cast<const void*>(table), sizeof(words));
  const auto buffers = DecodeUiTileScalars(words);
  if (!buffers || !produceS2Map_ || !produceS2View_) {
    job_.failureStage = "ui tile scalar descriptors";
    return false;
  }
  // The preceding display copy allocated the same 256-byte texel buffers.
  // Submissions wait for completion before repopulating their contents.
  const Menu11Buffer* slots[] = {&writerS11_, &copyS10_};
  for (size_t i = 0; i < (*buffers).size(); ++i) {
    const auto& guest = (*buffers)[i];
    if (!slots[i]->mapped || !slots[i]->view ||
        !fl::hle::ReadableRange(guest.baseAddress, static_cast<size_t>(guest.ByteSize()))) {
      job_.failureStage = "ui tile scalar range or staging";
      return false;
    }
  }
  std::memcpy(produceS2Map_, words, sizeof(words));
  for (size_t i = 0; i < (*buffers).size(); ++i) {
    const auto& guest = (*buffers)[i];
    std::memset(slots[i]->mapped, 0, 256);
    std::memcpy(slots[i]->mapped, reinterpret_cast<const void*>(guest.baseAddress),
                static_cast<size_t>(guest.ByteSize()));
  }
  constexpr uint32_t bindings[] = {8, 11, 10};
  const VkBufferView views[] = {produceS2View_, slots[0]->view, slots[1]->view};
  VkWriteDescriptorSet writes[3]{};
  for (size_t i = 0; i < std::size(writes); ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = dset_;
    writes[i].dstBinding = bindings[i];
    writes[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[i].descriptorCount = 1;
    writes[i].pTexelBufferView = &views[i];
  }
  rt_.vkUpdateDescriptorSets(device_, 3, writes, 0, nullptr);
  return true;
}

bool VulkanDrawRenderer::EnsureUiFinalInputs(ChainTarget* source, ChainTarget* output,
                                            std::array<ChainTarget*, 4>& live) {
  const auto fail = [&](const char* stage) {
    job_.failureStage = stage;
    return false;
  };
  const auto& ud = job_.plan.userDataPs;
  const uint64_t table = ud[12] | (uint64_t{ud[13]} << 32);
  uint32_t words[36]{};
  if (!fl::hle::ReadableRange(table, sizeof(words))) return fail("ui final table range");
  std::memcpy(words, reinterpret_cast<const void*>(table), sizeof(words));
  const auto resources = DecodeUiFinalTable(words);
  if (!resources || ud[8] != 0x892 || ud[9] != 0xfff000 ||
      ud[10] != 0x05000000 || ud[11] != 0 || !source || source == output ||
      source->format != VK_FORMAT_B8G8R8A8_UNORM)
    return fail("ui final descriptor layout");

  constexpr VkFormat formats[] = {VK_FORMAT_B8G8R8A8_UNORM,
      VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16_SFLOAT};
  static bool tracedR16 = false;
  if (!tracedR16) {
    tracedR16 = true;
    for (size_t i = 2; i < live.size(); ++i) {
      const auto& desc = (*resources)[i];
      const size_t bytes = static_cast<size_t>(desc.pitch) * desc.height * 2;
      const bool readable = bytes <= 8 * 1024 * 1024 &&
                            fl::hle::ReadableRange(desc.baseAddress, bytes);
      size_t first = 0;
      const bool nonzero = readable && FirstNonZero(
          reinterpret_cast<const void*>(desc.baseAddress), bytes, &first);
      FL_LOG("[g12-r16-memory] page=%llx tile=%u extent=%ux%u pitch=%u "
             "logical-bytes=%zu readable=%d nonzero=%d first=%zu",
             static_cast<unsigned long long>(desc.baseAddress >> 8), desc.tileMode,
             desc.width, desc.height, desc.pitch, bytes, readable, nonzero, first);
    }
  }
  for (size_t i = 0; i < live.size(); ++i) {
    const auto& desc = (*resources)[i];
    auto* target = FindChainTarget(desc.baseAddress >> 8);
    if (!target || !target->valid || target == output || target->format != formats[i] ||
        target->w != static_cast<int>(desc.width) || target->h != static_cast<int>(desc.height)) {
      job_.deferredInputs = !target || !target->valid;
      static bool logged[4]{};
      if (!logged[i]) {
        logged[i] = true;
        FL_LOG("[g12-ui-final] page=%llx table-word=%zu found=%d valid=%d actual-format=%d expected-format=%d",
               static_cast<unsigned long long>(desc.baseAddress >> 8), i * 8,
               target != nullptr, target && target->valid,
               target ? static_cast<int>(target->format) : -1, static_cast<int>(formats[i]));
      }
      return fail("ui final image missing or incompatible");
    }
    live[i] = target;
  }
  const auto srgb = [&](ChainTarget* image) {
    if (image->srgbView != VK_NULL_HANDLE) return true;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = image->img;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_B8G8R8A8_SRGB;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return rt_.vkCreateImageView(device_, &vi, nullptr, &image->srgbView) == VK_SUCCESS;
  };
  if (!srgb(source) || !srgb(live[0])) return fail("ui final sRGB views");
  if (!produceS2Map_ || produceS2View_ == VK_NULL_HANDLE || menu11Point_ == VK_NULL_HANDLE)
    return fail("ui final sampler or table buffer unavailable");
  std::memcpy(produceS2Map_, words, sizeof(words));

  const VkImageView views[] = {source->srgbView, live[0]->srgbView, live[1]->view,
                               live[2]->view, live[3]->view};
  constexpr uint32_t bindings[] = {0, 12, 4, 6, 7};
  VkDescriptorImageInfo images[5]{};
  VkDescriptorImageInfo point{};
  point.sampler = menu11Point_;
  VkWriteDescriptorSet writes[8]{};
  for (auto& write : writes) {
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = dset_;
    write.descriptorCount = 1;
  }
  for (size_t i = 0; i < 5; ++i) {
    images[i].imageView = views[i];
    images[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    writes[i].dstBinding = bindings[i];
    writes[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[i].pImageInfo = &images[i];
  }
  writes[5].dstBinding = 1;
  writes[6].dstBinding = 9;
  for (size_t i = 5; i <= 6; ++i) {
    writes[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[i].pImageInfo = &point;
  }
  writes[7].dstBinding = 8;
  writes[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
  writes[7].pTexelBufferView = &produceS2View_;
  rt_.vkUpdateDescriptorSets(device_, 8, writes, 0, nullptr);
  return true;
}

}  // namespace fl::gpu
