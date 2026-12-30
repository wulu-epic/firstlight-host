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

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "gpu/chain_route.h"
#include "gpu/compute_dispatch.h"
#include "gpu/draw_executor.h"
#include "gpu/draw_topology.h"
#include "gpu/title_scene_material.h"
#include "gpu/vulkan_loader.h"

namespace fl::gpu {

// Shared by the draw and chain command recorders (ps[8] | vs[8]).
constexpr size_t kPushBytes = 16 * sizeof(float);
inline void Barrier(VulkanRt& rt, VkCommandBuffer cmd, VkImage image,
                    VkImageLayout src, VkImageLayout dst, uint32_t srcAccess,
                    uint32_t dstAccess, uint32_t srcStage,
                    uint32_t dstStage) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout = src;
  b.newLayout = dst;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.srcAccessMask = srcAccess;
  b.dstAccessMask = dstAccess;
  b.image = image;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  rt.vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0,
                          nullptr, 1, &b);
}

// Select an allowed type with all required bits, preferring one that
// also has all the preferred bits. UINT32_MAX means no usable type.
uint32_t FindDrawMemoryType(const VkPhysicalDeviceMemoryProperties& memory,
                            uint32_t typeBits, VkMemoryPropertyFlags required,
                            VkMemoryPropertyFlags preferred = 0);

class VulkanDrawRenderer {
 public:
  ~VulkanDrawRenderer();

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
  static uint32_t ScalarProbePixelBytes(const DrawPlan& plan);
  bool ProbeScalarDraw(const DrawPlan& plan, void* outBgra);
  bool ProbeSampledDraw(const DrawPlan& plan, const void* inputBgra,
                        void* outBgra);

  // The pipeline-compile canary: the live process runs the full
  // compile chain in a disposable child (this same binary with
  // --g5canary) before ever compiling in-process. Returns false
  // (dormant) when the child could not build the pipeline - the
  // driver's compiler faults on this host's injected-hook setup and
  // the fault would kill the live process (see vulkan_draw_canary.cpp).
  bool PipelineCanaryOk();
  // Whether a chain target exists for the page (the pass-to-pass
  // input decision at submit time; no GPU work).
  bool HasChainTarget(uint64_t page) const;
  // Title-chain rendering (G7, probe-gated by the caller): one
  // fullscreen pass into an offscreen image keyed by the plan's MRT
  // page. The route (chain_route.h) names the pass's own resource
  // surface; |route.uvAddr| is resolved by the caller (it reads the
  // guest's ud12 block).
  enum class ChainPassResult { kRendered, kUnsupportedShader, kDeferredInputs, kFailed };
  ChainPassResult TryRenderChainPass(const DrawPlan& plan, const ChainRoute& route,
                                    UiQuadDraw quad = {});
  bool RenderChainPass(const DrawPlan& plan, const ChainRoute& route, UiQuadDraw quad = {});
  // G12-207: the movie quad joins the chain - the decoded I420
  // surface converts to BGRA on the caller's side and uploads into a
  // chain target keyed by the surface's page, so the composite that
  // samples it renders the movie through the normal chain route
  // (and the display writeback carries it).
  bool ChainUploadTarget(uint64_t page, int w, int h, const void* pixels,
                         size_t bytes, VkFormat format = VK_FORMAT_B8G8R8A8_UNORM);
  bool PublishSceneTargets(std::span<const uint64_t> previous,
                           std::span<const uint64_t> rendered);
  // The BGRA readback of a chain target (the flip-copy source).
  bool ChainReadback(uint64_t targetPage, void* outBgra, size_t bytes,
                     uint32_t w = 1920, uint32_t h = 1080, bool rawR32 = false);
  // Submits any open chain batch (no-op when closed). The frame's pass
  // list calls this once at its end so no batch outlives a flip.
  void FlushChainBatchAsync();
  // The canary child's entry (flboot --g5canary). Returns 0 only
  // when the whole chain through vkCreateGraphicsPipelines worked.
  static int CanaryMain();
 private:
  bool PostJob();

  bool dormant() const { return dormant_; }


