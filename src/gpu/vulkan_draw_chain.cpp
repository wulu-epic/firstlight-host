// G7 title-chain rendering (investigation 11): the game's composite is
// a sequence of fullscreen passes ping-ponging between its own render
// targets (ebd700/ec5680/ecd600 in the live title state). Each pass
// samples the inputs its user data names (the routed ChainRoute) and
// writes the plan's MRT target. This file renders those passes
// offscreen and reads the result back for the flip copy. Probe-gated
// by the caller (FL_G7_CHAIN_DRAW).
#include "../base/fl_timer.h"
#include "gpu/vulkan_draw.h"
#include "gpu/readback_capacity.h"
#include "gpu/readback_format.h"
#include "gpu/ui_scalar_prepare.h"
#include "gpu/ui_texture_source.h"
#include "gpu/ui_effect_resources.h"
#include "gpu/nonzero_scan.h"
#include "gpu/ui_compute_guest.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../base/log.h"
#include "../hle/libgnm_queue.h"
#include "gpu/gnm_image_descriptor.h"

namespace fl::gpu {
namespace {
constexpr VkFormat kChainFormat = VK_FORMAT_B8G8R8A8_UNORM;
// The NV12 planes: the Y plane is 1 byte per pixel at 1920x1080; the
// interleaved UV plane is 2 bytes per pixel at 1920x540.
constexpr uint32_t kYWidth = 1920;
constexpr uint32_t kYHeight = 1080;
// The UV plane: the s_load T# at ud12 measures 960x540 (NV12:
// interleaved UV at half width; measured in g11_chain_runO).
constexpr uint32_t kUvWidth = 960;
constexpr uint32_t kUvHeight = 540;
constexpr size_t kYBytes = size_t{1920} * 1080;
constexpr size_t kUvBytes = size_t{960} * 540 * 2;
bool BloomUsesBaseMip(const DrawPlan& plan, const GnmImageDescriptor& texture) {
  const auto buffer = DecodeGnmBufferDescriptor(std::span(plan.userDataVs).first<4>());
  std::array<std::array<float, 4>, 7> vertices{};
  if (!buffer || buffer->stride != 16 || buffer->records < vertices.size() ||
      !fl::hle::ReadableRange(buffer->baseAddress, sizeof(vertices))) return false;
  std::memcpy(vertices.data(), reinterpret_cast<const void*>(buffer->baseAddress), sizeof(vertices));

  // This VS fetches position at i and UV at 4+i. With equal w the UV
  // gradients across the full-screen triangle are constant.
  const float clipW = vertices[0][3];
  if (!(clipW > 0) || vertices[1][3] != clipW || vertices[2][3] != clipW) return false;
  const float x1 = (vertices[1][0] - vertices[0][0]) * plan.color0.width / (2 * clipW);
  const float y1 = (vertices[1][1] - vertices[0][1]) * plan.color0.height / (2 * clipW);
  const float x2 = (vertices[2][0] - vertices[0][0]) * plan.color0.width / (2 * clipW);
  const float y2 = (vertices[2][1] - vertices[0][1]) * plan.color0.height / (2 * clipW);
  const float det = x1 * y2 - x2 * y1;
  if (!std::isfinite(det) || det == 0) return false;
  const float u1 = (vertices[5][0] - vertices[4][0]) * texture.width;
  const float u2 = (vertices[6][0] - vertices[4][0]) * texture.width;
  const float v1 = (vertices[5][1] - vertices[4][1]) * texture.height;
  const float v2 = (vertices[6][1] - vertices[4][1]) * texture.height;
  return std::hypot((u1 * y2 - u2 * y1) / det, (v1 * y2 - v2 * y1) / det) < 0.99f &&
         std::hypot((u2 * x1 - u1 * x2) / det, (v2 * x1 - v1 * x2) / det) < 0.99f;
}

// The SMRD loads reach dword 0x3a: bind 256 bytes of descriptor and
// constant memory.
void LogAtlasFailureOnce(const DrawPlan& plan, const ChainRoute& route,
                         const char* stage, int targetCount, int targetLimit,
                         size_t stagingCapacity) {
  static std::atomic_flag reported = ATOMIC_FLAG_INIT;
  static std::atomic_flag uiReported = ATOMIC_FLAG_INIT;
  static std::atomic_flag produceReported = ATOMIC_FLAG_INIT;
  if (route.cls == ChainPassClass::kProduce) {
    if (produceReported.test_and_set(std::memory_order_relaxed)) return;
    FL_LOG("[g12-produce] pass FAILED stage=%s mrt=%llx entry=%llx "
           "scalar=%llx descptr=%llx targets=%d/%d stage-cap=%zu",
           stage, static_cast<unsigned long long>(route.targetPage),
           static_cast<unsigned long long>(route.inputPage << 8),
           static_cast<unsigned long long>(route.scalarAddr),
           static_cast<unsigned long long>(route.descPtrAddr),
           targetCount, targetLimit, stagingCapacity);
    return;
  }
  if (route.cls == ChainPassClass::kUiDraw) {
    if (uiReported.test_and_set(std::memory_order_relaxed)) return;
  } else if (route.cls != ChainPassClass::kAtlas ||
             reported.test_and_set(std::memory_order_relaxed)) {
    return;
  }
  const auto words = std::span(plan.userDataPs).first<8>();
  const auto image = DecodeGnmImageDescriptor(words);
  FL_LOG("[g7-chain] atlas failed stage=%s mrt=%llx tex=%llx "
         "dim=%ux%u pitch=%u depth=%u fmt=%u num=%u tile=%u type=%u "
         "levels=%u-%u raw=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x "
         "targets=%d/%d stage-cap=%zu",
         stage, static_cast<unsigned long long>(route.targetPage),
         static_cast<unsigned long long>(route.texAddr),
         image ? image->width : route.texWidth,
         image ? image->height : route.texHeight,
         image ? image->pitch : 0u, image ? image->depth : 0u,
         image ? image->dataFormat : route.texDataFormat,
         image ? image->numberFormat : 0u, image ? image->tileMode : 0u,
         image ? image->type : 0u,
         image ? image->baseLevel : 0u, image ? image->lastLevel : 0u,
         words[0], words[1], words[2], words[3],
         words[4], words[5], words[6], words[7],
         targetCount, targetLimit, stagingCapacity);
}
}  // namespace

bool VulkanDrawRenderer::RenderChainPass(const DrawPlan& plan,
                                         const ChainRoute& route, UiQuadDraw quad) {
  return TryRenderChainPass(plan, route, std::move(quad)) == ChainPassResult::kRendered;
}

VulkanDrawRenderer::ChainPassResult VulkanDrawRenderer::TryRenderChainPass(
    const DrawPlan& plan, const ChainRoute& route, UiQuadDraw quad) {
  if (!alive()) {
    LogAtlasFailureOnce(plan, route, "renderer not alive", chainCount_,
                        kChainTargets, stageBytes());
    return ChainPassResult::kFailed;
  }
  if (dormant()) {
    LogAtlasFailureOnce(plan, route, "renderer dormant", chainCount_,
                        kChainTargets, stageBytes());
    return ChainPassResult::kFailed;
  }
  std::lock_guard<std::mutex> submitLock(submitM_);
  {
    std::unique_lock<std::mutex> lk(jobM_);
    job_ = Job{};
    job_.plan = plan;
    job_.quad = std::move(quad);
    job_.vsAddr = plan.vsProgramAddress;
    job_.psAddr = plan.psProgramAddress;
    job_.kind = InputKind::Chain;
    job_.width = plan.color0.width;
    job_.height = plan.color0.height;
    const bool useRouteTarget = route.cls == ChainPassClass::kDepthGeometry ||
        (job_.quad.sceneMaterial && (job_.quad.sceneMaterial->fullscreen ||
                                    route.cls == ChainPassClass::kSceneComposite ||
                                    route.cls == ChainPassClass::kSceneGeometry));
    job_.chainTargetPage = IsTitleHalfResWriter(plan) ? kTitleHalfResHostPage :
        (useRouteTarget && route.targetPage) ? route.targetPage : plan.mrtBasePage;
    job_.route = route;
  }
  if (PostJob()) return ChainPassResult::kRendered;
  if (job_.deferredInputs) return ChainPassResult::kDeferredInputs;
  return job_.unsupportedShader ? ChainPassResult::kUnsupportedShader : ChainPassResult::kFailed;
}

void VulkanDrawRenderer::FlushChainBatchAsync() {
  if (!alive() || dormant() || !batchOpen_) return;
  std::lock_guard<std::mutex> submitLock(submitM_);
  {
    std::unique_lock<std::mutex> lk(jobM_);
    job_ = Job{};
    job_.kind = InputKind::ChainFlush;
  }
  PostJob();
}

bool VulkanDrawRenderer::ChainReadback(uint64_t targetPage, void* outBgra,
                                       size_t bytes, uint32_t w,
                                       uint32_t h, bool rawR32) {
  if (!alive() || dormant() || outBgra == nullptr) return false;
  std::lock_guard<std::mutex> submitLock(submitM_);
  {
    std::unique_lock<std::mutex> lk(jobM_);
    job_ = Job{};
    job_.kind = InputKind::ChainRead;
    job_.chainTargetPage = targetPage == kTitleHalfResGuestPage && w == 960 && h == 540
        ? kTitleHalfResHostPage : targetPage;
    job_.width = w;
    job_.height = h;
    job_.outBgra = outBgra;
    job_.outBytes = bytes;
    job_.rawR32 = rawR32;
  }
  return PostJob();
}

bool VulkanDrawRenderer::ChainUploadTarget(uint64_t page, int w, int h,
                                           const void* pixels, size_t bytes, VkFormat format) {
  if (!alive() || dormant() || pixels == nullptr || w <= 0 || h <= 0 ||
      (format != VK_FORMAT_B8G8R8A8_UNORM && format != VK_FORMAT_R16G16B16A16_SFLOAT) ||
      static_cast<uint64_t>(w) * h * ReadbackPixelBytes(format, false) != bytes) return false;
  std::lock_guard<std::mutex> submitLock(submitM_);
  {
    std::unique_lock<std::mutex> lk(jobM_);
    job_ = Job{};
    job_.kind = InputKind::ChainUpload;
    job_.chainTargetPage = page;
    job_.width = w;
    job_.height = h;
    job_.pixels = pixels;
    job_.uploadFormat = format;
  }
  return PostJob();
}

bool VulkanDrawRenderer::PostJob() {
  fl::diag::ScopedPhase jobTimer(fl::diag::kPhasePostJob);
  fl::diag::Count(fl::diag::kCountJobTotal);
  if (job_.kind == InputKind::Chain) fl::diag::Count(fl::diag::kCountJobChain);
  if (job_.kind == InputKind::ChainUpload) fl::diag::Count(fl::diag::kCountJobUpload);
  if (job_.kind == InputKind::ChainRead) fl::diag::Count(fl::diag::kCountJobRead);
  {
    std::unique_lock<std::mutex> lk(jobM_);
    jobPosted_ = true;
    jobDone_ = false;
  }
  jobCv_.notify_all();
  {
    std::unique_lock<std::mutex> lk(jobM_);
    doneCv_.wait(lk, [&] { return jobDone_; });
    jobPosted_ = false;
    return job_.ok;
  }
}

// Value-carrying failures (skill 7.4): every Vulkan-call failure
// carries its VkResult so the G12-186 class (a queue wait that
// failed without naming the result) is one trip, not two.
// File-scope: MSVC C2587 forbids a local variable as a default argument.
namespace {
constexpr VkResult kNoVkResult = VK_RESULT_MAX_ENUM;
}  // namespace

bool VulkanDrawRenderer::RenderChainOnGpu() {
  fl::diag::ScopedPhase recordTimer(fl::diag::kPhaseChainRecord);
  const int w = job_.width;
  const int h = job_.height;
  const auto& route = job_.route;
  const bool scene = job_.quad.sceneMaterial != nullptr;
  job_.failureStage = nullptr;
  // G12-498 batched chain rendering: the pass records into the open
  // command buffer and the submit happens at the next staging/read
  // boundary (or the frame's end flush) - the per-pass reset+begin+
  // submit+waitIdle round trip was ~2.3 ms x ~50 passes per flip.
  // A pass that memcpys into stageMap_ (or another buffer a pending
  // recorded copy reads) flushes BEFORE its host-side writes.
  const bool uploadHeavy =
      route.cls == ChainPassClass::kMenuProducer ||
      route.cls == ChainPassClass::kProduce ||
      route.cls == ChainPassClass::kDisplayWriter ||
      (route.cls == ChainPassClass::kUiDraw && job_.psAddr == kTitleLinearDepthPs) ||
      route.cls == ChainPassClass::kLdrCopy;
  if (scene && (!FlushChainBatch() || !EnsureSceneLayout())) return false;
  if (uploadHeavy) FlushChainBatch();
  dsetCursor_ = (dsetCursor_ + 1) % kDsetRing;
  dset_ = dsets_[dsetCursor_];
  // Value-carrying failures (skill 7.4): every Vulkan-call failure
  // carries its VkResult so the G12-186 class (a queue wait that
  // failed without naming the result) is one trip, not two.
  const auto fail = [&](const char* stage,
                        VkResult rc = kNoVkResult) {
    if (job_.failureStage == nullptr) job_.failureStage = stage;
    if (IsTitleHdrBloom(job_.plan)) {
      static bool logged = false;
      if (!logged) {
        logged = true;
        FL_LOG("[title-bloom] failure stage=%s vkrc=%d", job_.failureStage, static_cast<int>(rc));
      }
    }
    if (route.cls == ChainPassClass::kMenuProducer) {
      static bool logged = false;
      if (!logged) {
        logged = true;
        if (rc == kNoVkResult) {
          FL_LOG("[g12-menu11] failure stage=%s", job_.failureStage);
        } else {
          FL_LOG("[g12-menu11] failure stage=%s vkrc=%d (%s)",
                 job_.failureStage, static_cast<int>(rc),
                 VkResultString(rc));
        }
      }
    }
    if (route.cls == ChainPassClass::kHdrCombine || route.cls == ChainPassClass::kHdrFilter) {
      static bool combineLogged = false, filterLogged = false;
      bool& logged = route.cls == ChainPassClass::kHdrCombine ? combineLogged : filterLogged;
      if (!logged) {
        logged = true;
        FL_LOG("[g12-hdr-pass] cls=%u failure stage=%s vkrc=%d (%s)",
               static_cast<unsigned>(route.cls), job_.failureStage,
               static_cast<int>(rc), rc == kNoVkResult ? "not a Vulkan result" : VkResultString(rc));
      }
    }
    if (route.cls == ChainPassClass::kDisplayWriter) {
      static bool writerLogged = false;
      if (!writerLogged) {
        writerLogged = true;
        if (rc == kNoVkResult) {
          FL_LOG("[g12-writer-pass] failure stage=%s", job_.failureStage);
        } else {
          FL_LOG("[g12-writer-pass] failure stage=%s vkrc=%d (%s)",
                 job_.failureStage, static_cast<int>(rc),
                 VkResultString(rc));
        }
      }
    }
    {
      // Once-per-class failure-stage visibility (G12-346): the
      // dispatcher's break-on-failure turns any silent stage into a
      // permanent chain stall - the stage must reach the log.
      static bool perClass[16] = {};
      const unsigned c = static_cast<unsigned>(route.cls);
      if (c < 16 && !perClass[c]) {
        perClass[c] = true;
        if (rc == kNoVkResult) {
          FL_LOG("[g12-chain-fail] cls=%u ps=%llx stage=%s", c,
                 static_cast<unsigned long long>(job_.psAddr),
                 job_.failureStage);
        } else {
          FL_LOG("[g12-chain-fail] cls=%u ps=%llx stage=%s vkrc=%d (%s)",
                 c, static_cast<unsigned long long>(job_.psAddr),
                 job_.failureStage, static_cast<int>(rc),
                 VkResultString(rc));
        }
      }
    }
    LogAtlasFailureOnce(job_.plan, route, job_.failureStage, chainCount_,
                        kChainTargets, stageBytes());
    if (batchOpen_) FlushChainBatch();
    return false;
  };
  // EnsureObjects provides stageBuf_/readBuf_ (and the movie objects
  // at the same geometry - the shared upload buffer is the point).
  // The target-format law (G12-344): the pass's own MRT0 descriptor
  // (color0.info) names the page's true format. The engine's fill and
  // combine passes agree per page, but the class defaults disagreed
  // (the fill's B8G8R8A8 vs the root's 16_16_16_16 float for
  // 17c9d00) - the second EnsureChainTarget on the page returned null
  // (a format conflict reads as a creation failure) and every flip's
  // chain loop died at that pass, starving the display writer. The
  // pass's own pair wins whenever it maps; the class defaults are the
  // fallback for descriptors the mapping doesn't cover.
  const auto ownFormat =
      ProduceVkFormat((job_.plan.color0.info >> 2) & 31,
                      (job_.plan.color0.info >> 8) & 7);
  const VkFormat targetFormat =
      ownFormat != VK_FORMAT_UNDEFINED
          ? ownFormat
      : route.cls == ChainPassClass::kHdrComposite ||
              route.cls == ChainPassClass::kProduce ||
              route.cls == ChainPassClass::kMenuProducer ||
              route.cls == ChainPassClass::kAtlasHdr ||
              route.cls == ChainPassClass::kHdrCombine ||
              route.cls == ChainPassClass::kHdrFilter
          ? VK_FORMAT_R16G16B16A16_SFLOAT : kChainFormat;
  {
    fl::diag::ScopedPhase ensureTimer(fl::diag::kPhaseChainEnsure);
    if (!EnsureObjects(w, h, targetFormat)) return fail("ensure render objects");
  }
  // ADR-023: the first pipeline compile runs in the canary child; a
  // failed verdict keeps the chain dormant (the flip stays the
  // counter executor's).
  if (!PipelineCanaryOk()) return fail("pipeline canary");
  {
    fl::diag::ScopedPhase pipeTimer(fl::diag::kPhaseChainPipe);
    if (!BuildPipeline(job_.vsAddr, job_.psAddr, InputKind::Chain,
                       job_.plan.vsRsrc1, job_.plan.psRsrc1)) {
      return fail("build pipeline");
    }
  }
  const bool quad = route.cls == ChainPassClass::kUiQuad;
  const bool prepared = !job_.quad.texels.empty();
  if (prepared) {
    // G12-498: stage into this pass's ring region; the copy is
    // recorded into the pass's own command buffer below - no separate
    // alloc/submit/wait cycle per quad pass.
    if (!StageVertexTexels(job_.quad.texels.data(),
                           job_.quad.texels.size() * sizeof(job_.quad.texels[0]),
                           true)) {
      return fail("vertex buffer");
    }
  } else if (!EnsureVbuf(job_.plan, false)) {
    return fail("vertex buffer");
  }
  ChainTarget* target = nullptr;
  {
    fl::diag::ScopedPhase ensureTimer(fl::diag::kPhaseChainEnsure);
    target = EnsureChainTarget(job_.chainTargetPage, w, h, targetFormat);
    if (target == nullptr) {
      return fail(chainCount_ >= kChainTargets ? "chain target pool full"
                                               : "chain target creation");
    }
    if (scene && !EnsureSceneInputs(*job_.quad.sceneMaterial, *target))
      return fail("scene material inputs");
  }
  const bool hdrBlend = route.cls == ChainPassClass::kUiDraw && IsTitleHdrBlend(job_.plan);
  const bool hdrBloom = route.cls == ChainPassClass::kUiDraw && IsTitleHdrBloom(job_.plan);
  auto* scenePrevious = scene && (job_.quad.sceneMaterial->fullscreen || route.cls == ChainPassClass::kSceneComposite)
      ? FindChainTarget(route.inputPage) : nullptr;
  if (scenePrevious && (!scenePrevious->valid || scenePrevious == target || scenePrevious->w != w ||
                        scenePrevious->h != h || scenePrevious->format != targetFormat))
    return fail("scene feedback target");
  const bool preserveColor = scenePrevious || (target->valid && (route.loadPreviousColor || hdrBlend || hdrBloom ||
      ((route.cls == ChainPassClass::kUiDraw || prepared) &&
       targetFormat == VK_FORMAT_B8G8R8A8_UNORM && (job_.plan.blendControl & (1u << 30)))));
  if (scene) {
    FL_LOG("[scene-render] out=%llx in=%llx w=%d h=%d fmt=%d valid=%d layout=%d prev=%llx prevValid=%d preserve=%d",
           static_cast<unsigned long long>(job_.chainTargetPage),
           static_cast<unsigned long long>(route.inputPage), w, h,
           static_cast<int>(targetFormat), target->valid ? 1 : 0,
           static_cast<int>(target->layout),
           static_cast<unsigned long long>(scenePrevious ? scenePrevious->page : 0),
           scenePrevious && scenePrevious->valid ? 1 : 0, preserveColor ? 1 : 0);
  }
  if (preserveColor && !EnsureLoadRenderPass()) return fail("ui blend render pass");
  // The PS image input (binding 0): the pass-to-pass input target's
  // view, the atlas BC texture's view, or the Y plane (default).
  VkImageView inputView = VK_NULL_HANDLE;
  bool sampleBarrier = false;
  bool uiTextureUpload = false;
  bool additionalTextureUpload = false;
  bool uiZeroR32 = false;
  bool uiEffectClear = false;
  VkImage sampleImage = VK_NULL_HANDLE;
  ChainTarget* combineSecond = nullptr;
  ChainTarget* combineThird = nullptr;
  ChainTarget* mipTail = nullptr;
  std::array<ChainTarget*, 4> uiFinalLive{};
  const bool uiFinal = route.cls == ChainPassClass::kUiDraw && job_.psAddr == kTitleUiFinalPs;
  const bool uiMip = route.cls == ChainPassClass::kUiDraw && job_.psAddr == 0x16daac500ull;
  if (route.cls == ChainPassClass::kProduce) {
    // The producer's three epoch images + two scalar buffers (its
    // entry view rides EnsureChainInputs's inputView slot; the s8
    // V# is route.scalarAddr).
    VkImageView entryView = VK_NULL_HANDLE;
    if (!EnsureProduceInputs(job_.plan, route, &entryView)) {
      return fail(job_.failureStage != nullptr ? job_.failureStage
                                               : "producer inputs");
    }
    inputView = entryView;
  } else if (route.cls == ChainPassClass::kDisplayWriter || quad) {
    // The display-writer family: up to four image slots (live chain
    // targets or owned uploads), the 256-byte table texel, the
    // second scalar V#, and the loaded-sampler binding.
    VkImageView entryView = VK_NULL_HANDLE;
    if (!EnsureDisplayWriterInputs(job_.plan, route, &entryView)) {
      return fail(job_.failureStage != nullptr ? job_.failureStage
                                               : "writer inputs");
    }
    inputView = entryView;
  } else if (route.cls == ChainPassClass::kLdrCopy) {
    // The display copy (G12-348): six image slots (the ud entry +
    // five table images), the table texel, and two scalar V#s.
    VkImageView entryView = VK_NULL_HANDLE;
    if (!EnsureDisplayCopyInputs(route, &entryView)) {
      return fail(job_.failureStage != nullptr ? job_.failureStage
                                               : "copy inputs");
    }
    inputView = entryView;
  } else if (route.cls == ChainPassClass::kComposite ||
      route.cls == ChainPassClass::kHdrComposite || route.cls == ChainPassClass::kAtlasHdr ||
      route.cls == ChainPassClass::kHdrCombine || route.cls == ChainPassClass::kHdrFilter ||
      route.cls == ChainPassClass::kUiDraw) {
    auto* in = FindChainTarget(route.inputPage);
    const bool hdrInput = route.cls == ChainPassClass::kHdrComposite ||
                          route.cls == ChainPassClass::kAtlasHdr ||
                          route.cls == ChainPassClass::kHdrCombine ||
                          route.cls == ChainPassClass::kHdrFilter;
    const auto uiVs = route.cls == ChainPassClass::kUiDraw
        ? GuestShader(job_.vsAddr) : std::span<const uint32_t>{};
    if (route.cls == ChainPassClass::kUiDraw &&
        (uiVs.empty() || fl::shaders::UsesScalarBufferLoads(uiVs))) {
      // The UI VS scalar texel uses binding 16, shared with the writer.
      // UI can run before any writer, so create and bind it on demand.
      const uint64_t uiVsAddr =
          static_cast<uint64_t>(job_.plan.userDataVs[4]) |
          (static_cast<uint64_t>(job_.plan.userDataVs[5] & 0xFFu) << 32);
      const bool uiVsReadable = uiVsAddr >= 0x1000000ull &&
                                fl::hle::ReadableRange(uiVsAddr, 256);
      const bool prepared = PrepareUiScalar(uiVsReadable, [&] {
        if (writerVsScalar_.buffer == VK_NULL_HANDLE) {
          if (!AllocBuffer(256, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                           &writerVsScalar_.buffer, &writerVsScalar_.memory,
                           &writerVsScalar_.mapped)) {
            if (writerVsScalar_.buffer != VK_NULL_HANDLE)
              rt_.vkDestroyBuffer(device_, writerVsScalar_.buffer, nullptr);
            if (writerVsScalar_.memory != VK_NULL_HANDLE) {
              if (writerVsScalar_.mapped != nullptr)
                rt_.vkUnmapMemory(device_, writerVsScalar_.memory);
              rt_.vkFreeMemory(device_, writerVsScalar_.memory, nullptr);
            }
            writerVsScalar_ = {};
            return false;
          }
        }
        if (writerVsScalar_.mapped == nullptr) return false;
        if (writerVsScalar_.view == VK_NULL_HANDLE) {
          VkBufferViewCreateInfo view{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
          view.buffer = writerVsScalar_.buffer;
          view.format = VK_FORMAT_R32_UINT;
          view.range = 256;
          if (rt_.vkCreateBufferView(device_, &view, nullptr,
                                     &writerVsScalar_.view) != VK_SUCCESS)
            return false;
        }
        return true;
      }, [&] {
        std::memcpy(writerVsScalar_.mapped,
                    reinterpret_cast<const void*>(uiVsAddr), 256);
      }, [&] {
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = dset_;
        write.dstBinding = 16;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
        write.descriptorCount = 1;
        write.pTexelBufferView = &writerVsScalar_.view;
        rt_.vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
      });
      if (!prepared) {
        // G12-349u: log the offending V# words (bounded) - the UI
        // VS's ud layout may differ from the writer's s4 law.
        static unsigned uiVsRangeLogged = 0;
        if (uiVsRangeLogged++ < 8) {
          FL_LOG("[g12-uidraw-range] vs45=%08x,%08x addr=%llx buffer=%d mapped=%d view=%d readable=%d",
                 job_.plan.userDataVs[4], job_.plan.userDataVs[5],
                 static_cast<unsigned long long>(uiVsAddr),
                 writerVsScalar_.buffer != VK_NULL_HANDLE, writerVsScalar_.mapped != nullptr,
                 writerVsScalar_.view != VK_NULL_HANDLE, uiVsReadable);
        }
        return fail("ui vs scalar range");
      }
    }
    if (route.cls == ChainPassClass::kUiDraw &&
        (in == nullptr || !in->valid)) {
      if (uiMip) return fail("ui mip entry target missing");
      if (uiFinal || hdrBloom || job_.psAddr == 0x16dab6300ull) {
        job_.deferredInputs = true;
        return fail("ui composite input target missing");
      }
      // Guest texture fallback when no live chain target exists.
      bool upload = false;
      uint64_t texAddr = 0;
      uint32_t texW = 0, texH = 0;
      size_t texBytes = 0;
      const auto descriptor = DecodeGnmImageDescriptor(
          std::span(job_.plan.userDataPs).first<8>());
      const size_t tiledBytes = descriptor ? UiTiledR32Bytes(
          descriptor->dataFormat, descriptor->numberFormat,
          descriptor->tileMode, descriptor->width, descriptor->height,
          descriptor->pitch) : 0;
      if (tiledBytes != 0) {
        if (!fl::hle::ReadableRange(route.texAddr, tiledBytes))
          return fail("ui tiled texture guest range");
        size_t first = 0;
        if (FirstNonZero(reinterpret_cast<const void*>(route.texAddr),
                         tiledBytes, &first)) {
          static bool logged = false;
          if (!logged) {
            logged = true;
            FL_LOG("[g12-ui-texture] tiled R32 nonzero addr=%llx bytes=%zu first=%zu",
                   static_cast<unsigned long long>(route.texAddr), tiledBytes, first);
          }
          return fail("ui tiled R32 input nonzero");
        }
        uiZeroR32 = true;
      }
      if (!EnsureChainTex(route, &upload, &texAddr, &texW, &texH,
                          &texBytes)) {
        return fail("ui texture setup");
      }
      inputView = chainTexView_;
      if (upload && !uiZeroR32 && !fl::hle::ReadableRange(texAddr, texBytes)) {
        return fail("ui texture guest range");
      }
      if (upload && !uiZeroR32) {
        std::memcpy(stageMap_, reinterpret_cast<const void*>(texAddr),
                    texBytes);
      }
      sampleBarrier = upload;
      uiTextureUpload = upload;
      sampleImage = chainTexImage_;
    } else {
    const VkFormat expectedHdrFormat =
        route.cls == ChainPassClass::kAtlasHdr && route.texDataFormat == 2
            ? VK_FORMAT_R16_SFLOAT : VK_FORMAT_R16G16B16A16_SFLOAT;
    if (in == nullptr || !in->valid || (hdrInput && in->format != expectedHdrFormat))
      return fail("composite input target missing or incompatible");
    if (hdrInput &&
        (in->w != static_cast<int>(route.texWidth) ||
         in->h != static_cast<int>(route.texHeight)))
      return fail("composite input extent mismatch");
    inputView = in->view;
    const bool uiGather = route.cls == ChainPassClass::kUiDraw && job_.psAddr == 0x16dab6300ull;
    if ((hdrInput && route.texSwapRedBlue) || uiMip || uiGather) {
      if (uiMip || uiGather) {
        const auto desc = DecodeGnmImageDescriptor(std::span(job_.plan.userDataPs).first<8>());
        if (!desc || in->format != VK_FORMAT_R16G16B16A16_SFLOAT ||
            in->w != static_cast<int>(desc->width) || in->h != static_cast<int>(desc->height) ||
            desc->destinationSelect != std::array<uint32_t, 4>{6, 5, 4, 7})
          return fail("ui HDR entry descriptor");
      }
      if (in->swapView == VK_NULL_HANDLE) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = in->img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = in->format;
        vi.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                         VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (rt_.vkCreateImageView(device_, &vi, nullptr, &in->swapView) != VK_SUCCESS)
          return fail("composite input swizzle view");
      }
      inputView = in->swapView;
    }
    sampleBarrier = in->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    sampleImage = in->img;
    }
  } else if (route.cls == ChainPassClass::kAtlas) {
    bool upload = false;
    uint64_t texAddr = 0;
    uint32_t texW = 0, texH = 0;
    size_t texBytes = 0;
    if (!EnsureChainTex(route, &upload, &texAddr, &texW, &texH,
                        &texBytes)) {
      return fail("atlas texture setup");
    }
    inputView = chainTexView_;
    const auto& linear = job_.quad.linearTexture;
    if (upload && linear.empty() && !fl::hle::ReadableRange(texAddr, texBytes)) {
      return fail("atlas texture guest range");
    }
    if (upload && !linear.empty() && texBytes != linear.size()) return fail("atlas linear texture size");
    if (upload) {
      std::memcpy(stageMap_, linear.empty() ? reinterpret_cast<const void*>(texAddr) : linear.data(),
                  texBytes);
    }
    sampleBarrier = upload;
    sampleImage = chainTexImage_;
  }
  ChainRoute inputRoute = route;
  const bool halfResWriter = route.cls == ChainPassClass::kUiDraw && IsTitleHalfResWriter(job_.plan);
  const bool hdrMaterial = halfResWriter || hdrBlend || hdrBloom;
  std::array<uint32_t, 16> materialTable{};
  VkImageView materialTexture = VK_NULL_HANDLE;
  if (hdrMaterial) {
    const auto& ud = job_.plan.userDataPs;
    const uint64_t tableAddr = ud[12] | (uint64_t{ud[13]} << 32);
    if (!fl::hle::ReadableRange(tableAddr, sizeof(materialTable))) return fail("HDR table range");
    std::memcpy(materialTable.data(), reinterpret_cast<const void*>(tableAddr), sizeof(materialTable));
    auto texture = DecodeGnmImageDescriptor(std::span(materialTable).first<8>());
    const auto scalar = DecodeGnmBufferDescriptor(std::span(materialTable).subspan<12, 4>());
    const size_t scalarBytes = (hdrBloom ? 8 : hdrBlend ? 3 : 25) * sizeof(uint32_t);
    const uint32_t samplerMode = hdrBlend ? 0x05000000 : 0x06500000;
    if (!texture && std::ranges::all_of(std::span(materialTable).first<8>(), [](uint32_t word) {
        return word == 0;
    })) {
      // G12-543: the half-res writer binds its texture INLINE in ud0..7
      // when the table's texture slot is still zero. Substituting the
      // inline descriptor un-sticks the deferred pass (the game only
      // populates the table's sampler + scalar words for this draw).
      if (!fl::gpu::InlineMaterialTexture(ud, std::span(materialTable).first<8>())) {
        job_.deferredInputs = true;
        return fail("HDR material texture pending");
      }
      texture = DecodeGnmImageDescriptor(std::span(materialTable).first<8>());
    }
    if (!texture || !scalar || scalar->ByteSize() < scalarBytes ||
        materialTable[8] != 0x892 || materialTable[9] != 0xfff000 ||
        materialTable[10] != samplerMode || materialTable[11] != 0 ||
        texture->type != 9 || texture->depth != 1 || texture->baseLevel ||
        (!hdrBloom && texture->lastLevel) ||
        (texture->baseAddress >> 8) == job_.chainTargetPage)
      return fail("HDR material descriptors");
    inputRoute.scalarAddr = scalar->baseAddress;
    inputRoute.scalarBytes = scalarBytes;
    combineSecond = hdrBloom ? nullptr : FindChainTarget(texture->baseAddress >> 8);
    const auto materialFormat = hdrBlend ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R32_SFLOAT;
    const auto secondaryFormatDecoded = ProduceVkFormat(texture->dataFormat, texture->numberFormat);
    // G12-543: the half-res writer's secondary (1855900, RG16F) is a
    // chain-target surface the produce path rendered - its content never
    // lives in guest memory, so the R32 fallback below would fail it.
    // The target's own view format is authoritative for this path.
    if (combineSecond && combineSecond->valid &&
        (halfResWriter || combineSecond->format == secondaryFormatDecoded) &&
        combineSecond->w == static_cast<int>(texture->width) &&
        combineSecond->h == static_cast<int>(texture->height)) {
      materialTexture = combineSecond->view;
      if (hdrBlend && texture->destinationSelect == std::array<uint32_t, 4>{6, 5, 4, 7}) {
        if (combineSecond->swapView == VK_NULL_HANDLE) {
          VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
          view.image = combineSecond->img;
          view.viewType = VK_IMAGE_VIEW_TYPE_2D;
          view.format = materialFormat;
          view.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                             VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
          view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
          if (rt_.vkCreateImageView(device_, &view, nullptr, &combineSecond->swapView) != VK_SUCCESS)
            return fail("HDR blend material view");
        }
        materialTexture = combineSecond->swapView;
      }
    } else if (hdrBloom) {
      if (texture->dataFormat != 40 || texture->numberFormat != 0 || texture->tileMode != 13 ||
          texture->width != 1024 || texture->height != 1024 || texture->pitch != texture->width ||
          texture->destinationSelect != std::array<uint32_t, 4>{4, 5, 6, 1} ||
          ud[8] != 0x8b6 || ud[9] != 0xfff000 || ud[10] != 0x06500000 || ud[11] != 0 ||
          !BloomUsesBaseMip(job_.plan, *texture)) {
        job_.deferredInputs = true;
        return fail("HDR bloom material descriptor");
      }
      ChainRoute secondary = route;
      secondary.texAddr = texture->baseAddress;
      secondary.texWidth = texture->width;
      secondary.texHeight = texture->height;
      secondary.texDataFormat = texture->dataFormat;
      uint64_t address = 0;
      uint32_t width = 0, height = 0;
      size_t bytes = 0;
      constexpr size_t bc6Bytes = 1024 * 1024;
      if (!fl::hle::ReadableRange(texture->baseAddress, bc6Bytes) ||
          !EnsureChainTex(secondary, &additionalTextureUpload, &address, &width, &height, &bytes) ||
          bytes != bc6Bytes) {
        job_.deferredInputs = true;
        return fail("HDR bloom texture unavailable");
      }
      if (additionalTextureUpload) {
        const auto* tiled = reinterpret_cast<const uint8_t*>(address);
        const auto linear = DetileBcAtlas({tiled, bytes}, width, height, 16);
        if (linear.size() != bytes) return fail("HDR bloom texture layout");
        std::memcpy(stageMap_, linear.data(), bytes);
      }
      materialTexture = chainTexView_;
    } else {
      if (hdrBlend) {
        job_.deferredInputs = !combineSecond || !combineSecond->valid;
        return fail("HDR blend material target unavailable");
      }
      combineSecond = nullptr;
      const size_t paddedBytes = UiTiledR32PaddedBytes(texture->dataFormat, texture->numberFormat,
          texture->tileMode, texture->width, texture->height, texture->pitch);
      size_t first = 0;
      if (!paddedBytes || !fl::hle::ReadableRange(texture->baseAddress, paddedBytes) ||
          FirstNonZero(reinterpret_cast<const void*>(texture->baseAddress), paddedBytes, &first))
        return fail("half-res secondary image missing or nonzero");
      ChainRoute secondary = route;
      secondary.texAddr = texture->baseAddress;
      secondary.texWidth = texture->width;
      secondary.texHeight = texture->height;
      secondary.texDataFormat = texture->dataFormat;
      secondary.texNumberFormat = texture->numberFormat;
      secondary.texTileMode = texture->tileMode;
      uint64_t address = 0;
      uint32_t width = 0, height = 0;
      size_t bytes = 0;
      if (!EnsureChainTex(secondary, &additionalTextureUpload, &address, &width, &height, &bytes))
        return fail("half-res secondary image allocation");
      uiZeroR32 = true;
      materialTexture = chainTexView_;
    }
  }
  if (!EnsureChainInputs(inputRoute, inputView)) {
    return fail("chain input binding");
  }
  if (hdrMaterial) {
    if (!BindChainDescriptorTable(materialTable)) return fail("HDR table binding");
    if (menu11Linear_ == VK_NULL_HANDLE) {
      VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
      sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
      sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
      sampler.maxLod = 15.99609375f;
      if (rt_.vkCreateSampler(device_, &sampler, nullptr, &menu11Linear_) != VK_SUCCESS)
        return fail("half-res sampler allocation");
    }
    if (hdrBlend && menu11Point_ == VK_NULL_HANDLE) {
      VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
      sampler.magFilter = sampler.minFilter = VK_FILTER_NEAREST;
      sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
      sampler.maxLod = 15.99609375f;
      if (rt_.vkCreateSampler(device_, &sampler, nullptr, &menu11Point_) != VK_SUCCESS)
        return fail("HDR blend point sampler");
    }
    VkDescriptorImageInfo image{};
    image.imageView = materialTexture;
    image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo sampler{};
    sampler.sampler = hdrBlend ? menu11Point_ : menu11Linear_;
    VkDescriptorImageInfo inlineSampler{};
    if (hdrBloom && !EnsureTransparentBorderSampler()) return fail("HDR bloom border sampler");
    inlineSampler.sampler = hdrBloom ? glyphBorderSampler_ : menu11Linear_;
    const VkWriteDescriptorSet writes[] = {
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset_, 4, 0, 1,
       VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &image},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset_, 9, 0, 1,
       VK_DESCRIPTOR_TYPE_SAMPLER, &sampler},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, dset_, 1, 0, 1,
       VK_DESCRIPTOR_TYPE_SAMPLER, &inlineSampler},
    };
    rt_.vkUpdateDescriptorSets(device_, (hdrBlend || hdrBloom) ? 3 : 2, writes, 0, nullptr);
  }
  if (route.cls == ChainPassClass::kUiDraw && job_.psAddr == 0x16da90200ull &&
      !EnsureUiTileScalars()) return fail(job_.failureStage);
  if (uiFinal && !EnsureUiFinalInputs(FindChainTarget(route.inputPage), target, uiFinalLive))
    return fail(job_.failureStage);
  if (uiMip) {
    const auto& ud = job_.plan.userDataPs;
    if (ud[8] != 0x892 || ud[9] != 0xfff000 || ud[10] != 0x06500000 || ud[11] != 0 ||
        menu11Linear_ == VK_NULL_HANDLE)
      return fail("ui mip sampler unavailable or incompatible");
    const uint64_t table = ud[12] | (uint64_t{ud[13]} << 32);
    uint32_t words[32]{};
    if (!fl::hle::ReadableRange(table, sizeof(words))) return fail("ui mip table range");
    std::memcpy(words, reinterpret_cast<const void*>(table), sizeof(words));
    const auto resources = DecodeUiMipTable(words);
    if (!resources || !fl::hle::ReadableRange(resources->scalar.baseAddress, 128) ||
        !produceS2Map_ || produceS2View_ == VK_NULL_HANDLE ||
        !uiEffectScalar_.mapped || uiEffectScalar_.view == VK_NULL_HANDLE)
      return fail("ui mip scalar resources");
    std::memcpy(produceS2Map_, words, sizeof(words));
    std::memcpy(uiEffectScalar_.mapped,
                reinterpret_cast<const void*>(resources->scalar.baseAddress), 128);

    VkDescriptorImageInfo images[3]{};
    ChainTarget** targets[] = {&combineSecond, &combineThird, &mipTail};
    for (unsigned i = 0; i < 3; ++i) {
      const auto& desc = resources->images[i];
      auto* in = FindChainTarget(desc.baseAddress >> 8);
      if (!in || !in->valid || in == target || in->format != VK_FORMAT_R16G16B16A16_SFLOAT ||
          in->w != static_cast<int>(desc.width) || in->h != static_cast<int>(desc.height))
        return fail("ui mip image missing or incompatible");
      if (in->swapView == VK_NULL_HANDLE) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = in->img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = in->format;
        vi.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                         VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (rt_.vkCreateImageView(device_, &vi, nullptr, &in->swapView) != VK_SUCCESS)
          return fail("ui mip image view");
      }
      *targets[i] = in;
      images[i].imageView = in->swapView;
      images[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    VkDescriptorImageInfo sampler{};
    sampler.sampler = menu11Linear_;
    VkWriteDescriptorSet writes[6]{};
    for (auto& write : writes) {
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = dset_;
      write.descriptorCount = 1;
    }
    writes[0].dstBinding = 6;  // Table +0, s36.
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[0].pImageInfo = &images[0];
    writes[1].dstBinding = 4;  // Table +8, s16.
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[1].pImageInfo = &images[1];
    writes[2].dstBinding = 8;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[2].pTexelBufferView = &produceS2View_;
    writes[3].dstBinding = 11;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[3].pTexelBufferView = &uiEffectScalar_.view;
    writes[4].dstBinding = 1;
    writes[4].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[4].pImageInfo = &sampler;
    writes[5].dstBinding = 7;  // Table +16, s28.
    writes[5].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[5].pImageInfo = &images[2];
    rt_.vkUpdateDescriptorSets(device_, 6, writes, 0, nullptr);
  }
  if (route.cls == ChainPassClass::kUiDraw && job_.psAddr == 0x16da85100ull) {
    const auto& ud = job_.plan.userDataPs;
    if (ud[8] != 0x2892 || ud[9] != 0xfff000 || ud[10] != 0x06500000 || ud[11] != 0)
      return fail("ui zero compare sampler mismatch");
    const uint64_t tableAddr = ud[12] | (uint64_t{ud[13]} << 32);
    if (!fl::hle::ReadableRange(tableAddr, 256)) return fail("ui zero compare table range");
    const auto* table = reinterpret_cast<const uint32_t*>(tableAddr);
    const auto desc = DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(table, 8));
    const auto typed = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(table + 12, 4));
    if (!desc || desc->type != 9 || desc->depth != 1 || desc->baseLevel != 0 ||
        desc->lastLevel != 0 || table[8] != 0x892 || table[9] != 0xfff000 ||
        table[10] != 0x06500000 || table[11] != 0 || !typed ||
        typed->stride != 16 || typed->records != 11 || table[15] != 0x20077fac ||
        !fl::hle::ReadableRange(typed->baseAddress, 176))
      return fail("ui zero compare descriptors");
    const size_t bytes = UiTiledR32PaddedBytes(desc->dataFormat, desc->numberFormat,
        desc->tileMode, desc->width, desc->height, desc->pitch);
    auto* depth = FindChainTarget(desc->baseAddress >> 8);
    const bool managedDepth = depth && depth->valid;
    if (managedDepth && ((desc->baseAddress >> 8) != 0xeb2000 ||
        depth->format != VK_FORMAT_R32_SFLOAT || depth->w != static_cast<int>(desc->width) ||
        depth->h != static_cast<int>(desc->height) || depth == target))
      return fail("ui compare managed depth mismatch");
    if (bytes == 0 ||
        (!managedDepth && !fl::hle::ReadableRange(desc->baseAddress, bytes)))
      return fail("ui zero compare image range");
    size_t first = 0;
    if (!managedDepth && FirstNonZero(reinterpret_cast<const void*>(desc->baseAddress), bytes, &first)) {
      static bool logged = false;
      if (!logged) {
        logged = true;
        FL_LOG("[g12-ui-compare] source nonzero addr=%llx first=%zu bytes=%zu",
               static_cast<unsigned long long>(desc->baseAddress), first, bytes);
      }
      return fail("ui zero compare image nonzero");
    }
    if (!produceS2Map_ || produceS2View_ == VK_NULL_HANDLE)
      return fail("ui zero compare table buffer unavailable");
    std::memcpy(produceS2Map_, table, 256);
    if (uiCompareTyped_.buffer == VK_NULL_HANDLE) {
      if (!AllocBuffer(176, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                       &uiCompareTyped_.buffer, &uiCompareTyped_.memory,
                       &uiCompareTyped_.mapped)) {
        if (uiCompareTyped_.buffer != VK_NULL_HANDLE)
          rt_.vkDestroyBuffer(device_, uiCompareTyped_.buffer, nullptr);
        if (uiCompareTyped_.memory != VK_NULL_HANDLE) {
          if (uiCompareTyped_.mapped) rt_.vkUnmapMemory(device_, uiCompareTyped_.memory);
          rt_.vkFreeMemory(device_, uiCompareTyped_.memory, nullptr);
        }
        uiCompareTyped_ = {};
        return fail("ui compare typed buffer allocation");
      }
    }
    if (uiCompareTyped_.view == VK_NULL_HANDLE) {
      VkBufferViewCreateInfo vi{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
      vi.buffer = uiCompareTyped_.buffer;
      vi.format = VK_FORMAT_R32G32B32A32_SFLOAT;
      vi.range = 176;
      if (rt_.vkCreateBufferView(device_, &vi, nullptr, &uiCompareTyped_.view) != VK_SUCCESS)
        return fail("ui compare typed buffer view");
    }
    std::memcpy(uiCompareTyped_.mapped, reinterpret_cast<const void*>(typed->baseAddress), 176);
    if (menu11Linear_ == VK_NULL_HANDLE) {
      VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
      si.magFilter = si.minFilter = VK_FILTER_LINEAR;
      si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
      si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
      si.maxLod = 15.99609375f;
      if (rt_.vkCreateSampler(device_, &si, nullptr, &menu11Linear_) != VK_SUCCESS)
        return fail("ui zero compare color sampler");
    }
    VkDescriptorImageInfo sampler{};
    sampler.sampler = menu11Linear_;
    VkDescriptorImageInfo depthImage{};
    VkWriteDescriptorSet writes[5]{};
    for (auto& write : writes) {
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = dset_;
      write.descriptorCount = 1;
    }
    writes[0].dstBinding = 8;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[0].pTexelBufferView = &produceS2View_;
    writes[1].dstBinding = 9;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[1].pImageInfo = &sampler;
    writes[2].dstBinding = 10;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[2].pTexelBufferView = &uiCompareTyped_.view;
    if (managedDepth) {
      combineSecond = depth;
      depthImage.imageView = depth->view;
      depthImage.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      writes[3].dstBinding = 4;
      writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      writes[3].pImageInfo = &depthImage;
      writes[4].dstBinding = 1;
      writes[4].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
      writes[4].pImageInfo = &sampler;
    }
    rt_.vkUpdateDescriptorSets(device_, managedDepth ? 5 : 3, writes, 0, nullptr);
    static bool logged = false;
    if (!logged) {
      logged = true;
      FL_LOG("[g12-ui-compare] source addr=%llx padded-bytes=%zu managed=%d equal sampler",
             static_cast<unsigned long long>(desc->baseAddress), bytes, managedDepth);
    }
  }
  if (route.cls == ChainPassClass::kUiDraw &&
      (job_.psAddr == 0x16daa0000ull || job_.psAddr == 0x16da8e800ull)) {
    const uint64_t tableAddr = job_.plan.userDataPs[12] |
        (uint64_t{job_.plan.userDataPs[13]} << 32);
    if (!fl::hle::ReadableRange(tableAddr, 256)) return fail("ui effect table range");
    const auto* table = reinterpret_cast<const uint32_t*>(tableAddr);
    const auto resources = DecodeUiEffectTable(std::span<const uint32_t, 16>(table, 16),
                                               job_.psAddr == 0x16daa0000ull ? 228 : 21);
    if (!resources || !fl::hle::ReadableRange(resources->scalar.baseAddress,
                                              resources->scalar.ByteSize()))
      return fail("ui effect scalar descriptor");
    const auto& desc = resources->image;
    combineSecond = FindChainTarget(desc.baseAddress >> 8);
    const VkFormat imageFormat = ProduceVkFormat(desc.dataFormat, desc.numberFormat);
    if ((combineSecond && (!combineSecond->valid ||
        combineSecond->format != imageFormat || combineSecond->w != static_cast<int>(desc.width) ||
        combineSecond->h != static_cast<int>(desc.height))) || imageFormat == VK_FORMAT_UNDEFINED ||
        (desc.baseAddress >> 8) == job_.chainTargetPage) {
      static bool logged = false;
      if (!logged) {
        logged = true;
        FL_LOG("[g12-ui-effect] second page=%llx extent=%ux%u fmt=%u/%u tile=%u "
               "target=%d valid=%d actual=%dx%d vkfmt=%d expected=%d self=%d",
               static_cast<unsigned long long>(desc.baseAddress >> 8), desc.width,
               desc.height, desc.dataFormat, desc.numberFormat, desc.tileMode,
               combineSecond != nullptr, combineSecond && combineSecond->valid,
               combineSecond ? combineSecond->w : 0, combineSecond ? combineSecond->h : 0,
               combineSecond ? static_cast<int>(combineSecond->format) : -1,
               static_cast<int>(imageFormat),
               (desc.baseAddress >> 8) == job_.chainTargetPage);
        if (desc.dataFormat == 12 && desc.numberFormat == 0 &&
            desc.pitch >= desc.width && desc.height <= 4096 && desc.pitch <= 4096) {
          const size_t bytes = static_cast<size_t>(desc.pitch) * desc.height * 8;
          const bool readable = fl::hle::ReadableRange(desc.baseAddress, bytes);
          size_t first = 0;
          const bool nonzero = readable && FirstNonZero(
              reinterpret_cast<const void*>(desc.baseAddress), bytes, &first);
          FL_LOG("[g12-ui-effect] guest source bytes=%zu readable=%d nonzero=%d first=%zu",
                 bytes, readable, nonzero, first);
        }
      }
      return fail("ui effect second image missing or incompatible");
    }
    if (combineSecond && (desc.baseAddress >> 8) == 0x17a1f00) {
      static bool logged = false;
      if (!logged) {
        logged = true;
        FL_LOG("[title-mrt1] consumer ps=%llx source=17a1f00 target=%llx",
               static_cast<unsigned long long>(job_.psAddr),
               static_cast<unsigned long long>(job_.chainTargetPage));
      }
    }
    if (!combineSecond) {
      const size_t bytes = UiEffectTiledFootprint(desc.dataFormat, desc.numberFormat,
          desc.tileMode, desc.width, desc.height, desc.pitch);
      if (bytes == 0 || !fl::hle::ReadableRange(desc.baseAddress, bytes))
        return fail("ui effect guest image range or layout");
      size_t first = 0;
      if (FirstNonZero(reinterpret_cast<const void*>(desc.baseAddress), bytes, &first)) {
        static bool nonzeroLogged = false;
        if (!nonzeroLogged) {
          nonzeroLogged = true;
          FL_LOG("[g12-ui-effect] tiled guest image nonzero page=%llx bytes=%zu first=%zu",
                 static_cast<unsigned long long>(desc.baseAddress >> 8), bytes, first);
        }
        return fail("ui effect tiled guest image nonzero");
      }
      if (!uiEffectImage_.ok()) {
        if (!AllocImage(desc.width, desc.height, imageFormat,
                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                        &uiEffectImage_.img, &uiEffectImage_.mem)) {
          FlushChainBatch();
          // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
          if (uiEffectImage_.img != VK_NULL_HANDLE)
            rt_.vkDestroyImage(device_, uiEffectImage_.img, nullptr);
          if (uiEffectImage_.mem != VK_NULL_HANDLE)
            rt_.vkFreeMemory(device_, uiEffectImage_.mem, nullptr);
          uiEffectImage_ = {};
          return fail("ui effect guest image allocation");
        }
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = uiEffectImage_.img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = imageFormat;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (rt_.vkCreateImageView(device_, &vi, nullptr, &uiEffectImage_.view) != VK_SUCCESS) {
          FlushChainBatch();
          // // G12-528: submit the open batch BEFORE the destroy - a recorded pass may still bind the view
          rt_.vkDestroyImage(device_, uiEffectImage_.img, nullptr);
          rt_.vkFreeMemory(device_, uiEffectImage_.mem, nullptr);
          uiEffectImage_ = {};
          return fail("ui effect guest image view");
        }
        uiEffectImage_.w = desc.width;
        uiEffectImage_.h = desc.height;
        uiEffectImage_.format = imageFormat;
      }
      if (uiEffectImage_.w != desc.width || uiEffectImage_.h != desc.height ||
          uiEffectImage_.format != imageFormat || uiEffectImage_.view == VK_NULL_HANDLE)
        return fail("ui effect guest image incompatible");
      uiEffectClear = true;
      static bool zeroLogged = false;
      if (!zeroLogged) {
        zeroLogged = true;
        FL_LOG("[g12-ui-effect] zero guest image page=%llx padded-bytes=%zu",
               static_cast<unsigned long long>(desc.baseAddress >> 8), bytes);
      }
    }
    VkImageView secondView = combineSecond ? combineSecond->view : uiEffectImage_.view;
    const auto& swizzle = desc.destinationSelect;
    if (swizzle == std::array<uint32_t, 4>{6, 5, 4, 7}) {
      VkImageView* swapView = combineSecond ? &combineSecond->swapView : &uiEffectSwapView_;
      if (*swapView == VK_NULL_HANDLE) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = combineSecond ? combineSecond->img : uiEffectImage_.img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = imageFormat;
        vi.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                         VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (rt_.vkCreateImageView(device_, &vi, nullptr, swapView) != VK_SUCCESS)
          return fail("ui effect second image view");
      }
      secondView = *swapView;
    } else if (swizzle == std::array<uint32_t, 4>{4, 0, 0, 1} && combineSecond) {
      if (combineSecond->monoView == VK_NULL_HANDLE) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = combineSecond->img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = imageFormat;
        vi.components = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ZERO,
                         VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE};
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (rt_.vkCreateImageView(device_, &vi, nullptr, &combineSecond->monoView) != VK_SUCCESS)
          return fail("ui effect monochrome image view");
      }
      secondView = combineSecond->monoView;
    } else if (swizzle != std::array<uint32_t, 4>{4, 5, 6, 7}) {
      return fail("ui effect second image swizzle");
    }
    const auto ensureTexel = [&](VkBuffer* buffer, VkDeviceMemory* memory,
                                 void** mapped, VkBufferView* view, size_t bytes) {
      if (*buffer == VK_NULL_HANDLE &&
          !AllocBuffer(bytes, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                       buffer, memory, mapped)) {
        if (*buffer != VK_NULL_HANDLE) rt_.vkDestroyBuffer(device_, *buffer, nullptr);
        if (*memory != VK_NULL_HANDLE) {
          if (*mapped != nullptr) rt_.vkUnmapMemory(device_, *memory);
          rt_.vkFreeMemory(device_, *memory, nullptr);
        }
        *buffer = VK_NULL_HANDLE;
        *memory = VK_NULL_HANDLE;
        *mapped = nullptr;
        return false;
      }
      if (*mapped == nullptr) return false;
      if (*view == VK_NULL_HANDLE) {
        VkBufferViewCreateInfo vi{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
        vi.buffer = *buffer;
        vi.format = VK_FORMAT_R32_UINT;
        vi.range = bytes;
        if (rt_.vkCreateBufferView(device_, &vi, nullptr, view) != VK_SUCCESS) return false;
      }
      return true;
    };
    if (!ensureTexel(&produceS2Buf_, &produceS2Mem_, &produceS2Map_, &produceS2View_, 256) ||
        !ensureTexel(&uiEffectScalar_.buffer, &uiEffectScalar_.memory,
                     &uiEffectScalar_.mapped, &uiEffectScalar_.view, 65536))
      return fail("ui effect scalar allocation");
    // These passes reuse the same mapped constants. Drain pending
    // readers before uploading a different pass's values.
    if (!FlushChainBatch()) return fail("ui effect scalar upload flush");
    std::memcpy(produceS2Map_, table, 256);
    std::memcpy(uiEffectScalar_.mapped,
                reinterpret_cast<const void*>(resources->scalar.baseAddress),
                static_cast<size_t>(resources->scalar.ByteSize()));
    VkDescriptorImageInfo image{};
    image.imageView = secondView;
    image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet writes[3]{};
    for (auto& write : writes) {
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = dset_;
      write.descriptorCount = 1;
    }
    writes[0].dstBinding = 4;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[0].pImageInfo = &image;
    writes[1].dstBinding = 8;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[1].pTexelBufferView = &produceS2View_;
    writes[2].dstBinding = 11;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[2].pTexelBufferView = &uiEffectScalar_.view;
    rt_.vkUpdateDescriptorSets(device_, 3, writes, 0, nullptr);
  }
  if (route.cls == ChainPassClass::kUiDraw && job_.psAddr == kTitleDepthGatherPs) {
    const uint64_t tableAddr = job_.plan.userDataPs[12] |
        (uint64_t{job_.plan.userDataPs[13]} << 32);
    if (!fl::hle::ReadableRange(tableAddr, 256)) return fail("ui gather table range");
    const auto* table = reinterpret_cast<const uint32_t*>(tableAddr);
    const auto resources = DecodeUiGatherTable(std::span<const uint32_t, 24>(table, 24));
    if (!resources || !fl::hle::ReadableRange(resources->scalar.baseAddress,
                                              resources->scalar.ByteSize()))
      return fail("ui gather descriptors");
    ChainTarget* targets[2]{};
    VkImageView views[2]{};
    for (int i = 0; i < 2; ++i) {
      const auto& desc = resources->images[i];
      const VkFormat format = ProduceVkFormat(desc.dataFormat, desc.numberFormat);
      auto* target = FindChainTarget(desc.baseAddress >> 8);
      if (!target || !target->valid || format == VK_FORMAT_UNDEFINED ||
          target->format != format || target->w != static_cast<int>(desc.width) ||
          target->h != static_cast<int>(desc.height) || target->page == job_.chainTargetPage)
        return fail("ui gather image missing or incompatible");
      targets[i] = target;
      if (desc.destinationSelect == std::array<uint32_t, 4>{4, 0, 0, 1}) {
        if (target->monoView == VK_NULL_HANDLE) {
          VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
          vi.image = target->img;
          vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
          vi.format = format;
          vi.components = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ZERO,
                           VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE};
          vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
          if (rt_.vkCreateImageView(device_, &vi, nullptr, &target->monoView) != VK_SUCCESS)
            return fail("ui gather image view");
        }
        views[i] = target->monoView;
      } else if (desc.destinationSelect == std::array<uint32_t, 4>{4, 5, 6, 7}) {
        views[i] = target->view;
      } else {
        return fail("ui gather image swizzle");
      }
    }
    combineSecond = targets[0];
    combineThird = targets[1];
    // Earlier UI effect passes normally create these buffers. Fail closed
    // if this shader is reached independently without their backing storage.
    if (!produceS2Map_ || produceS2View_ == VK_NULL_HANDLE ||
        !uiEffectScalar_.mapped || uiEffectScalar_.view == VK_NULL_HANDLE)
      return fail("ui gather scalar buffers unavailable");
    if (!FlushChainBatch()) return fail("ui gather scalar upload flush");
    std::memcpy(produceS2Map_, table, 256);
    std::memcpy(uiEffectScalar_.mapped,
                reinterpret_cast<const void*>(resources->scalar.baseAddress),
                static_cast<size_t>(resources->scalar.ByteSize()));
    if (menu11Linear_ == VK_NULL_HANDLE) {
      VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
      si.magFilter = si.minFilter = VK_FILTER_LINEAR;
      si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
      si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
      si.maxLod = 15.99609375f;
      if (rt_.vkCreateSampler(device_, &si, nullptr, &menu11Linear_) != VK_SUCCESS)
        return fail("ui gather sampler");
    }
    VkDescriptorImageInfo images[2]{};
    for (int i = 0; i < 2; ++i) {
      images[i].imageView = views[i];
      images[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    VkDescriptorImageInfo sampler{};
    sampler.sampler = menu11Linear_;
    VkWriteDescriptorSet writes[5]{};
    for (auto& write : writes) {
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = dset_;
      write.descriptorCount = 1;
    }
    writes[0].dstBinding = 4; writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; writes[0].pImageInfo = &images[0];
    writes[1].dstBinding = 6; writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; writes[1].pImageInfo = &images[1];
    writes[2].dstBinding = 9; writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER; writes[2].pImageInfo = &sampler;
    writes[3].dstBinding = 8; writes[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER; writes[3].pTexelBufferView = &produceS2View_;
    writes[4].dstBinding = 11; writes[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER; writes[4].pTexelBufferView = &uiEffectScalar_.view;
    rt_.vkUpdateDescriptorSets(device_, 5, writes, 0, nullptr);
  }
  if (route.cls == ChainPassClass::kHdrCombine) {
    if (!fl::hle::ReadableRange(route.descPtrAddr, 64))
      return fail("combine descriptor table unreadable");
    uint32_t table[16]{};
    std::memcpy(table, reinterpret_cast<const void*>(route.descPtrAddr), sizeof(table));
    const auto desc = DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(table, 8));
    if (!desc || desc->type != 9 || desc->depth != 1 || desc->dataFormat != 12 ||
        desc->numberFormat != 7 || desc->baseLevel != 0 || desc->lastLevel != 0 ||
        (desc->baseAddress >> 8) == job_.chainTargetPage)
      return fail("combine second image descriptor");
    const auto& s = desc->destinationSelect;
    const bool identity = s[0] == 4 && s[1] == 5 && s[2] == 6 && s[3] == 7;
    const bool swap = s[0] == 6 && s[1] == 5 && s[2] == 4 && s[3] == 7;
    if (!identity && !swap) return fail("combine second image swizzle");
    combineSecond = FindChainTarget(desc->baseAddress >> 8);
    if (!combineSecond || !combineSecond->valid ||
        combineSecond->format != VK_FORMAT_R16G16B16A16_SFLOAT ||
        combineSecond->w != static_cast<int>(desc->width) ||
        combineSecond->h != static_cast<int>(desc->height))
      return fail("combine second target missing or incompatible");
    VkImageView secondView = combineSecond->view;
    if (swap) {
      if (combineSecond->swapView == VK_NULL_HANDLE) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = combineSecond->img;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = combineSecond->format;
        vi.components = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G,
                         VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A};
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (rt_.vkCreateImageView(device_, &vi, nullptr, &combineSecond->swapView) != VK_SUCCESS)
          return fail("combine second image view");
      }
      secondView = combineSecond->swapView;
    }
    constexpr size_t kS2Bytes = 256;
    if (produceS2Buf_ == VK_NULL_HANDLE) {
      if (!AllocBuffer(kS2Bytes, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                       &produceS2Buf_, &produceS2Mem_, &produceS2Map_))
        return fail("combine table buffer");
      VkBufferViewCreateInfo vi{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
      vi.buffer = produceS2Buf_;
      vi.format = VK_FORMAT_R32_UINT;
      vi.range = kS2Bytes;
      if (rt_.vkCreateBufferView(device_, &vi, nullptr, &produceS2View_) != VK_SUCCESS)
        return fail("combine table buffer view");
    }
    std::memcpy(produceS2Map_, table, sizeof(table));
    VkDescriptorImageInfo image{};
    image.imageView = secondView;
    image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet writes[2]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = dset_;
    writes[0].dstBinding = 6;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[0].descriptorCount = 1;
    writes[0].pImageInfo = &image;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = dset_;
    writes[1].dstBinding = 8;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[1].descriptorCount = 1;
    writes[1].pTexelBufferView = &produceS2View_;
    rt_.vkUpdateDescriptorSets(device_, 2, writes, 0, nullptr);
  }
  if (route.cls == ChainPassClass::kAtlasHdr || route.cls == ChainPassClass::kHdrFilter) {
    VkSampler* sampler = route.texPointSampler ? &menu11Point_ : &menu11Linear_;
    if (*sampler == VK_NULL_HANDLE) {
      VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
      si.magFilter = si.minFilter = route.texPointSampler ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
      si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
      si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
      si.maxLod = 15.99609375f;
      si.maxAnisotropy = 1.0f;
      if (rt_.vkCreateSampler(device_, &si, nullptr, sampler) != VK_SUCCESS)
        return fail("HDR atlas sampler");
    }
    VkDescriptorImageInfo info{};
    info.sampler = *sampler;
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = dset_;
    write.dstBinding = 1;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    write.pImageInfo = &info;
    rt_.vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
  }
  if (route.cls == ChainPassClass::kMenuProducer &&
      !EnsureMenu11Inputs(job_.plan, route)) {
    return fail(job_.failureStage ? job_.failureStage : "menu11 inputs");
  }

  if (!batchOpen_) {
    const VkResult resetRc = rt_.vkResetCommandBuffer(cmd_, 0);
    if (resetRc != VK_SUCCESS) {
      return fail("reset command buffer", resetRc);
    }
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    const VkResult beginRc = rt_.vkBeginCommandBuffer(cmd_, &bi);
    if (beginRc != VK_SUCCESS) {
      return fail("begin command buffer", beginRc);
    }
    batchOpen_ = true;
  }
  // The staged vertex texels' copy rides the pass's own command
  // buffer; the barrier orders it before the draw's vertex reads.
  RecordVbufRegionCopy();
  if (scenePrevious) {
    FL_LOG("[scene-render] copy src=%llx(srcLayout=%d) dst=%llx(dstLayout=%d)",
           static_cast<unsigned long long>(scenePrevious->page),
           static_cast<int>(scenePrevious->layout),
           static_cast<unsigned long long>(target->page), static_cast<int>(target->layout));
    CopySceneTarget(*scenePrevious, *target);
  }
  if (scene) RecordSceneInputs();
  // The video-present plane uploads: the Y plane into its R8 image,
  // the UV plane into its R8G8 image. The stage buffer holds Y at 0
  // and UV right after (the stage is w*h*4 = 8.3MB; both fit).
  struct PlaneCopy {
    VkImage img;
    VkFormat format;
    uint32_t width;
    uint32_t height;
    size_t bytes;
    size_t stageOffset;
    uint64_t guestAddr;
  };
  const PlaneCopy planes[] = {
      {chainYImage_, VK_FORMAT_R8_UNORM, kYWidth, kYHeight, kYBytes, 0,
       route.cls == ChainPassClass::kVideoPresent ? route.yAddr : 0},
      {chainUvImage_, VK_FORMAT_R8G8_UNORM, kUvWidth, kUvHeight, kUvBytes,
       kYBytes,
       route.cls == ChainPassClass::kVideoPresent ? route.uvAddr : 0},
  };
  bool anyUpload = false;
  for (const auto& p : planes) {
    if (p.guestAddr == 0) continue;
    if (!fl::hle::ReadableRange(p.guestAddr, p.bytes)) {
      FL_LOG("[g7-chain] plane unreadable addr=%llx bytes=%zu",
             static_cast<unsigned long long>(p.guestAddr), p.bytes);
      return fail("video plane guest range");
    }
    std::memcpy(static_cast<uint8_t*>(stageMap_) + p.stageOffset,
                reinterpret_cast<const void*>(p.guestAddr), p.bytes);
    anyUpload = true;
  }
  if (anyUpload) {
    for (const auto& p : planes) {
      if (p.guestAddr == 0) continue;
      Barrier(rt_, cmd_, p.img, VK_IMAGE_LAYOUT_UNDEFINED,
              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
              VK_ACCESS_TRANSFER_WRITE_BIT,
              VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
              VK_PIPELINE_STAGE_TRANSFER_BIT);
      VkBufferImageCopy copy{};
      copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      copy.imageExtent = {p.width, p.height, 1};
      copy.bufferOffset = static_cast<VkDeviceSize>(p.stageOffset);
      rt_.vkCmdCopyBufferToImage(cmd_, stageBuf_, p.img,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                                 &copy);
      Barrier(rt_, cmd_, p.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
              VK_PIPELINE_STAGE_TRANSFER_BIT,
              VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
  }
  if (((route.cls == ChainPassClass::kAtlas || uiTextureUpload) && sampleBarrier) ||
      additionalTextureUpload) {
    // The BC texture upload: stage (copied above) -> image.
    Barrier(rt_, cmd_, chainTexImage_, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);
    if (uiZeroR32) {
      VkClearColorValue zero{};
      VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      rt_.vkCmdClearColorImage(cmd_, chainTexImage_,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
    } else {
      VkBufferImageCopy copy{};
      copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      copy.imageExtent = {chainTexW_, chainTexH_, 1};
      rt_.vkCmdCopyBufferToImage(cmd_, stageBuf_, chainTexImage_,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    }
    Barrier(rt_, cmd_, chainTexImage_,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  }
  if (uiEffectClear) {
    Barrier(rt_, cmd_, uiEffectImage_.img, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearColorValue zero{};
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    rt_.vkCmdClearColorImage(cmd_, uiEffectImage_.img,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
    Barrier(rt_, cmd_, uiEffectImage_.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  }
  if (route.cls == ChainPassClass::kMenuProducer && !RecordMenu11Uploads())
    return fail("menu11 upload");
  if (route.cls == ChainPassClass::kProduce &&
      !RecordProduceUploads(route)) {
    return fail("producer upload record");
  }
  if ((route.cls == ChainPassClass::kDisplayWriter || quad) &&
      !RecordDisplayWriterUploads(route)) {
    return fail("writer upload record");
  }
  if (route.cls == ChainPassClass::kLdrCopy &&
      !RecordDisplayCopyUploads()) {
    return fail("copy upload record");
  }
  if ((route.cls == ChainPassClass::kComposite ||
       route.cls == ChainPassClass::kHdrComposite ||
       route.cls == ChainPassClass::kAtlasHdr ||
       route.cls == ChainPassClass::kHdrCombine ||
       route.cls == ChainPassClass::kHdrFilter ||
       route.cls == ChainPassClass::kUiDraw) && sampleBarrier && !uiTextureUpload) {
    Barrier(rt_, cmd_, sampleImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    if (auto* in = FindChainTarget(route.inputPage)) {
      in->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
  }
  if (combineSecond && combineSecond->layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
    Barrier(rt_, cmd_, combineSecond->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    combineSecond->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }
  for (auto* input : {combineThird, mipTail}) {
    if (!input || input->layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) continue;
    Barrier(rt_, cmd_, input->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    input->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }
  for (auto* input : uiFinalLive) {
    if (!input || input->layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) continue;
    Barrier(rt_, cmd_, input->img, input->layout,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    input->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }
  if (route.cls == ChainPassClass::kDisplayWriter || quad ||
      route.cls == ChainPassClass::kLdrCopy) {
    // The live-bound slots: barrier their targets to SHADER_READ and
    // track the layout (the combineSecond pattern). The copy's slots
    // live in copyLive_ (the writer's stay in writerLive_).
    ChainTarget** liveList =
        route.cls == ChainPassClass::kLdrCopy ? copyLive_ : writerLive_;
    for (int li = 0;
         li < (route.cls == ChainPassClass::kLdrCopy ? 6 : 4); ++li) {
      auto* live = liveList[li];
      if (live == nullptr ||
          live->layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        continue;
      Barrier(rt_, cmd_, live->img,
              VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
              VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
              VK_ACCESS_SHADER_READ_BIT,
              VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
              VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
      live->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
  }
  VkClearValue clear{};
  VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
  rp.renderPass = preserveColor ? loadPass_ : pass_;
  rp.framebuffer = target->fb;
  rp.renderArea.extent = {static_cast<uint32_t>(w),
                          static_cast<uint32_t>(h)};
  rp.clearValueCount = 1;
  rp.pClearValues = &clear;
  if (preserveColor) {
    Barrier(rt_, cmd_, target->img, target->layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                                       VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
  }
  target->valid = false;
  static const bool traceQuadCoverage = std::getenv("FL_G12_QUAD_CAPTURE") != nullptr;
  static const bool traceMaskCoverage = std::getenv("FL_DIAG_TITLE_MASK_COVERAGE") != nullptr;
  const bool maskCoverage = traceMaskCoverage && job_.psAddr == 0x15fd07a00ull;
  const bool quadCoverage = quad && route.targetPage != kUiQuadProbeTarget && traceQuadCoverage;
  const bool measureCoverage = (quadCoverage || maskCoverage) && quadCoverageSamples_ < 4;
  if (measureCoverage && quadCoverageQuery_ == VK_NULL_HANDLE) {
    VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    info.queryType = VK_QUERY_TYPE_OCCLUSION;
    info.queryCount = 1;
    if (rt_.vkCreateQueryPool(device_, &info, nullptr, &quadCoverageQuery_) != VK_SUCCESS)
      quadCoverageQuery_ = VK_NULL_HANDLE;
  }
  const bool query = measureCoverage && quadCoverageQuery_ != VK_NULL_HANDLE;
  if (query) rt_.vkCmdResetQueryPool(cmd_, quadCoverageQuery_, 0, 1);
  rt_.vkCmdBeginRenderPass(cmd_, &rp, VK_SUBPASS_CONTENTS_INLINE);
  rt_.vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_);
  VkViewport viewport{0.f, 0.f, static_cast<float>(w),
                      static_cast<float>(h), 0.f, 1.f};
  VkRect2D scissor{{0, 0}, {static_cast<uint32_t>(w),
                            static_cast<uint32_t>(h)}};
  rt_.vkCmdSetViewport(cmd_, 0, 1, &viewport);
  rt_.vkCmdSetScissor(cmd_, 0, 1, &scissor);
  float push[16];
  static_assert(sizeof(push) == kPushBytes, "push constant size");
  for (int i = 0; i < 8; ++i) {
    std::memcpy(&push[i], &job_.plan.userDataPs[i], 4);
  }
  for (int i = 0; i < 8; ++i) {
    std::memcpy(&push[8 + i], &job_.plan.userDataVs[i], 4);
  }
  const auto activeLayout = scene ? sceneLayout_ : playout_;
  rt_.vkCmdPushConstants(cmd_, activeLayout,
                         VK_SHADER_STAGE_VERTEX_BIT |
                             VK_SHADER_STAGE_FRAGMENT_BIT,
                         0, kPushBytes, push);
  const VkDescriptorSet activeSets[] = {dset_, sceneSet_};
  rt_.vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              activeLayout, 0, scene ? 2 : 1, activeSets, 0, nullptr);
  // G12-191 probe B (env-gated, revert with the arc): record the
  // whole pass WITHOUT the draw - a live device loss here names the
  // recording/barrier state as the killer; a green run names the
  // draw execution in the live process's driver state.
  {
    char skip[8] = {0};
    const bool skipDraw =
        GetEnvironmentVariableA("FL_G12_MENU11_SKIPDRAW", skip,
                                sizeof skip) != 0 &&
        skip[0] == '1' &&
        route.cls == ChainPassClass::kMenuProducer;
    if (skipDraw) {
      FL_LOG("[g12-menu11] probe B: draw SKIPPED");
    } else {
      if (query) rt_.vkCmdBeginQuery(cmd_, quadCoverageQuery_, 0, 0);
      rt_.vkCmdDraw(cmd_, job_.plan.vertexCount, 1, 0, 0);
      if (query) rt_.vkCmdEndQuery(cmd_, quadCoverageQuery_, 0);
    }
  }
  rt_.vkCmdEndRenderPass(cmd_);
  // The render pass's finalLayout (the transfer source the readback
  // copies from).
  target->layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  if (scene && !FlushChainBatch()) return fail("flush scene draw");
  // Census: did this pass record staging uploads? A batched submission
  // cannot overlap two passes whose uploads share stageMap_, so the
  // batch must flush before and after upload-carrying passes.
  if (anyUpload || uiEffectClear || additionalTextureUpload ||
      (route.cls == ChainPassClass::kMenuProducer) ||
      (route.cls == ChainPassClass::kProduce) ||
      (route.cls == ChainPassClass::kDisplayWriter) ||
      (route.cls == ChainPassClass::kLdrCopy) ||
      ((route.cls == ChainPassClass::kAtlas || uiTextureUpload) && sampleBarrier)) {
    fl::diag::Count(fl::diag::kCountJobUploadHeavy);
  }
  // The batch flushes only when the occlusion-query result is read
  // below. Passes that recorded staging copies rely on the NEXT
  // upload's entry flush, the readback's entry flush, or the frame's
  // end flush - an exit flush per pass was 44 waits per flip.
  if (query) {
    if (!FlushChainBatch()) return fail("flush chain batch");
  }
  target->valid = true;
  if (query) {
    ++quadCoverageSamples_;
    uint64_t samples = 0;
    const VkResult rc = rt_.vkGetQueryPoolResults(device_, quadCoverageQuery_, 0, 1,
        sizeof(samples), &samples, sizeof(samples), VK_QUERY_RESULT_64_BIT);
    if (maskCoverage)
      FL_LOG("[title-mask] target=%llx samples=%llu rc=%d",
             static_cast<unsigned long long>(job_.chainTargetPage), static_cast<unsigned long long>(samples),
             static_cast<int>(rc));
    else
      FL_LOG("[g12-quad-samples] passes=%llu rc=%d", static_cast<unsigned long long>(samples), static_cast<int>(rc));
  }
  if (route.cls == ChainPassClass::kMenuProducer) {
    if (auto* prior = FindChainTarget(menu11PriorPage_))
      prior->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    for (const uint64_t page : menu11HostPages_) {
      if (page) if (auto* host = FindChainTarget(page))
        host->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
  }
  if (route.cls == ChainPassClass::kProduce) {
    static bool producedLogged = false;
    if (!producedLogged) {
      producedLogged = true;
      for (const ProduceImage* s :
           {&produceEntry_, &produceEpoch1_, &produceGroup3_}) {
        if (s->ok()) {
          FL_LOG("[g12-produce] input addr=%llx %ux%u pitch=%u vkfmt=%d",
                 static_cast<unsigned long long>(s->addr), s->w, s->h,
                 s->pitch, static_cast<int>(s->format));
        }
      }
      FL_LOG("[g12-produce] pass EXECUTED mrt=%llx %ux%u entry=%llx "
             "scalar=%llx descptr=%llx",
             static_cast<unsigned long long>(route.targetPage), w, h,
             static_cast<unsigned long long>(route.inputPage << 8),
             static_cast<unsigned long long>(route.scalarAddr),
             static_cast<unsigned long long>(route.descPtrAddr));
    }
  }
  return true;
}

// G12-207: the movie quad's decoded-frame upload - the caller's BGRA
// bytes land in the chain target keyed by the surface's page, so the
// composite pass that samples the movie surface renders through the
// normal chain route (the display writeback then carries it).
bool VulkanDrawRenderer::UploadChainOnGpu() {
  const int w = job_.width;
  const int h = job_.height;
  if (w <= 0 || h <= 0 || job_.pixels == nullptr) return false;
  // The memcpy below overwrites the shared stage: the open batch's
  // pending copies must reach the GPU first.
  // Value-carrying publication stages: the G12-589 class failed the
  // alternate-page upload without naming the stage.
  const auto stageFail = [](const char* stage, uint64_t page) {
    static bool once[6]{};
    const auto index = stage[0] % 6;
    if (!std::exchange(once[index], true))
      FL_LOG("[g12-chain-upload] failed stage=%s page=%llx", stage,
             static_cast<unsigned long long>(page));
  };
  if (!FlushChainBatch()) {
    stageFail("flush-batch", job_.chainTargetPage);
    return false;
  }
  const auto format = job_.uploadFormat;
  const size_t bytes = static_cast<size_t>(w) * h * ReadbackPixelBytes(format, false);
  if (!EnsureObjects(w, h, format)) {
    stageFail("objects", job_.chainTargetPage);
    return false;
  }
  if (!EnsureUploadStage(bytes)) {
    stageFail("stage", job_.chainTargetPage);
    return false;
  }
  auto* target =
      EnsureChainTarget(job_.chainTargetPage, w, h, format);
  if (target == nullptr) {
    stageFail("target", job_.chainTargetPage);
    return false;
  }
  std::memcpy(stageMap_, job_.pixels, bytes);
  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) return false;
  Barrier(rt_, cmd_, target->img, target->valid ? target->layout : VK_IMAGE_LAYOUT_UNDEFINED,
          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          target->valid ? VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT : 0,
          VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy copy{};
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
  rt_.vkCmdCopyBufferToImage(cmd_, stageBuf_, target->img,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                             &copy);
  Barrier(rt_, cmd_, target->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
          VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT,
          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) return false;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  const VkResult submitRc =
      rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE);
  if (submitRc != VK_SUCCESS) {
    FL_LOG("[g12-chain-upload] submit rc=%d (%s)",
           static_cast<int>(submitRc), VkResultString(submitRc));
    return false;
  }
  if (rt_.vkQueueWaitIdle(queue_) != VK_SUCCESS) return false;
  target->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  target->valid = true;
  return true;
}

// G12-498: submits and drains the open chain batch. A no-op when the
// batch is closed (no pending recorded passes). Called from the worker
// thread only - before any job that memcpys from or into a shared
// staging/mapped buffer, and at the frame's pass-list end.
bool VulkanDrawRenderer::FlushChainBatch() {
  if (!batchOpen_) return true;
  fl::diag::ScopedPhase flushTimer(fl::diag::kPhaseChainFlush);
  batchOpen_ = false;
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) {
    rt_.vkResetCommandBuffer(cmd_, 0);
    return false;
  }
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  if (rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
    rt_.vkResetCommandBuffer(cmd_, 0);
    return false;
  }
  return rt_.vkQueueWaitIdle(queue_) == VK_SUCCESS;
}

bool VulkanDrawRenderer::ReadChainOnGpu() {
  // The readback consumes GPU-produced target content: the open batch
  // must reach the GPU first (and its waitIdle guarantees the copies
  // below see the rendered pixels).
  FlushChainBatch();
  auto* target = FindChainTarget(job_.chainTargetPage);
  if (target == nullptr || !target->valid || job_.outBgra == nullptr ||
      target->w != job_.width || target->h != job_.height) {
    if (job_.rawR32) {
      static unsigned badSizeLogs = 0;
      if (badSizeLogs++ < 8)
        FL_LOG("[g12-ui-readback] page=%llx found=%d valid=%d requested=%dx%d actual=%dx%d",
               static_cast<unsigned long long>(job_.chainTargetPage), target != nullptr,
               target && target->valid, job_.width, job_.height,
               target ? target->w : 0, target ? target->h : 0);
    }
    return false;
  }
  // BGRA readback for display-sized targets; the producer chain's
  // float16 intermediates read back raw (the diagnostic's nonzero
  // census needs their actual values, not a conversion).
  const size_t pixelBytes = ReadbackPixelBytes(target->format, job_.rawR32);
  if (pixelBytes == 0) {
    if (job_.rawR32) FL_LOG("[g12-ui-readback] unsupported format=%d", static_cast<int>(target->format));
    return false;
  }
  if (job_.outBytes !=
      static_cast<size_t>(target->w) * target->h * pixelBytes) return false;
  if (!EnsureReadbackCapacity(readBytes_, job_.outBytes, [&](size_t bytes) {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
        if (!AllocBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, &buffer,
                         &memory, &mapped, VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) {
          if (buffer != VK_NULL_HANDLE) rt_.vkDestroyBuffer(device_, buffer, nullptr);
          if (memory != VK_NULL_HANDLE) {
            if (mapped != nullptr) rt_.vkUnmapMemory(device_, memory);
            rt_.vkFreeMemory(device_, memory, nullptr);
          }
          return false;
        }
        if (readBuf_ != VK_NULL_HANDLE) rt_.vkDestroyBuffer(device_, readBuf_, nullptr);
        if (readMem_ != VK_NULL_HANDLE) {
          if (readMap_ != nullptr) rt_.vkUnmapMemory(device_, readMem_);
          rt_.vkFreeMemory(device_, readMem_, nullptr);
        }
        readBuf_ = buffer;
        readMem_ = memory;
        readMap_ = mapped;
        FL_LOG("[g12-readback] grew buffer to %zu bytes", bytes);
        return true;
      })) return false;
  if (rt_.vkResetCommandBuffer(cmd_, 0) != VK_SUCCESS) return false;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if (rt_.vkBeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) return false;
  // The target's current layout may be SHADER_READ_ONLY (sampled by
  // a later pass since its render) - barrier back to the transfer
  // source the copy needs.
  if (target->layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
    Barrier(rt_, cmd_, target->img, target->layout,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);
    target->layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  }
  VkBufferImageCopy rb{};
  rb.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  rb.imageExtent = {static_cast<uint32_t>(target->w),
                    static_cast<uint32_t>(target->h), 1};
  rt_.vkCmdCopyImageToBuffer(cmd_, target->img,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             readBuf_, 1, &rb);
  VkMemoryBarrier toHost{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  rt_.vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0,
                           nullptr, 0, nullptr);
  if (rt_.vkEndCommandBuffer(cmd_) != VK_SUCCESS) {
    FL_LOG("[g12-readback] end command buffer failed");
    return false;
  }
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cmd_;
  const VkResult submitRc =
      rt_.vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE);
  if (submitRc != VK_SUCCESS) {
    FL_LOG("[g12-readback] submit rc=%d (%s)", static_cast<int>(submitRc),
           VkResultString(submitRc));
    return false;
  }
  const VkResult waitRc = rt_.vkQueueWaitIdle(queue_);
  if (waitRc != VK_SUCCESS) {
    FL_LOG("[g12-readback] queue wait rc=%d (%s)", static_cast<int>(waitRc),
           VkResultString(waitRc));
    return false;
  }
  std::memcpy(job_.outBgra, readMap_, job_.outBytes);
  return true;
}

}  // namespace fl::gpu
