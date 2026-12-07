// G5 slice 4: the Vulkan draw executor - the engine's own draws run
// for real. One plan (draw_executor.h) = one fullscreen-quad draw of
// the translated movie pair (G4's SPIR-V, driver-accepted) over the
// decoded I420 frame, rendered offscreen and copied into the flip
// buffer the existing ADR-017 present path uploads. Own instance/
// device (the submit thread is not the presenter's UI thread - the
// ADR-017 seam serializes only its own path).
//
// Known-differences of record (the plan's known-differences clause):
// - the MRT identity is ignored: the render lands in the flip buffer
//   (the engine's own MRT->display blit stands in);
// - the frame texture = host-converted BGRA (I420ToBgra), not the
//   engine's 420_PACK T# view;
// - a synthetic fullscreen strip stands in when the VS tbuffer
//   descriptor is absent/unparseable (logged once per process).
#pragma once

#include <cstdint>

#include "gpu/draw_executor.h"
#include "gpu/vulkan_loader.h"

namespace fl::gpu {

class VulkanDrawRenderer {
 public:
  // Builds its own instance/device/queue (no surface). Returns false
  // (with the reason logged) on any failure - the caller then skips
  // the real-draw path and the flip stays the counter executor's.
  bool Init();
  void Shutdown();
  bool alive() const { return device_ != VK_NULL_HANDLE; }

  // Renders one plan. |vsAddr|/|psAddr| = the engine's program
  // addresses (the regstate tracker's current pair at the submit).
  // |i420| = the decoded frame's Y plane (the U/V planes follow at
  // the standard I420 offsets). |outBgra| receives w*h*4 bytes (the
  // flip buffer's own memory).
  bool RenderPlan(const DrawPlan& plan, uint64_t vsAddr, uint64_t psAddr,
                  const uint8_t* i420, int width, int height,
                  void* outBgra);

 private:
  // The object/pipeline allocation half lives in vulkan_draw_res.cpp.
  bool EnsureObjects(int width, int height);
  bool BuildPipeline(uint64_t vsAddr, uint64_t psAddr);
  bool UpdateDescriptors();
  bool EnsureVbuf(const DrawPlan& plan);
  uint32_t FindMem(uint32_t typeBits, uint32_t want) const;
  bool AllocImage(uint32_t w, uint32_t h, uint32_t usage, VkImage* img,
                  VkDeviceMemory* mem);
  bool AllocBuffer(size_t bytes, uint32_t usage, VkBuffer* buf,
                   VkDeviceMemory* mem, void** map);

  VulkanRt rt_;
  VkInstance instance_ = VK_NULL_HANDLE;
  VkPhysicalDevice phys_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  VkQueue queue_ = VK_NULL_HANDLE;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  VkCommandBuffer cmd_ = nullptr;

  VkImage frameImage_ = VK_NULL_HANDLE;
  VkDeviceMemory frameMem_ = VK_NULL_HANDLE;
  VkImageView frameView_ = VK_NULL_HANDLE;
  VkBuffer stageBuf_ = VK_NULL_HANDLE;
  VkDeviceMemory stageMem_ = VK_NULL_HANDLE;
  void* stageMap_ = nullptr;
  size_t stageBytes_ = 0;

  VkImage colorImage_ = VK_NULL_HANDLE;
  VkDeviceMemory colorMem_ = VK_NULL_HANDLE;
  VkBuffer readBuf_ = VK_NULL_HANDLE;
  VkDeviceMemory readMem_ = VK_NULL_HANDLE;
  void* readMap_ = nullptr;

  VkBuffer vbuf_ = VK_NULL_HANDLE;
  VkDeviceMemory vbufMem_ = VK_NULL_HANDLE;
  VkBufferView vbufView_ = VK_NULL_HANDLE;

  VkSampler sampler_ = VK_NULL_HANDLE;
  VkRenderPass pass_ = VK_NULL_HANDLE;
  VkFramebuffer fb_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout dsl_ = VK_NULL_HANDLE;
  VkDescriptorPool dpool_ = VK_NULL_HANDLE;
  VkDescriptorSet dset_ = VK_NULL_HANDLE;
  VkPipelineLayout playout_ = VK_NULL_HANDLE;
  VkPipeline pipe_ = VK_NULL_HANDLE;
  VkShaderModule vsMod_ = VK_NULL_HANDLE;
  VkShaderModule psMod_ = VK_NULL_HANDLE;
  uint64_t pipeKey_ = 0;

  char deviceName_[256] = {};
  bool synthStripLogged_ = false;
  int objWidth_ = 0;
  int objHeight_ = 0;
};

}  // namespace fl::gpu