  static constexpr uint32_t kScalarBufferBinding = 5;

  // The object/pipeline allocation half lives in vulkan_draw_res.cpp.
  bool EnsureObjects(int width, int height, VkFormat format);
  bool EnsureRenderPass(VkFormat format);
  bool EnsureLoadRenderPass();
  // G12-451: pooled per-(w,h,format) render-target sets + per-format
  // render passes (the engine alternates target formats per draw).
  struct MainObjSet {
    int width = 0, height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkFramebuffer fb = VK_NULL_HANDLE;
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
  };
  void DestroyObjSet(MainObjSet& s);
  bool CreateColorRenderPass(VkFormat format, bool preserve, VkRenderPass* out);
  enum class InputKind { Movie, Scalar, Sampled, Chain, ChainRead,
                         ChainUpload, ChainFlush, ScenePublish };
  bool BuildPipeline(uint64_t vsAddr, uint64_t psAddr, InputKind kind,
                     uint32_t vsRsrc1 = 0, uint32_t psRsrc1 = 0);
  bool UpdateScalarBuffer(const DrawPlan& plan);
  // view=nullptr binds frameView_ (the movie/chain upload image); a
  // chain target's view passes here for GPU-side pass-to-pass input.
  bool UpdateDescriptors(VkImageView view = VK_NULL_HANDLE);
  bool EnsureVbuf(const DrawPlan& plan, bool allowSynthetic);
  bool UploadVertexTexels(const void* source, size_t bytes, bool trace);
  bool EnsureVbufRing(size_t bytes);
  void DestroyVertexBuffers();
  // Chain-quad variant (G12-498): stage the texels into this pass's
  // ring region; the copy is recorded into the pass's own command
  // buffer by RecordVbufRegionCopy. Returns the per-pass view.
  bool StageVertexTexels(const void* source, size_t bytes, bool trace);
  void RecordVbufRegionCopy();
  uint32_t FindMem(uint32_t typeBits, VkMemoryPropertyFlags required,
                   VkMemoryPropertyFlags preferred = 0) const;
  bool AllocImage(uint32_t w, uint32_t h, VkFormat format, uint32_t usage, VkImage* img,
                  VkDeviceMemory* mem, VkImageCreateFlags flags = 0, uint32_t mipLevels = 1,
                  uint32_t depth = 1, VkImageType imageType = VK_IMAGE_TYPE_2D);
  bool AllocBuffer(size_t bytes, uint32_t usage, VkBuffer* buf,
                   VkDeviceMemory* mem, void** map,
                   VkMemoryPropertyFlags preferred = 0);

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
  VkImageView colorView_ = VK_NULL_HANDLE;  // fb_'s attachment (E112)
  VkBuffer readBuf_ = VK_NULL_HANDLE;
  VkDeviceMemory readMem_ = VK_NULL_HANDLE;
  void* readMap_ = nullptr;
  size_t readBytes_ = 0;

  VkBuffer vbuf_ = VK_NULL_HANDLE;
  size_t vbufCapacity_ = 0;
  VkQueryPool quadCoverageQuery_ = VK_NULL_HANDLE;
  unsigned quadCoverageSamples_ = 0;
  VkDeviceMemory vbufMem_ = VK_NULL_HANDLE;
  VkBufferView vbufView_ = VK_NULL_HANDLE;  // Borrowed by descriptor writes.
  VkBufferView singleVbufView_ = VK_NULL_HANDLE;
  // G12-498 vbuf region ring: batched chain passes re-upload their
  // vertex texels every pass, so each pass gets its own region (and
  // buffer view) inside one device buffer + one persistent staging
  // buffer. The copy is recorded into the pass's own command buffer -
  // no per-pass alloc/submit/wait cycle.
  static constexpr int kVbufRing = 16;
  VkBuffer vbufStageBuf_ = VK_NULL_HANDLE;
  VkDeviceMemory vbufStageMem_ = VK_NULL_HANDLE;
  uint8_t* vbufStageMap_ = nullptr;
  size_t vbufRegionBytes_ = 0;
  int vbufRegionCursor_ = 0;
  int vbufBatchStartRegion_ = -1;
  VkBufferView vbufViews_[kVbufRing] = {};
  size_t vbufPendingOffset_ = 0;
  size_t vbufPendingBytes_ = 0;

