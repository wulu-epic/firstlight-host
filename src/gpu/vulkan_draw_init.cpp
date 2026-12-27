#include "gpu/vulkan_draw.h"

#include "../base/log.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace fl::gpu {

VulkanDrawRenderer::~VulkanDrawRenderer() { Shutdown(); }

bool VulkanDrawRenderer::Init() {
  if (!rt_.Load()) {
    FL_LOG("[g5-draw] runtime not loadable");
    return false;
  }
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_1;
  // The WSI extension entry points only resolve for instances that
  // enable them (the loader test's law) - the renderer creates no
  // surface, but InitInstanceLevel must still resolve the table.
  const char* iexts[] = {"VK_KHR_surface", "VK_KHR_win32_surface"};
  VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ci.pApplicationInfo = &app;
  ci.enabledExtensionCount = 2;
  ci.ppEnabledExtensionNames = iexts;
  // [g5-validate] E115 probe: run the live draw path under the
  // Khronos validation layer so silent recording/submit errors name
  // themselves (FL_G5_VALIDATE=1; revert with investigation 8's
  // instrument batch).
  const char* kValLayer = "VK_LAYER_KHRONOS_validation";
  {
    char b[4] = {};
    if (GetEnvironmentVariableA("FL_G5_VALIDATE", b, 4) > 0) {
      static const char* layers[] = {kValLayer};
      ci.enabledLayerCount = 1;
      ci.ppEnabledLayerNames = layers;
      FL_LOG("[g5-validate] validation layer requested");
    }
  }
  const VkResult ciRc = rt_.vkCreateInstance(&ci, nullptr, &instance_);
  if (ciRc != VK_SUCCESS) {
    FL_LOG("[g5-draw] vkCreateInstance rc=%d", static_cast<int>(ciRc));
    Shutdown();
    return false;
  }
  if (!rt_.InitInstanceLevel(instance_)) {
    FL_LOG("[g5-draw] InitInstanceLevel failed");
    Shutdown();
    return false;
  }
  uint32_t n = 0;
  if (rt_.vkEnumeratePhysicalDevices(instance_, &n, nullptr) != VK_SUCCESS ||
      n == 0) {
    FL_LOG("[g5-draw] no physical devices");
    Shutdown();
    return false;
  }
  static VkPhysicalDevice devs[8];
  n = n < 8 ? n : 8;
  rt_.vkEnumeratePhysicalDevices(instance_, &n, devs);
  phys_ = devs[0];  // the first device: the renderer needs no surface
  VkPhysicalDeviceProperties props{};
  rt_.vkGetPhysicalDeviceProperties(phys_, &props);
  std::snprintf(deviceName_, sizeof(deviceName_), "%s", props.deviceName);
  float prio = 1.0f;
  VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  q.queueFamilyIndex = 0;
  q.queueCount = 1;
  q.pQueuePriorities = &prio;
  // The device table includes the swapchain-scoped entries (the G2
  // law: they only resolve when the device enables the extension) -
  // the renderer never presents, but the table must resolve whole.
  const char* dexts[] = {"VK_KHR_swapchain"};
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &q;
  dci.enabledExtensionCount = 1;
  dci.ppEnabledExtensionNames = dexts;
  const VkResult devRc =
      rt_.vkCreateDevice(phys_, &dci, nullptr, &device_);
  const bool devLevel = devRc == VK_SUCCESS && rt_.InitDeviceLevel(device_);
  if (devRc != VK_SUCCESS || !devLevel) {
    FL_LOG("[g5-draw] device init failed rc=%d level=%d",
           static_cast<int>(devRc), devLevel ? 1 : 0);
    Shutdown();
    return false;
  }
  rt_.vkGetDeviceQueue(device_, 0, 0, &queue_);
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pci.queueFamilyIndex = 0;
  if (rt_.vkCreateCommandPool(device_, &pci, nullptr, &pool_) !=
      VK_SUCCESS) {
    FL_LOG("[g5-draw] command pool failed");
    Shutdown();
    return false;
  }
  VkCommandBufferAllocateInfo ai{
      VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = pool_;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1;
  if (rt_.vkAllocateCommandBuffers(device_, &ai, &cmd_) != VK_SUCCESS) {
    FL_LOG("[g5-draw] command buffer failed");
    Shutdown();
    return false;
  }
  // The stage-independent pipeline scaffolding.
  VkDescriptorSetLayoutBinding binds[16] = {};
  binds[0].binding = 0;  // the PS sampled image
  binds[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  binds[0].descriptorCount = 1;
  binds[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  binds[1].binding = 1;  // the PS sampler
  binds[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  binds[1].descriptorCount = 1;
  binds[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  binds[2].binding = 2;  // the VS uniform texel buffer
  binds[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
  binds[2].descriptorCount = 1;
  binds[2].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
  binds[3] = {kScalarBufferBinding, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
              1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  // The chain resources (investigation 11): binding 3 = the guest
  // descriptor/constant memory the chain PS's SMRD loads read;
  // binding 4 = the second plane image (the NV12 UV plane).
  binds[4] = {3, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
              VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  binds[5] = {4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
              VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  // The upstream producer's extra epoch image bindings and its second
  // scalar buffer (G12-124/126/128: two group0 descriptor epochs, one
  // group3 epoch, s8 + s12 scalar bases).
  binds[6] = {6, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
              VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  binds[7] = {7, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
              VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  binds[8] = {8, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
              VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  // #11: a second sampler plus two additional scalar texel buffers.
  binds[9] = {9, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  binds[10] = {10, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  binds[11] = {11, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  // The LDR display copy (G12-348): two more table image slots and a
  // second table-sampler slot.
  binds[12] = {12, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
               VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  binds[13] = {13, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
               VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  binds[14] = {14, VK_DESCRIPTOR_TYPE_SAMPLER, 1,
               VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  // The display writer's VS scalar texel (G12-348): the V# at the
  // VS ud words 4..5, dereferenced by the VS's S_BUFFER site.
  binds[15] = {16, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1,
               VK_SHADER_STAGE_VERTEX_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo dli{
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dli.bindingCount = 16;
  dli.pBindings = binds;
  if (rt_.vkCreateDescriptorSetLayout(device_, &dli, nullptr, &dsl_) !=
      VK_SUCCESS) {
    FL_LOG("[g5-draw] set layout failed");
    Shutdown();
    return false;
  }
  VkPushConstantRange pc{};
  pc.stageFlags =
      VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  pc.offset = 0;
  pc.size = 16 * sizeof(float);
  VkPipelineLayoutCreateInfo pli{
      VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pli.setLayoutCount = 1;
  pli.pSetLayouts = &dsl_;
  pli.pushConstantRangeCount = 1;
  pli.pPushConstantRanges = &pc;
  if (rt_.vkCreatePipelineLayout(device_, &pli, nullptr, &playout_) !=
      VK_SUCCESS) {
    FL_LOG("[g5-draw] pipeline layout failed");
    Shutdown();
    return false;
  }
  VkSamplerCreateInfo ski{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  ski.magFilter = VK_FILTER_LINEAR;
  ski.minFilter = VK_FILTER_LINEAR;
  if (rt_.vkCreateSampler(device_, &ski, nullptr, &sampler_) != VK_SUCCESS) {
    FL_LOG("[g5-draw] sampler failed");
    Shutdown();
    return false;
  }
  VkDescriptorPoolSize sizes[3] = {};
  sizes[0].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  sizes[0].descriptorCount = 4 * kDsetRing;
  sizes[1].type = VK_DESCRIPTOR_TYPE_SAMPLER;
  sizes[1].descriptorCount = 2 * kDsetRing;
  sizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
  sizes[2].descriptorCount = 6 * kDsetRing;
  VkDescriptorPoolCreateInfo dpi{
      VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpi.poolSizeCount = 3;
  dpi.pPoolSizes = sizes;
  dpi.maxSets = kDsetRing;
  if (rt_.vkCreateDescriptorPool(device_, &dpi, nullptr, &dpool_) !=
      VK_SUCCESS) {
    FL_LOG("[g5-draw] descriptor pool failed");
    Shutdown();
    return false;
  }
  VkDescriptorSetLayout dslRing[kDsetRing];
  for (int i = 0; i < kDsetRing; ++i) dslRing[i] = dsl_;
  VkDescriptorSetAllocateInfo dai{
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dai.descriptorPool = dpool_;
  dai.descriptorSetCount = kDsetRing;
  dai.pSetLayouts = dslRing;
  if (rt_.vkAllocateDescriptorSets(device_, &dai, dsets_) != VK_SUCCESS) {
    FL_LOG("[g5-draw] descriptor set failed");
    Shutdown();
    return false;
  }
  dset_ = dsets_[0];
  // The worker: every Vulkan call runs there (the guest-context
  // thread must not drive the driver - see the class comment).
  workerRun_ = true;
  jobDone_ = true;
  worker_ = std::thread([this] { WorkerLoop(); });
  FL_LOG("[g5-draw] ALIVE device=%s", deviceName_);
  return true;
}

void VulkanDrawRenderer::Shutdown() {
  if (device_ == VK_NULL_HANDLE) return;
  if (worker_.joinable()) {
    {
      std::lock_guard<std::mutex> lock(jobM_);
      workerRun_ = false;
    }
    jobCv_.notify_all();
    worker_.join();
  }
  rt_.vkDeviceWaitIdle(device_);
  // The chain framebuffers reference pass_ and their own views: they
  // die before the render pass and the device.
  DestroyChainTargets();
  if (quadCoverageQuery_ != VK_NULL_HANDLE) {
    rt_.vkDestroyQueryPool(device_, quadCoverageQuery_, nullptr);
    quadCoverageQuery_ = VK_NULL_HANDLE;
  }
  quadCoverageSamples_ = 0;
  // G12-451: pipe_ mirrors a pipeCache_ entry; destroy the whole cache
  // once (no separate pipe_ destroy - that would double-free the entry).
  for (auto& kv : pipeCache_) {
    if (kv.second != VK_NULL_HANDLE)
      rt_.vkDestroyPipeline(device_, kv.second, nullptr);
  }
  pipeCache_.clear();
  pipe_ = VK_NULL_HANDLE;
  // G12-451: pooled object sets and per-format render passes.
  for (auto& s : objPool_) DestroyObjSet(s);
  objPool_.clear();
  for (auto& kv : passCache_) {
    if (kv.second.pass != VK_NULL_HANDLE)
      rt_.vkDestroyRenderPass(device_, kv.second.pass, nullptr);
    if (kv.second.load != VK_NULL_HANDLE)
      rt_.vkDestroyRenderPass(device_, kv.second.load, nullptr);
  }
  passCache_.clear();
  pass_ = VK_NULL_HANDLE;
  loadPass_ = VK_NULL_HANDLE;
  if (playout_ != VK_NULL_HANDLE)
    rt_.vkDestroyPipelineLayout(device_, playout_, nullptr);
  // Destroying the pool releases its descriptor set.
  if (dpool_ != VK_NULL_HANDLE)
    rt_.vkDestroyDescriptorPool(device_, dpool_, nullptr);
  if (dsl_ != VK_NULL_HANDLE)
    rt_.vkDestroyDescriptorSetLayout(device_, dsl_, nullptr);
  if (scalarView_ != VK_NULL_HANDLE)
    rt_.vkDestroyBufferView(device_, scalarView_, nullptr);
  if (scalarBuf_ != VK_NULL_HANDLE)
    rt_.vkDestroyBuffer(device_, scalarBuf_, nullptr);
  if (scalarMem_ != VK_NULL_HANDLE) {
    if (scalarMap_ != nullptr) rt_.vkUnmapMemory(device_, scalarMem_);
    rt_.vkFreeMemory(device_, scalarMem_, nullptr);
  }
  if (vbufView_ != VK_NULL_HANDLE)
    rt_.vkDestroyBufferView(device_, vbufView_, nullptr);
  for (VkBufferView& v : vbufViews_) {
    if (v != VK_NULL_HANDLE) rt_.vkDestroyBufferView(device_, v, nullptr);
    v = VK_NULL_HANDLE;
  }
  if (vbufStageBuf_ != VK_NULL_HANDLE)
    rt_.vkDestroyBuffer(device_, vbufStageBuf_, nullptr);
  if (vbufStageMem_ != VK_NULL_HANDLE) {
    if (vbufStageMap_ != nullptr) rt_.vkUnmapMemory(device_, vbufStageMem_);
    rt_.vkFreeMemory(device_, vbufStageMem_, nullptr);
  }
  vbufStageBuf_ = VK_NULL_HANDLE;
  vbufStageMem_ = VK_NULL_HANDLE;
  vbufStageMap_ = nullptr;
  if (vbuf_ != VK_NULL_HANDLE) rt_.vkDestroyBuffer(device_, vbuf_, nullptr);
  if (vbufMem_ != VK_NULL_HANDLE) rt_.vkFreeMemory(device_, vbufMem_, nullptr);
  if (vsMod_ != VK_NULL_HANDLE)
    rt_.vkDestroyShaderModule(device_, vsMod_, nullptr);
  if (psMod_ != VK_NULL_HANDLE)
    rt_.vkDestroyShaderModule(device_, psMod_, nullptr);
  if (glyphBorderSampler_ != VK_NULL_HANDLE)
    rt_.vkDestroySampler(device_, glyphBorderSampler_, nullptr);
  if (sampler_ != VK_NULL_HANDLE)
    rt_.vkDestroySampler(device_, sampler_, nullptr);
  if (frameView_ != VK_NULL_HANDLE)
    rt_.vkDestroyImageView(device_, frameView_, nullptr);
  if (frameImage_ != VK_NULL_HANDLE)
    rt_.vkDestroyImage(device_, frameImage_, nullptr);
  if (frameMem_ != VK_NULL_HANDLE) rt_.vkFreeMemory(device_, frameMem_, nullptr);
  if (stageBuf_ != VK_NULL_HANDLE)
    rt_.vkDestroyBuffer(device_, stageBuf_, nullptr);
  if (stageMem_ != VK_NULL_HANDLE) {
    if (stageMap_ != nullptr) rt_.vkUnmapMemory(device_, stageMem_);
    rt_.vkFreeMemory(device_, stageMem_, nullptr);
  }
  if (readBuf_ != VK_NULL_HANDLE)
    rt_.vkDestroyBuffer(device_, readBuf_, nullptr);
  if (readMem_ != VK_NULL_HANDLE) {
    if (readMap_ != nullptr) rt_.vkUnmapMemory(device_, readMem_);
    rt_.vkFreeMemory(device_, readMem_, nullptr);
  }
  if (pool_ != VK_NULL_HANDLE) rt_.vkDestroyCommandPool(device_, pool_, nullptr);
  if (device_ != VK_NULL_HANDLE) rt_.vkDestroyDevice(device_, nullptr);
  if (instance_ != VK_NULL_HANDLE) rt_.vkDestroyInstance(instance_, nullptr);
  device_ = VK_NULL_HANDLE;
}

}  // namespace fl::gpu
