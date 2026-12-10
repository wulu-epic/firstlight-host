// G5 slice 4: the Vulkan draw executor's pipeline + buffer-fill half.
// Init/Shutdown live in vulkan_draw_init.cpp, the memory helpers in
// vulkan_draw_res.cpp, the per-draw commands in vululkan_draw.cpp's
// sibling vulkan_draw.cpp.
#include "gpu/vulkan_draw.h"

#include "gpu/draw_topology.h"
#include "gpu/gnm_image_descriptor.h"

#include "../base/log.h"
#include "../hle/libgnm_queue.h"
#include "../hle/libgnm_shblob.h"
#include "shaders/gcn_spirv.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace fl::gpu {
namespace {
// The synthetic strip: a 4-vertex fullscreen quad (pos.xy + uv per
// vertex, float4 each) - the stand-in when the VS tbuffer descriptor
// is absent/unparseable (a logged known-difference).
constexpr uint32_t kSynthStrip[16] = {
    0xbf800000u, 0xbf800000u, 0x00000000u, 0x00000000u,  // -1,-1 uv 0,0
    0x3f800000u, 0xbf800000u, 0x3f800000u, 0x00000000u,  // +1,-1 uv 1,0
    0xbf800000u, 0x3f800000u, 0x00000000u, 0x3f800000u,  // -1,+1 uv 0,1
    0x3f800000u, 0x3f800000u, 0x3f800000u, 0x3f800000u,  // +1,+1 uv 1,1
};
}  // namespace