  VkBuffer scalarBuf_ = VK_NULL_HANDLE;
  VkDeviceMemory scalarMem_ = VK_NULL_HANDLE;
  VkBufferView scalarView_ = VK_NULL_HANDLE;
  void* scalarMap_ = nullptr;

  VkSampler sampler_ = VK_NULL_HANDLE;
  VkSampler glyphBorderSampler_ = VK_NULL_HANDLE;
  VkRenderPass pass_ = VK_NULL_HANDLE;
  VkRenderPass loadPass_ = VK_NULL_HANDLE;
  VkFormat passFormat_ = VK_FORMAT_UNDEFINED;
  VkFramebuffer fb_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout dsl_ = VK_NULL_HANDLE;
  VkDescriptorPool dpool_ = VK_NULL_HANDLE;
  // Descriptor-set ring: a batched chain pass updates descriptors while
  // earlier passes of the same command buffer are only recorded, so
  // each pass binds its OWN set (shared-set updates would corrupt the
  // recorded passes' bindings - G12-498). Index 0 is the non-chain
  // (movie/probe) slot; chain passes rotate 1..kDsetRing-1.
  static constexpr int kDsetRing = 16;
  VkDescriptorSet dsets_[kDsetRing] = {};
  int dsetCursor_ = 0;
  // The set the current pass reads/writes (dsets_[dsetCursor_]).
  VkDescriptorSet dset_ = VK_NULL_HANDLE;
  VkPipelineLayout playout_ = VK_NULL_HANDLE;
  VkPipeline pipe_ = VK_NULL_HANDLE;
  static inline VkPipeline canary_pipe_scratch = VK_NULL_HANDLE;
  VkShaderModule vsMod_ = VK_NULL_HANDLE;
  VkShaderModule psMod_ = VK_NULL_HANDLE;
  DrawPipelineIdentity pipeKey_{};
  // G12-451: the single-slot cache (pipe_/pipeKey_) thrashed whenever two
  // draw states alternated (observed: the same vs/ps pair rebuilt 2,106x
  // per boot, each rebuild blocking the main thread in PostJob's CV wait
  // behind vkDeviceWaitIdle + full re-translation). Multi-slot cache;
  // pipe_ stays "the currently bound" handle and always mirrors an entry.
  struct PipeKeyHash {
    size_t operator()(const DrawPipelineIdentity& k) const noexcept {
      uint64_t h = 0x9E3779B97F4A7C15ull;
      const auto mix = [&h](uint64_t v) {
        h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
      };
      mix(k.vsAddr);
      mix(k.psAddr);
      mix(k.kind);
      mix(static_cast<uint64_t>(k.topology));
      mix(k.colorExportTarget);
      mix(k.blendControl);
      mix(k.shaderVariant);
      mix(k.passFormat);
      mix(k.colorWriteMask);
      mix(k.rasterFacing);
      return static_cast<size_t>(h);
    }
  };
  std::unordered_map<DrawPipelineIdentity, VkPipeline, PipeKeyHash>
      pipeCache_;
  // G12-451: per-format render passes and per-(w,h,format) object sets.
  struct PassSet {
    VkRenderPass pass = VK_NULL_HANDLE;
    VkRenderPass load = VK_NULL_HANDLE;
  };
  std::unordered_map<uint32_t, PassSet> passCache_;
  std::vector<MainObjSet> objPool_;
  int frameW_ = 0;
  int frameH_ = 0;

  char deviceName_[256] = {};
  bool synthStripLogged_ = false;
  int objWidth_ = 0;
  int objHeight_ = 0;

  // All Vulkan calls run on a dedicated host worker thread: the
  // submit stub executes in guest context, and the driver's shader
  // compiler crashed inside nvoglv64 when driven from it (the same
  // class as the ADR-016 thread-pointer guards). The submit thread
  // posts a job and waits for the completion.
  struct Job {
    DrawPlan plan;
    UiQuadDraw quad;
    uint64_t vsAddr = 0;
    uint64_t psAddr = 0;
    InputKind kind = InputKind::Movie;
    const void* pixels = nullptr;
    int width = 0;
    int height = 0;
    void* outBgra = nullptr;
    // Chain jobs (G7): the pass's routed resource surface; the
    // render/read target page.
    ChainRoute route{};
    uint64_t chainTargetPage = 0;
    size_t outBytes = 0;
    bool rawR32 = false;
    std::array<uint64_t, 3> previousScenePages{};
    std::array<uint64_t, 3> renderedScenePages{};
    size_t scenePageCount = 0;
    VkFormat uploadFormat = VK_FORMAT_B8G8R8A8_UNORM;
    bool unsupportedShader = false;
    bool deferredInputs = false;
    const char* failureStage = nullptr;  // diagnostic-only chain failure tag
    bool ok = false;
  };
  void WorkerLoop();
  bool SubmitDraw(const DrawPlan& plan, uint64_t vsAddr, uint64_t psAddr,
                  InputKind kind, const void* pixels, int width, int height,
                  void* outBgra);
  bool RenderPlanOnGpu(const DrawPlan& plan, uint64_t vsAddr,
                       uint64_t psAddr, InputKind kind, const void* pixels,
                       int width, int height, void* outBgra);
  // The chain-target pool (mrt page -> offscreen image). |layout|
  // tracks the image's current layout: TRANSFER_SRC after its render
  // (the pass finalLayout), SHADER_READ_ONLY while sampled as a
  // pass-to-pass input - ReadChainOnGpu barriers back.
  struct ChainTarget {
    uint64_t page = 0;
    int w = 0;
    int h = 0;
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageView swapView = VK_NULL_HANDLE;
    VkImageView monoView = VK_NULL_HANDLE;
    VkImageView srgbView = VK_NULL_HANDLE;
    VkFramebuffer fb = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkFormat format = VK_FORMAT_UNDEFINED;
    bool valid = false;
  };
  ChainTarget* EnsureChainTarget(uint64_t page, int w, int h, VkFormat format);
  bool EnsureUiTileScalars();
  bool EnsureUiFinalInputs(ChainTarget* source, ChainTarget* output,
                           std::array<ChainTarget*, 4>& live);
  ChainTarget* FindChainTarget(uint64_t page);
  const ChainTarget* FindChainTarget(uint64_t page) const;
  void DestroyChainTargets();
  // The chain input planes + the descriptor/constant buffer.
  // inputView != null binds it as the PS image (binding 0) instead of
  // the Y plane view (pass-to-pass / BC-texture sampling).
  bool EnsureChainInputs(const ChainRoute& route, VkImageView inputView);
  bool EnsureSceneLayout();
  bool EnsureSceneInputs(const SceneMaterial& material, const ChainTarget& output);
  void RecordSceneInputs();
  bool PublishSceneTargetsOnGpu();
  void CopySceneTarget(ChainTarget& source, ChainTarget& destination);
  void DestroySceneInputs();
  struct SceneTexture {
    GnmImageDescriptor descriptor{};
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    std::vector<VkBufferImageCopy> upload;
    bool valid = false;
  };
  struct SceneBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkBufferView view = VK_NULL_HANDLE;
    void* mapped = nullptr;
  };
  bool UpdateSceneScalar(SceneBuffer& slot, const SceneScalarSource& source);
  bool EnsureSceneTexture(SceneTexture& slot, const GnmImageDescriptor& image, size_t& stageOffset);
  void DestroySceneTexture(SceneTexture& slot);
  SceneTexture sceneTextures_[2][kSceneImageBindings];
  SceneBuffer sceneScalars_[kSceneScalarBindings];
  SceneBuffer sceneVertexScalar_;
  std::array<ChainTarget*, kSceneImageBindings> sceneLive_{};
  ChainTarget* sceneDepth_ = nullptr;
  std::array<VkSampler, kSceneSamplerBindings> sceneSamplers_{};
  std::array<std::array<uint32_t, 4>, kSceneSamplerBindings> sceneSamplerWords_{};
  VkDescriptorSetLayout sceneDsl_ = VK_NULL_HANDLE;
  VkDescriptorPool scenePool_ = VK_NULL_HANDLE;
  VkDescriptorSet sceneSet_ = VK_NULL_HANDLE;
  VkPipelineLayout sceneLayout_ = VK_NULL_HANDLE;
  bool BindChainDescriptorTable(std::span<const uint32_t> descriptors);
  bool EnsureTransparentBorderSampler();
  // The UI frame consumes more than 32 distinct pages once the display
  // writer's second attachment and its downstream targets are admitted;
  // G12-592: post-cap (kMaxPasses 2048) the difficulty frame exceeds 48
  // distinct pages (pool-full on the alternate HDR page 3017d9c00).
  static constexpr int kChainTargets = 160;
  ChainTarget chain_[kChainTargets];
  int chainCount_ = 0;
  VkImage chainYImage_ = VK_NULL_HANDLE;
  VkDeviceMemory chainYMem_ = VK_NULL_HANDLE;
  VkImageView chainYView_ = VK_NULL_HANDLE;
  VkImage chainUvImage_ = VK_NULL_HANDLE;
  VkDeviceMemory chainUvMem_ = VK_NULL_HANDLE;
  VkImageView chainUvView_ = VK_NULL_HANDLE;
  VkBufferView chainSView_ = VK_NULL_HANDLE;
  // The atlas draw's sampled BC texture (vulkan_draw_chain_atlas.cpp;
  // one cached host image, recreated when the draw's T# changes).
  bool EnsureChainTex(const ChainRoute& route, bool* outUpload,
                      uint64_t* outAddr, uint32_t* outW, uint32_t* outH,
                      size_t* outBytes);
  void DestroyChainTex();
  bool EnsureUploadStage(size_t bytes);
  size_t stageBytes() const { return stageBytes_; }
  VkImage chainTexImage_ = VK_NULL_HANDLE;
  VkDeviceMemory chainTexMem_ = VK_NULL_HANDLE;
  VkImageView chainTexView_ = VK_NULL_HANDLE;
  uint64_t chainTexAddr_ = 0;
  uint32_t chainTexW_ = 0;
  uint32_t chainTexH_ = 0;
  uint32_t chainTexFmt_ = 0;
  size_t chainTexBytes_ = 0;
  // The upstream producer's three input images + its second scalar
  // buffer and dedicated staging (vulkan_draw_chain_produce.cpp;
  // G12-124/129: two group0 descriptor epochs, one group3 epoch, s8
  // + s12 scalar bases).
  struct ProduceImage {
    uint64_t addr = 0;
    uint32_t w = 0;
    uint32_t h = 0;
    uint32_t pitch = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    uint32_t volumeDepth = 0;
    bool ok() const { return img != VK_NULL_HANDLE; }
  };
  bool EnsureProduceInputs(const DrawPlan& plan, const ChainRoute& route,
                           VkImageView* outEntryView);
  bool RecordProduceUploads(const ChainRoute& route);
  // The LDR display-chain writers (G12-331): the producer machinery
  // generalized to a fourth table slot (table+16, the root only) and
  // live-chain-target bindings (no upload when the desc's page names
  // a rendered chain target).
  bool EnsureDisplayWriterInputs(const DrawPlan& plan,
                                 const ChainRoute& route,
                                 VkImageView* outEntryView);
  bool RecordDisplayWriterUploads(const ChainRoute& route);
  bool EnsureDisplayCopyInputs(const ChainRoute& route,
                               VkImageView* outEntryView);
  bool RecordDisplayCopyUploads();
  void DestroyProduceInputs();
  ProduceImage produceEntry_;
  ProduceImage produceEpoch1_;
  ProduceImage produceGroup3_;
  ProduceImage produceT16_;   // the root's table+16 slot
  // The display-writer's live-bound chain targets, in slot order
  // (entry, t8, t0, t16) - the executor barriers these to SHADER_READ
  // before the draw (the kHdrCombine combineSecond pattern).
  ChainTarget* writerLive_[4] = {};
  VkImageView writerViews_[4] = {};
  struct Menu11Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkBufferView view = VK_NULL_HANDLE;
    void* mapped = nullptr;
  };
  ProduceImage menu11Entry_;
  ProduceImage menu11History_;
  ProduceImage uiEffectImage_;
  VkImageView uiEffectSwapView_ = VK_NULL_HANDLE;
  Menu11Buffer menu11Scalars_[3];
  Menu11Buffer writerS11_;    // the writer family's second scalar V#
  Menu11Buffer writerVsScalar_;  // the writer's VS scalar texel (the
                                 // V# at the VS ud words 4..5, b16)
  Menu11Buffer uiEffectScalar_;
  Menu11Buffer uiCompareTyped_;
  Menu11Buffer copyS10_;      // the display copy's second scalar V#
                              // (table words 48..51; words 52..55 share
                              // writerS11_ at binding 11)
  // The display copy's live-bound chain targets and owned upload
  // slots, in slot order (entry, t0, t8, t16, t24, t32) - the copy
  // alternates with the writer every flip, so it keeps its own state
  // instead of thrashing the writer's owned images.
  ChainTarget* copyLive_[6] = {};
  VkImageView copyViews_[6] = {};
  ProduceImage copyOwned_[6];
                                   // logs once per boot
  VkSampler menu11Point_ = VK_NULL_HANDLE;
  VkSampler menu11Linear_ = VK_NULL_HANDLE;
  uint64_t menu11PriorPage_ = 0;
  uint64_t menu11HostPages_[2] = {};
  size_t menu11StorageBytes_[2] = {};
  bool EnsureMenu11Inputs(const DrawPlan& plan, const ChainRoute& route);
  bool RecordMenu11Uploads();
  void DestroyMenu11Inputs();
  VkBuffer produceStage_ = VK_NULL_HANDLE;
  VkDeviceMemory produceStageMem_ = VK_NULL_HANDLE;
  void* produceStageMap_ = nullptr;
  size_t produceStageBytes_ = 0;
  VkBuffer produceS2Buf_ = VK_NULL_HANDLE;
  VkDeviceMemory produceS2Mem_ = VK_NULL_HANDLE;
  VkBufferView produceS2View_ = VK_NULL_HANDLE;
  void* produceS2Map_ = nullptr;
  bool RenderChainOnGpu();
  bool ReadChainOnGpu();
  bool UploadChainOnGpu();
  // Batched chain rendering (G12-498): chain passes record into one
  // open command buffer; the flush (end + submit + waitIdle) happens
  // at staging-read boundaries - a pass that memcpys into stageMap_
  // or a mapped scalar buffer, a readback, or the end of the frame's
  // pass list. All on the worker thread.
  bool FlushChainBatch();
  bool batchOpen_ = false;
  std::thread worker_;
  // A single Job slot serves every entry point. Serialize callers from
  // preparation through completion so another submit cannot overwrite it.
  std::mutex submitM_;
  std::mutex jobM_;
  std::condition_variable jobCv_;
  std::condition_variable doneCv_;
  Job job_{};
  bool jobPosted_ = false;
  bool jobDone_ = true;
  std::atomic<bool> workerRun_{false};
  bool dormant_ = false;
  bool canaryChecked_ = false;
  bool canaryOk_ = false;
};

// The canary child's EXECUTION cycle for the flow-capable producer
// pair (vulkan_draw_canary_menu11.cpp): the real modules against the
// live binding shape with dummy resources. True = 8 recorded frames
// all submitted and waited clean. A false verdict extends ADR-023's
// containment from compile-time to execute-time.
bool G12Menu11ExecCycle(VulkanRt& rt, VkDevice device, VkPhysicalDevice pd,
                        const std::vector<uint32_t>& vsWords,
                        const std::vector<uint32_t>& psWords);

VkFormat ProduceVkFormat(uint32_t dataFormat, uint32_t numberFormat);

}  // namespace fl::gpu