bool VulkanDrawRenderer::BuildPipeline(uint64_t vsAddr, uint64_t psAddr,
                                       InputKind kind) {
  const auto topology =
      ResolveDrawTopology(job_.plan.primitiveType, kind == InputKind::Movie);
  if (!topology) return false;
  const auto key = DrawPipelineKey(
      vsAddr, psAddr, static_cast<uint64_t>(kind), *topology);
  if (pipe_ != VK_NULL_HANDLE && key == pipeKey_) return true;
  rt_.vkDeviceWaitIdle(device_);
  if (pipe_ != VK_NULL_HANDLE) {
    rt_.vkDestroyPipeline(device_, pipe_, nullptr);
    pipe_ = VK_NULL_HANDLE;
  }
  if (vsMod_ != VK_NULL_HANDLE) {
    rt_.vkDestroyShaderModule(device_, vsMod_, nullptr);
    vsMod_ = VK_NULL_HANDLE;
  }
  if (psMod_ != VK_NULL_HANDLE) {
    rt_.vkDestroyShaderModule(device_, psMod_, nullptr);
    psMod_ = VK_NULL_HANDLE;
  }
  // Translate both stages from the engine's own programs (the cached
  // path). The interface reaches the emitted module (E116: the VS's
  // tbuffer rides set 0 binding 2 - the layout's VERTEX texel-buffer
  // binding; 0/1 = the PS image/sampler pair; the PS's declared
  // inputs derive from its own VINTRP stream, E117).
  fl::shaders::VsSpirvIntr vsIface{};
  vsIface.texBufBinding = 2;
  vsIface.param0Location = 0;
  std::vector<uint32_t> vsWords, psWords;
  const bool vsOk =
      fl::hle::TranslateProgram(vsAddr, false, &vsWords, &vsIface);
  FL_LOG("[g5-draw] vs translate=%d words=%zu", vsOk ? 1 : 0,
         vsWords.size());
  const fl::shaders::PsResourceBinding scalarBinding{0, kScalarBufferBinding};
  fl::shaders::GcnSpirvIntr psIface{};
  constexpr fl::shaders::PsResourceBinding image{0, 0};
  constexpr fl::shaders::PsResourceBinding sampler{8, 1};
  // The chain PS family (investigation 11, the 16da94400 stream): two
  // inline image descriptors (srsrc codes 0 and 4 -> iface sgpr 0 and
  // 16), the sampler at code 2 (iface sgpr 8), and SMRD loads based
  // on code 12 (the guest descriptor/constant buffer).
  static constexpr fl::shaders::PsResourceBinding kChainImages[] = {
      {0, 0}, {16, 4}};
  static constexpr fl::shaders::PsResourceBinding kChainSamplers[] = {
      {8, 1}};
  static constexpr fl::shaders::PsResourceBinding kChainScalars[] = {
      {12, 3}};
  if (kind == InputKind::Scalar) {
    psIface.scalarBuffers = std::span(&scalarBinding, 1);
  } else if (kind == InputKind::Sampled) {
    psIface.images = std::span(&image, 1);
    psIface.samplers = std::span(&sampler, 1);
  } else if (kind == InputKind::Chain) {
    psIface.images = kChainImages;
    psIface.samplers = kChainSamplers;
    psIface.scalarBuffers = kChainScalars;
  }
  const bool psOk = fl::hle::TranslateProgram(
      psAddr, true, &psWords, nullptr,
      kind == InputKind::Movie ? nullptr : &psIface);
  FL_LOG("[g5-draw] ps translate=%d words=%zu", psOk ? 1 : 0,
         psWords.size());
  if (!vsOk || !psOk) {
    FL_LOG("[g5-draw] translate failed vs=%llx ps=%llx",
           static_cast<unsigned long long>(vsAddr),
           static_cast<unsigned long long>(psAddr));
    return false;
  }
  VkShaderModuleCreateInfo mi{
      VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  mi.pCode = vsWords.data();
  mi.codeSize = vsWords.size() * 4;
  if (rt_.vkCreateShaderModule(device_, &mi, nullptr, &vsMod_) !=
      VK_SUCCESS) {
    FL_LOG("[g5-draw] vs module failed");
    return false;
  }
  mi.pCode = psWords.data();
  mi.codeSize = psWords.size() * 4;
  if (rt_.vkCreateShaderModule(device_, &mi, nullptr, &psMod_) !=
      VK_SUCCESS) {
    FL_LOG("[g5-draw] ps module failed");
    return false;
  }
  VkPipelineShaderStageCreateInfo stages[2] = {};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = vsMod_;
  stages[0].pName = "main";
  stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = psMod_;
  stages[1].pName = "main";
  VkPipelineVertexInputStateCreateInfo vi{
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo ia{
      VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = *topology;
  VkPipelineViewportStateCreateInfo vp{
      VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vp.viewportCount = 1;
  vp.scissorCount = 1;  // dynamic
  VkPipelineRasterizationStateCreateInfo rs{
      VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = VK_CULL_MODE_NONE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState ca{};
  ca.colorWriteMask = 0xFu;
  VkPipelineColorBlendStateCreateInfo cb{
      VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1;
  cb.pAttachments = &ca;
  VkDynamicState dyns[2] = {VK_DYNAMIC_STATE_VIEWPORT,
                            VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dyn{
      VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dyn.dynamicStateCount = 2;
  dyn.pDynamicStates = dyns;
  VkGraphicsPipelineCreateInfo pi{
      VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  pi.stageCount = 2;
  pi.pStages = stages;
  pi.pVertexInputState = &vi;
  pi.pInputAssemblyState = &ia;
  pi.pViewportState = &vp;
  pi.pRasterizationState = &rs;
  pi.pMultisampleState = &ms;
  pi.pColorBlendState = &cb;
  pi.pDynamicState = &dyn;
  pi.layout = playout_;
  pi.renderPass = pass_;
  if (rt_.vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pi, nullptr,
                                    &pipe_) != VK_SUCCESS) {
    FL_LOG("[g5-draw] pipeline build failed");
    return false;
  }
  pipeKey_ = key;
  FL_LOG("[g5-draw] pipeline built vs=%llx ps=%llx",
         static_cast<unsigned long long>(vsAddr),
         static_cast<unsigned long long>(psAddr));
  return true;
}

bool VulkanDrawRenderer::EnsureVbuf(const DrawPlan& plan, bool allowSynthetic) {
  // The V# descriptor rides the VS user-data slots (E127: SH rel
  // 0x4C..0x4F = ud_VS_0..3). The gfx8 buffer-descriptor law (the
  // real stream's measured V# {c8e9a190, 00100000, 9, 20077fac}):
  // dword0 = the base FULL byte address (the direct-map region),
  // dword1 = {base_hi [7:0], stride [29:16]}, dword2 = num_records.
  // When it does not parse, the synthetic strip stands in (logged
  // once).
  const auto buffer = DecodeGnmBufferDescriptor(
      std::span(plan.userDataVs).first<4>());
  const uint8_t* src = nullptr;
  size_t bytes = sizeof(kSynthStrip);
  if (buffer && buffer->baseAddress >= 0x1000000ull && buffer->stride >= 16 &&
      buffer->records >= (allowSynthetic ? 4u : plan.vertexCount) && buffer->ByteSize() <= 65536ull &&
      fl::hle::ReadableRange(buffer->baseAddress, buffer->ByteSize())) {
    src = reinterpret_cast<const uint8_t*>(buffer->baseAddress);
    bytes = static_cast<size_t>(buffer->ByteSize());
  } else if (!allowSynthetic) {
    return false;
  } else if (!synthStripLogged_) {
    synthStripLogged_ = true;
    FL_LOG("[g5-draw] KNOWN-DIFF v# unparseable (ud0=%x ud1=%x ud2=%x) - "
           "the synthetic strip stands in",
           plan.userDataVs[0], plan.userDataVs[1], plan.userDataVs[2]);
  }
  if (vbuf_ == VK_NULL_HANDLE) {
    if (!AllocBuffer(65536,
                     VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT |
                         VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     &vbuf_, &vbufMem_, nullptr)) {
      return false;
    }
    VkBufferViewCreateInfo bvi{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    bvi.buffer = vbuf_;
    bvi.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    bvi.range = 65536;
    if (rt_.vkCreateBufferView(device_, &bvi, nullptr, &vbufView_) !=
        VK_SUCCESS) {
      return false;
    }
  }
  // Fill through a scratch staging upload on the command buffer.
  void* map = nullptr;
  VkBuffer tmp = VK_NULL_HANDLE;
  VkDeviceMemory tmpMem = VK_NULL_HANDLE;
  if (!AllocBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &tmp, &tmpMem,
                   &map)) {
    return false;
  }
  std::memcpy(map, src != nullptr ? static_cast<const void*>(src)
                                  : static_cast<const void*>(kSynthStrip),
              bytes);
  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{
      VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) return false;
  VkBufferCopy bc{};
  bc.size = bytes;
  rt_.vkCmdCopyBuffer(cmd_, tmp, vbuf_, 1, &bc);
  rt_.vkEndCommandBuffer(cmd_);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE);
  rt_.vkQueueWaitIdle(queue_);
  rt_.vkFreeMemory(device_, tmpMem, nullptr);
  rt_.vkDestroyBuffer(device_, tmp, nullptr);
  return true;
}

bool VulkanDrawRenderer::UpdateDescriptors(VkImageView view) {
  VkWriteDescriptorSet writes[3] = {};
  VkDescriptorImageInfo imgInfo{};
  imgInfo.imageView = view != VK_NULL_HANDLE ? view : frameView_;
  imgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[0].dstSet = dset_;
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[0].descriptorCount = 1;
  writes[0].pImageInfo = &imgInfo;
  VkDescriptorImageInfo smpInfo{};
  smpInfo.sampler = sampler_;
  writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[1].dstSet = dset_;
  writes[1].dstBinding = 1;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[1].descriptorCount = 1;
  writes[1].pImageInfo = &smpInfo;
  VkDescriptorBufferInfo bufInfo{};
  bufInfo.buffer = vbuf_;
  bufInfo.range = VK_WHOLE_SIZE;
  writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[2].dstSet = dset_;
  writes[2].dstBinding = 2;
  writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
  writes[2].descriptorCount = 1;
  writes[2].pTexelBufferView = &vbufView_;
  rt_.vkUpdateDescriptorSets(device_, 3, writes, 0, nullptr);
  return true;
}

bool VulkanDrawRenderer::EnsureObjects(int width, int height, VkFormat format) {
  if (fb_ != VK_NULL_HANDLE && objWidth_ == width &&
      objHeight_ == height && passFormat_ == format) {
    return true;
  }
  if (colorImage_ != VK_NULL_HANDLE) {
    rt_.vkDeviceWaitIdle(device_);
    if (fb_ != VK_NULL_HANDLE) {
      rt_.vkDestroyFramebuffer(device_, fb_, nullptr);
      fb_ = VK_NULL_HANDLE;
    }
    // The framebuffer's attachment view dies only AFTER the
    // framebuffer (E112: destroying it early = a use-after-free in
    // the driver's vkCmdBeginRenderPass).
    if (colorView_ != VK_NULL_HANDLE) {
      rt_.vkDestroyImageView(device_, colorView_, nullptr);
      colorView_ = VK_NULL_HANDLE;
    }
    if (frameView_ != VK_NULL_HANDLE) {
      rt_.vkDestroyImageView(device_, frameView_, nullptr);
      frameView_ = VK_NULL_HANDLE;
    }
    if (frameImage_ != VK_NULL_HANDLE) {
      rt_.vkDestroyImage(device_, frameImage_, nullptr);
      frameImage_ = VK_NULL_HANDLE;
    }
    if (frameMem_ != VK_NULL_HANDLE) {
      rt_.vkFreeMemory(device_, frameMem_, nullptr);
      frameMem_ = VK_NULL_HANDLE;
    }
    if (stageBuf_ != VK_NULL_HANDLE) {
      rt_.vkDestroyBuffer(device_, stageBuf_, nullptr);
      stageBuf_ = VK_NULL_HANDLE;
    }
    if (stageMem_ != VK_NULL_HANDLE) {
      if (stageMap_ != nullptr) rt_.vkUnmapMemory(device_, stageMem_);
      rt_.vkFreeMemory(device_, stageMem_, nullptr);
      stageMem_ = VK_NULL_HANDLE;
      stageMap_ = nullptr;
    }
    if (colorImage_ != VK_NULL_HANDLE) {
      rt_.vkDestroyImage(device_, colorImage_, nullptr);
      colorImage_ = VK_NULL_HANDLE;
    }
    if (colorMem_ != VK_NULL_HANDLE) {
      rt_.vkFreeMemory(device_, colorMem_, nullptr);
      colorMem_ = VK_NULL_HANDLE;
    }
    if (readBuf_ != VK_NULL_HANDLE) {
      rt_.vkDestroyBuffer(device_, readBuf_, nullptr);
      readBuf_ = VK_NULL_HANDLE;
    }
    if (readMem_ != VK_NULL_HANDLE) {
      if (readMap_ != nullptr) rt_.vkUnmapMemory(device_, readMem_);
      rt_.vkFreeMemory(device_, readMem_, nullptr);
      readMem_ = VK_NULL_HANDLE;
      readMap_ = nullptr;
    }
    if (pipe_ != VK_NULL_HANDLE) {
      rt_.vkDestroyPipeline(device_, pipe_, nullptr);
      pipe_ = VK_NULL_HANDLE;
    }
  }
  if (!EnsureRenderPass(format)) return false;
  const size_t bgraBytes = static_cast<size_t>(width) * height * 4;
  const size_t colorBytes = format == VK_FORMAT_R16G16B16A16_SFLOAT
                                ? bgraBytes * 2 : bgraBytes;
  if (!AllocImage(width, height, format,
                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                  &colorImage_, &colorMem_)) {
    FL_LOG("[g5-draw] color image FAILED");
    return false;
  }
  if (!AllocImage(width, height, VK_FORMAT_B8G8R8A8_UNORM,
                  VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT,
                  &frameImage_, &frameMem_)) {
    return false;
  }
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = frameImage_;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = VK_FORMAT_B8G8R8A8_UNORM;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (rt_.vkCreateImageView(device_, &vi, nullptr, &frameView_) !=
      VK_SUCCESS) {
    return false;
  }
  if (!AllocBuffer(bgraBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, &stageBuf_,
                   &stageMem_, &stageMap_)) {
    return false;
  }
  if (!AllocBuffer(colorBytes,
                   VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                   &readBuf_, &readMem_, &readMap_,
                   VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) {
    return false;
  }
  stageBytes_ = bgraBytes;
  VkImageViewCreateInfo cvi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  cvi.image = colorImage_;
  cvi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  cvi.format = format;
  cvi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (rt_.vkCreateImageView(device_, &cvi, nullptr, &colorView_) !=
      VK_SUCCESS) {
    return false;
  }
  // The view must outlive fb_ (a framebuffer's attachments stay valid
  // for as long as it is used - E112).
  VkFramebufferCreateInfo fbi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
  fbi.renderPass = pass_;
  fbi.attachmentCount = 1;
  fbi.pAttachments = &colorView_;
  fbi.width = width;
  fbi.height = height;
  fbi.layers = 1;
  if (rt_.vkCreateFramebuffer(device_, &fbi, nullptr, &fb_) !=
      VK_SUCCESS) {
    return false;
  }
  objWidth_ = width;
  objHeight_ = height;
  return true;
}

}  // namespace fl::gpu
