// G5 slice 4: the Vulkan draw executor's pipeline + buffer-fill half.
// Init/Shutdown live in vulkan_draw_init.cpp, the memory helpers in
// vulkan_draw_res.cpp, the per-draw commands in vululkan_draw.cpp's
// sibling vulkan_draw.cpp.
#include "gpu/vulkan_draw.h"

#include "gpu/draw_topology.h"
#include "gpu/chain_route.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/menu11_resources.h"
#include "gpu/ui_shader_interface.h"
#include "gpu/ui_blend.h"

#include "../base/log.h"
#include "../hle/libgnm_queue.h"
#include "../hle/libgnm_shblob.h"
#include "shaders/gcn_spirv.h"
#include "shaders/shader_cache.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace fl::gpu {
namespace {
}  // namespace

bool VulkanDrawRenderer::BuildPipeline(uint64_t vsAddr, uint64_t psAddr,
                                       InputKind kind, uint32_t vsRsrc1,
                                       uint32_t psRsrc1) {
  const auto topology =
      ResolveDrawTopology(job_.plan.primitiveType, kind == InputKind::Movie);
  if ((psAddr == 0x16daa0000ull || psAddr == 0x16da8e800ull ||
       psAddr == 0x16da8e400ull || psAddr == 0x16da85100ull ||
       psAddr == 0x16daac500ull || psAddr == 0x16dabfe00ull || psAddr == 0x16da90200ull) &&
      kind == InputKind::Chain) {
    static bool tableLogged[7] = {};
    bool& logged = tableLogged[psAddr == 0x16da90200ull ? 6 :
                               psAddr == 0x16dabfe00ull ? 5 :
                               psAddr == 0x16daac500ull ? 4 :
                               psAddr == 0x16da85100ull ? 3 :
                               psAddr == 0x16da8e400ull ? 2 :
                               psAddr == 0x16da8e800ull ? 1 : 0];
    const uint64_t table = job_.plan.userDataPs[12] |
        (uint64_t{job_.plan.userDataPs[13]} << 32);
    const unsigned tableWords = psAddr == 0x16dabfe00ull ? 64 : 32;
    if (!logged && fl::hle::ReadableRange(table, tableWords * sizeof(uint32_t))) {
      logged = true;
      const auto* words = reinterpret_cast<const uint32_t*>(table);
      FL_LOG("[g12-ui-table] ps=%llx ptr=%llx ud12=%08x ud13=%08x",
             static_cast<unsigned long long>(psAddr), static_cast<unsigned long long>(table), job_.plan.userDataPs[12],
             job_.plan.userDataPs[13]);
      for (unsigned i = 0; i < 16; i += 4)
        FL_LOG("[g12-ui-ud] ps=%llx +%u %08x %08x %08x %08x",
               static_cast<unsigned long long>(psAddr), i,
               job_.plan.userDataPs[i], job_.plan.userDataPs[i + 1],
               job_.plan.userDataPs[i + 2], job_.plan.userDataPs[i + 3]);
      for (unsigned i = 0; i < tableWords; i += 4)
        FL_LOG("[g12-ui-table] +%u %08x %08x %08x %08x", i,
               words[i], words[i + 1], words[i + 2], words[i + 3]);
    }
  }
  if (!topology) return false;
  const bool prepared = kind == InputKind::Chain && !job_.quad.texels.empty();
  const bool hdrBlend = kind == InputKind::Chain &&
      (IsTitleHdrBlend(job_.plan) || IsTitleHdrBloom(job_.plan));
  const uint32_t blendControl = kind == InputKind::Chain &&
      (hdrBlend || job_.route.accumulateDepth || job_.route.cls == ChainPassClass::kSceneGeometry ||
       ((job_.route.cls == ChainPassClass::kUiDraw || prepared) &&
                    passFormat_ == VK_FORMAT_B8G8R8A8_UNORM))
          ? job_.plan.blendControl : 0;
  auto blend = DecodeGnmUiBlend(blendControl);
  if (!blend) return false;
  if (job_.quad.sceneMaterial ||
      (kind == InputKind::Chain && (job_.route.cls == ChainPassClass::kBufferFill ||
       (job_.route.cls == ChainPassClass::kUiDraw && psAddr == kTitleDepthGatherPs) ||
       (prepared && job_.route.cls == ChainPassClass::kAtlas && job_.plan.mrtBasePage == 0x1799f00))))
    blend->colorWriteMask = (job_.plan.colorTargetMask >> (4 * job_.plan.colorExportTarget)) & 0xfu;
  const auto* titleDepth = psAddr == 0x16da85100ull ? FindChainTarget(0xeb2000) : nullptr;
  const bool managedCompare = titleDepth && titleDepth->valid && titleDepth->format == VK_FORMAT_R32_SFLOAT;
  const uint64_t variant = prepared
      ? fl::shaders::ShaderHash(job_.quad.pixelModule.data(), job_.quad.pixelModule.size())
      : static_cast<uint64_t>(managedCompare);
  // The native cloud geometry carries PA_SU_SC_MODE_CNTL.
  const uint32_t rasterFacing = prepared && psAddr == 0x15c68b700ull
      ? job_.plan.rasterModeControl & 7u : 0;
  const auto key = DrawPipelineKey(
      vsAddr, psAddr, static_cast<uint64_t>(kind), *topology,
      job_.plan.colorExportTarget, blendControl, variant,
      static_cast<uint32_t>(passFormat_), blend->colorWriteMask, rasterFacing);
  if (pipe_ != VK_NULL_HANDLE && key == pipeKey_) return true;
  // G12-451: multi-slot cache. Cached pipelines reference their creation
  // render pass (per-format passCache_); the cache is cleared only at
  // teardown and on the (rare) overflow.
  {
    const auto it = pipeCache_.find(key);
    if (it != pipeCache_.end()) {
      pipe_ = it->second;
      pipeKey_ = key;
      return true;
    }
  }
  // Cache cap: far beyond the observed distinct-key count (~10). On
  // overflow, drop the whole cache (correct: pipelines are recreated
  // on the next draw; cheap vs. unbounded VRAM growth).
  if (pipeCache_.size() >= 256) {
    for (auto& kv : pipeCache_) {
      if (kv.second != VK_NULL_HANDLE)
        rt_.vkDestroyPipeline(device_, kv.second, nullptr);
    }
    pipeCache_.clear();
    pipe_ = VK_NULL_HANDLE;
    FL_LOG("[g5-draw] pipeline cache overflow, cleared");
  }
  // Translate both stages from the engine's own programs (the cached
  // path). The interface reaches the emitted module (E116: the VS's
  // tbuffer rides set 0 binding 2 - the layout's VERTEX texel-buffer
  // binding; 0/1 = the PS image/sampler pair; the PS's declared
  // inputs derive from its own VINTRP stream, E117).
  fl::shaders::VsSpirvIntr vsIface{};
  vsIface.texBufBinding = 2;
  vsIface.param0Location = 0;
  const uint32_t additionalParams = UiShaderAdditionalParams(psAddr);
  if ((additionalParams & 2u) != 0 || psAddr == kDisplayWriterPsA ||
      psAddr == kDisplayWriterPsB)
    vsIface.param1Location = 1;
  vsIface.extraParamMask = additionalParams & ~3u;
  // The UI and display-writer VS scalar texel uses the V# at s4.
  vsIface.scalarSgpr = 4;
  vsIface.scalarBinding = 16;
  // G12-200: the caller's rsrc1 pins the VGPR allocation (G12-189's
  // fail-closed law) - a stream reaching past its allocation is a
  // hard translation error instead of silent corruption.
  if (vsRsrc1 != 0) {
    vsIface.vgprCount = ((vsRsrc1 & 0x3Fu) + 1u) * 4u;
  }
  std::vector<uint32_t> vsWords, psWords;
  if (prepared) vsWords = job_.quad.vertexModule;
  const bool vsOk = prepared ? !vsWords.empty() :
      fl::hle::TranslateProgram(vsAddr, false, &vsWords, &vsIface);
  static unsigned vsTranslateLogs;
  if (LogSample(vsTranslateLogs, 32, 1024)) {
      FL_LOG("[g5-draw] vs translate=%d words=%zu", vsOk ? 1 : 0,
             vsWords.size());
  }
  const fl::shaders::PsResourceBinding scalarBinding{0, kScalarBufferBinding};
  fl::shaders::GcnSpirvIntr psIface{};
  psIface.colorExportTarget = job_.plan.colorExportTarget;
  constexpr fl::shaders::PsResourceBinding image{0, 0};
  constexpr fl::shaders::PsResourceBinding sampler{8, 1};
  // The chain PS family (investigation 11, the per-program doctrine):
  // each program declares its own resource surface, routed by
  // chain_route.cpp. The video-present PS (16da94400) samples two
  // inline image descriptors (srsrc codes 0 and 4 -> iface sgpr 0 and
  // 16), the sampler at code 2 (iface sgpr 8), and SMRD loads based
  // on code 12 (the guest descriptor/constant buffer). The buffer-
  // fill PS (16da9f100) only s_buffer_loads its color from the V# at
  // code 0. The composite PS (16da92000, the movie pair's PS in its
  // chain role) and the atlas PS (16da98f00) each sample one inline
  // T# (code 0) with the sampler at code 8.
  static constexpr fl::shaders::PsResourceBinding kChainImages[] = {
      {0, 0}, {16, 4}};
  static constexpr fl::shaders::PsResourceBinding kChainSamplers[] = {
      {8, 1}};
  static constexpr fl::shaders::PsResourceBinding kChainScalars[] = {
      {12, 3}};
  static constexpr fl::shaders::PsResourceBinding kFillScalars[] = {{0, 3}};
  static constexpr fl::shaders::PsResourceBinding kHdrScalars[] = {{8, 3}};
  static constexpr fl::shaders::PsResourceBinding kCompositeImages[] = {
      {0, 0}};
  // The upstream producer PS (16da8c900, G12-124/126/128): image
  // group0 has TWO descriptor epochs - the entry T# (ud0..7, epoch 0)
  // and the SMRD-reloaded R8_UINT T# (epoch 1); group3's reloaded T#
  // is epoch 0 (its write precedes the group's first use). All MIMGs
  // are IMAGE_LOAD_MIP fetches - no sampler. Scalar bases: the s8 V#
  // (binding 3) and the s12 descriptor pointer (binding 8).
  static constexpr fl::shaders::PsResourceBinding kProduceImages[] = {
      {0, 0}, {0, 6, 1, true}, {12, 7}};
  static constexpr fl::shaders::PsResourceBinding kProduceScalars[] = {
      {8, 3}, {12, 8}};
  static constexpr fl::shaders::PsResourceBinding kCombineImages[] = {
      {0, 0}, {8, 6}};
  // The LDR display-chain ROOT (16da8c000, G12-331): groups s0 (the
  // ud entry T#, epoch 0; the d059 V#-desc reload bumps epoch 1 but
  // no MIMG samples it), s4/s16 (the table's words 0..7 = the R8
  // entry storage, IMAGE_LOAD_MIP - unsigned), s7/s28 (words 8..15 =
  // the 17e9b00 epoch1 target), s9/s36 (words 16..23 = the 17d9c00
  // writer output). Scalars: the s12 table (binding 8) and the s0
  // S_BUFFER V# (words 28..31, binding 11).
  static constexpr fl::shaders::PsResourceBinding kLdrRootImages[] = {
      {0, 0, 0}, {0, 0, 1}, {16, 4, 0, true}, {28, 6, 0}, {36, 7, 0}};
  static constexpr fl::shaders::PsResourceBinding kLdrRootSamplers[] = {
      {8, 1}, {20, 9}};
  static constexpr fl::shaders::PsResourceBinding kLdrRootScalars[] = {
      {12, 8}, {0, 11}};
  // The LDR display WRITER pair (16da88700/16da91000): groups s0 (the
  // entry), s4/s16 (epoch 0 = words 8..15 = 185ff80, epoch 1 = words
  // 0..7 = 1855900), s8/s32 (words 0..7 again). Scalars: the s12
  // table (binding 8) and the s16 S_BUFFER V# (words 24..27, site
  // d064, binding 11).
  static constexpr fl::shaders::PsResourceBinding kLdrWriterImages[] = {
      {0, 0, 0}, {16, 6, 0}, {16, 7, 1}, {32, 4, 0}};
  static constexpr fl::shaders::PsResourceBinding kLdrWriterSamplers[] = {
      {8, 1}, {20, 9}, {24, 9}};
  static constexpr fl::shaders::PsResourceBinding kLdrWriterScalars[] = {
      {12, 8}, {16, 11}};
  // The LDR display COPY (16da80000, G12-348): the offline harness
  // (10,844 SPIR-V words) pins the def-use census. Images (the sgpr
  // group = the MIMG res field * 4): g0 e0 = the ud entry T#, g0 e7 =
  // table words 16..23 (the S_BUFFER destinations bump the version
  // tracker too - i050/i065/i077 write sgpr0..7), g4 e0/e1/e2 = words
  // 0..7 / 24..31 / 32..39, g6 e0 = words 8..15. Samplers (field * 4):
  // sgpr32 = words 44..47, sgpr28 + sgpr4 (after the i143 reload) =
  // words 40..43, sgpr8 = the ud inline. Scalars: the s12 table (b8);
  // S_BUFFER bases s36/s0/s24 -> the V# at words 52..55 (b11); s16 ->
  // the V# at words 48..51 (b10).
  static constexpr fl::shaders::PsResourceBinding kLdrCopyImages[] = {
      {0, 0, 0}, {0, 7, 7}, {16, 4, 0},
      {.sgpr = 16, .binding = 6, .epoch = 1, .volumeImage = true},
      {.sgpr = 16, .binding = 12, .epoch = 2, .volumeImage = true},
      {24, 13, 0}};
  static constexpr fl::shaders::PsResourceBinding kLdrCopySamplers[] = {
      {32, 9}, {28, 14}, {4, 14}, {8, 1}};
  static constexpr fl::shaders::PsResourceBinding kLdrCopyScalars[] = {
      {12, 8}, {36, 11}, {0, 11}, {24, 11}, {16, 10}};
  static constexpr fl::shaders::PsResourceBinding kTitlePostImages[] = {
      {16, 4, 0}, {16, 6, 1}, {0, 0}, {24, 7}, {16, 12, 2}, {8, 6}};
  static constexpr fl::shaders::PsResourceBinding kTitlePostSamplers[] = {
      {8, 1}, {24, 9}, {44, 9}, {48, 14}};
  static constexpr fl::shaders::PsResourceBinding kTitlePostScalars[] = {
      {12, 8}, {36, 10}, {32, 11}};
  static constexpr fl::shaders::PsResourceBinding kUiEffectImages[] = {
      {0, 0}, {16, 4}};
  static constexpr fl::shaders::PsResourceBinding kUiEffectScalars[] = {
      {12, 8}, {52, 11}};
  static constexpr fl::shaders::PsResourceBinding kHalfResImages[] = {{0, 0}, {20, 4}};
  static constexpr fl::shaders::PsResourceBinding kHalfResSamplers[] = {{8, 1}, {16, 9}};
  static constexpr fl::shaders::PsResourceBinding kHalfResScalars[] = {
      {12, 3}, {12, 8, 0, false, 5}, {12, 8, 0, false, 11}, {12, 8, 0, false, 16}};
  static constexpr fl::shaders::PsResourceBinding kHdrBlendImages[] = {{0, 0}, {16, 4}};
  static constexpr fl::shaders::PsResourceBinding kHdrBlendSamplers[] = {{8, 1}, {24, 9}};
  static constexpr fl::shaders::PsResourceBinding kHdrBlendScalars[] = {
      {12, 3}, {12, 8, 0, false, 3}, {12, 8, 0, false, 4}, {12, 8, 0, false, 5}};
  static constexpr fl::shaders::PsResourceBinding kUiThirdImages[] = {
      {0, 0}, {12, 4}};
  static constexpr fl::shaders::PsResourceBinding kUiThirdScalars[] = {
      {12, 8}, {24, 11}};
  static constexpr fl::shaders::PsResourceBinding kUiGatherImages[] = {
      {0, 0, 0}, {0, 4, 1}, {8, 6, 0}};
  static constexpr fl::shaders::PsResourceBinding kUiGatherSamplers[] = {
      {8, 1}, {20, 9}};
  static constexpr fl::shaders::PsResourceBinding kUiGatherScalars[] = {
      {12, 8}, {24, 11}};
  static constexpr fl::shaders::PsResourceBinding kUiCompareImages[] = {{0, 0}};
  static constexpr fl::shaders::PsResourceBinding kUiCompareSamplers[] = {{24, 9}};
  static constexpr fl::shaders::PsResourceBinding kUiDepthCompareImages[] = {{0, 0}, {16, 4}};
  static constexpr fl::shaders::PsResourceBinding kUiDepthCompareSamplers[] = {{24, 9}, {8, 1}};
  static constexpr fl::shaders::PsResourceBinding kUiCompareScalars[] = {{12, 8}};
  static constexpr fl::shaders::PsResourceBinding kUiMipImages[] = {{0, 0}, {16, 4}, {36, 6}, {28, 7}};
  static constexpr fl::shaders::PsResourceBinding kUiMipScalars[] = {{12, 8}, {44, 11}};
  static constexpr fl::shaders::PsResourceBinding kUiFinalImages[] = {
      {0, 0}, {24, 4, 0}, {32, 6}, {16, 7}, {24, 12, 1}};
  static constexpr fl::shaders::PsResourceBinding kUiFinalSamplers[] = {{8, 1}, {40, 9}};
  static constexpr fl::shaders::PsResourceBinding kUiFinalScalars[] = {{12, 8}};
  static constexpr fl::shaders::PsResourceBinding kUiTileScalars[] = {
      {12, 8, 0, false, 2}, {12, 8, 0, false, 7}, {12, 11}, {20, 10}};
  if (kind == InputKind::Scalar) {
    psIface.scalarBuffers = std::span(&scalarBinding, 1);
  } else if (kind == InputKind::Sampled) {
    psIface.images = std::span(&image, 1);
    psIface.samplers = std::span(&sampler, 1);
  } else if (kind == InputKind::Chain) {
    if (psAddr == 0x16da90200ull) {
      psIface.images = kCompositeImages;
      psIface.samplers = kChainSamplers;
      psIface.scalarBuffers = kUiTileScalars;
    } else if (psAddr == kTitleUiFinalPs) {
      psIface.images = kUiFinalImages;
      psIface.samplers = kUiFinalSamplers;
      psIface.scalarBuffers = kUiFinalScalars;
    } else if (psAddr == 0x16daac500ull) {
      psIface.images = kUiMipImages;
      psIface.samplers = kChainSamplers;
      psIface.scalarBuffers = kUiMipScalars;
    } else if (psAddr == 0x16da85100ull) {
      psIface.images = kUiCompareImages;
      psIface.samplers = kUiCompareSamplers;
      psIface.scalarBuffers = kUiCompareScalars;
      psIface.zeroDepthEqual = true;
      if (managedCompare) {
        psIface.images = kUiDepthCompareImages;
        psIface.samplers = kUiDepthCompareSamplers;
        psIface.depthCompareWidth = titleDepth->w;
        psIface.depthCompareHeight = titleDepth->h;
      }
      psIface.typedBufferSgpr = 12;
      psIface.typedBufferBinding = 10;
      psIface.typedBufferRecords = 11;
    } else if (psAddr == kTitleDepthGatherPs) {
      psIface.images = kUiGatherImages;
      psIface.samplers = kUiGatherSamplers;
      psIface.scalarBuffers = kUiGatherScalars;
    } else if (psAddr == 0x16da8e800ull) {
      psIface.images = kUiThirdImages;
      psIface.samplers = kChainSamplers;
      psIface.scalarBuffers = kUiThirdScalars;
    } else if (psAddr == 0x16daa0000ull) {
      psIface.images = kUiEffectImages;
      psIface.samplers = kChainSamplers;
      psIface.scalarBuffers = kUiEffectScalars;
    } else if (psAddr == 0x16dab7100ull) {
      psIface.images = kMenu11Images;
      psIface.samplers = kMenu11Samplers;
      psIface.scalarBuffers = kMenu11Scalars;
    } else if (psAddr == 0x16da8ab00ull) {
      psIface.images = kCompositeImages;
      psIface.samplers = kChainSamplers;
      psIface.scalarBuffers = kChainScalars;
    } else if (psAddr == 0x16da83100ull) {
      psIface.images = kCombineImages;
      psIface.scalarBuffers = kProduceScalars;
    } else if (psAddr == 0x16da8d500ull) {
      psIface.images = kCompositeImages;
      psIface.scalarBuffers = kHdrScalars;
    } else if (psAddr == 0x16da8c900ull) {
      psIface.images = kProduceImages;
      psIface.scalarBuffers = kProduceScalars;
    } else if (psAddr == kLdrCombinePs) {
      psIface.images = kLdrRootImages;
      psIface.samplers = kLdrRootSamplers;
      psIface.scalarBuffers = kLdrRootScalars;
    } else if (hdrBlend) {
      psIface.images = kHdrBlendImages;
      psIface.samplers = kHdrBlendSamplers;
      psIface.scalarBuffers = kHdrBlendScalars;
    } else if (IsTitleHalfResWriter(job_.plan)) {
      psIface.images = kHalfResImages;
      psIface.samplers = kHalfResSamplers;
      psIface.scalarBuffers = kHalfResScalars;
    } else if (psAddr == kDisplayWriterPsA ||
               psAddr == kDisplayWriterPsB) {
      psIface.images = kLdrWriterImages;
      psIface.samplers = kLdrWriterSamplers;
      psIface.scalarBuffers = kLdrWriterScalars;
    } else if (psAddr == kTitleHdrPostPs && job_.route.cls == ChainPassClass::kLdrCopy) {
      psIface.images = kTitlePostImages;
      psIface.samplers = kTitlePostSamplers;
      psIface.scalarBuffers = kTitlePostScalars;
    } else if (psAddr == kLdrCopyPs) {
      psIface.images = kLdrCopyImages;
      psIface.samplers = kLdrCopySamplers;
      psIface.scalarBuffers = kLdrCopyScalars;
    } else if (psAddr == 0x16da9f100ull ||
               psAddr == kLdrFillPs) {
      psIface.scalarBuffers = kFillScalars;
    } else if (psAddr == 0x16da92000ull || psAddr == 0x16da98f00ull) {
      psIface.images = kCompositeImages;
      psIface.samplers = kChainSamplers;
    } else {
      psIface.images = kChainImages;
      psIface.samplers = kChainSamplers;
      psIface.scalarBuffers = kChainScalars;
    }
  }
  if (psRsrc1 != 0) {
    psIface.vgprCount = ((psRsrc1 & 0x3Fu) + 1u) * 4u;
  }
  if (prepared) psWords = job_.quad.pixelModule;
  const bool psOk = prepared ? !psWords.empty() : fl::hle::TranslateProgram(
      psAddr, true, &psWords, nullptr,
      kind == InputKind::Movie ? nullptr : &psIface);
  static unsigned psTranslateLogs;
  if (LogSample(psTranslateLogs, 32, 1024)) {
      FL_LOG("[g5-draw] ps translate=%d words=%zu", psOk ? 1 : 0,
             psWords.size());
  }
  if (!vsOk || !psOk) {
    job_.unsupportedShader = true;
    FL_LOG("[g5-draw] translate failed vs=%llx ps=%llx",
           static_cast<unsigned long long>(vsAddr),
           static_cast<unsigned long long>(psAddr));
    if (kind == InputKind::Chain && std::getenv("FL_FLOW_TRACE")) {
      if (!vsOk) fl::hle::DumpShaderProgram("VS", vsAddr, vsRsrc1, 0, false, true);
      if (!psOk) fl::hle::DumpShaderProgram("PS", psAddr, psRsrc1, 0, false, true);
    }
    return false;
  }
  // G12-190: env-gated SPIR-V dump at build time - the canary
  // child's FL_G5_REC_VS/FL_G5_REC_PS files (ADR-023's execution
  // containment for the flow-capable producer shaders).
  if (kind == InputKind::Chain) {
    const char* dumpDir = std::getenv("FL_DUMP_SPIRV");
    if (dumpDir != nullptr && dumpDir[0] != '\0') {
      auto dumpWords = [dumpDir](const char* stage, uint64_t addr,
                                 const std::vector<uint32_t>& words) {
        if (words.empty()) return;
        char pth[256];
        std::snprintf(pth, sizeof(pth), "%s/fl_%s_%llx.spv", dumpDir,
                      stage, static_cast<unsigned long long>(addr));
        FILE* f = std::fopen(pth, "wb");
        if (f == nullptr) return;
        std::fwrite(words.data(), 4, words.size(), f);
        std::fclose(f);
        FL_LOG("[g5-draw] dumped %s", pth);
      };
      dumpWords("vs", vsAddr, vsWords);
      dumpWords("ps", psAddr, psWords);
    }
  }
  VkShaderModuleCreateInfo mi{
      VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  // G12-451: modules are only needed for pipeline creation; drop stale
  // ones before create (was deferred to the next rebuild, now cached
  // pipelines keep the rebuild path rare).
  if (vsMod_ != VK_NULL_HANDLE) {
    rt_.vkDestroyShaderModule(device_, vsMod_, nullptr);
    vsMod_ = VK_NULL_HANDLE;
  }
  if (psMod_ != VK_NULL_HANDLE) {
    rt_.vkDestroyShaderModule(device_, psMod_, nullptr);
    psMod_ = VK_NULL_HANDLE;
  }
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
  rs.cullMode = ((rasterFacing & 1u) ? VK_CULL_MODE_FRONT_BIT : 0) |
                ((rasterFacing & 2u) ? VK_CULL_MODE_BACK_BIT : 0);
  rs.frontFace = (rasterFacing & 4u) ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rs.lineWidth = 1.0f;
  VkPipelineMultisampleStateCreateInfo ms{
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendStateCreateInfo cb{
      VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  cb.attachmentCount = 1;
  cb.pAttachments = &*blend;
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
  pi.layout = job_.quad.sceneMaterial ? sceneLayout_ : playout_;
  pi.renderPass = pass_;
  if (rt_.vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pi, nullptr,
                                    &pipe_) != VK_SUCCESS) {
    FL_LOG("[g5-draw] pipeline build failed");
    return false;
  }
  pipeKey_ = key;
  pipeCache_[key] = pipe_;
  // G12-451 diagnostic: which key component drives rebuilds.
  FL_LOG("[g5-draw] rebuild key: vs=%llx ps=%llx kind=%llu topo=%d blend=%08x cet=%u var=%016llx fmt=%d",
         static_cast<unsigned long long>(vsAddr),
         static_cast<unsigned long long>(psAddr),
         static_cast<unsigned long long>(key.kind),
         static_cast<int>(*topology), blendControl,
         job_.plan.colorExportTarget, key.shaderVariant,
         static_cast<int>(passFormat_));
  // Modules are baked into the pipeline; drop them now (recreated on
  // the next cache-miss build).
  if (vsMod_ != VK_NULL_HANDLE) {
    rt_.vkDestroyShaderModule(device_, vsMod_, nullptr);
    vsMod_ = VK_NULL_HANDLE;
  }
  if (psMod_ != VK_NULL_HANDLE) {
    rt_.vkDestroyShaderModule(device_, psMod_, nullptr);
    psMod_ = VK_NULL_HANDLE;
  }
  FL_LOG("[g5-draw] pipeline built vs=%llx ps=%llx",
         static_cast<unsigned long long>(vsAddr),
         static_cast<unsigned long long>(psAddr));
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

bool VulkanDrawRenderer::EnsureUploadStage(size_t bytes) {
  if (stageBuf_ != VK_NULL_HANDLE && stageBytes_ >= bytes) return true;
  if (rt_.vkDeviceWaitIdle(device_) != VK_SUCCESS) return false;
  if (stageBuf_ != VK_NULL_HANDLE) rt_.vkDestroyBuffer(device_, stageBuf_, nullptr);
  if (stageMem_ != VK_NULL_HANDLE) {
    if (stageMap_ != nullptr) rt_.vkUnmapMemory(device_, stageMem_);
    rt_.vkFreeMemory(device_, stageMem_, nullptr);
  }
  stageBuf_ = VK_NULL_HANDLE;
  stageMem_ = VK_NULL_HANDLE;
  stageMap_ = nullptr;
  stageBytes_ = 0;
  if (!AllocBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                   &stageBuf_, &stageMem_, &stageMap_)) return false;
  stageBytes_ = bytes;
  return true;
}

bool VulkanDrawRenderer::EnsureObjects(int width, int height, VkFormat format) {
  // G12-451: per-(w,h,format) object-set pool. The engine alternates
  // render-target formats per draw (observed B8G8R8A8_UNORM <->
  // R16G16B16A16_SFLOAT inside one frame); the old single-set code
  // destroyed and reallocated every image/fb/buffer/pipeline per flip
  // (911 pipeline rebuilds + thousands of image allocs per boot).
  if (fb_ != VK_NULL_HANDLE && objWidth_ == width &&
      objHeight_ == height && passFormat_ == format) {
    return true;
  }
  // G12-498: every rebuild below destroys objects the open batch's
  // recorded commands still reference (objPool eviction, frame
  // image, stage/read scratch) - the queue must drain first, or the
  // device is lost (measured: bound-VkImage-destroyed VUIDs).
  FlushChainBatch();
  if (!EnsureRenderPass(format)) return false;

  MainObjSet* act = [&]() -> MainObjSet* {
    for (auto& s : objPool_) {
      if (s.width == width && s.height == height && s.format == format)
        return &s;
    }
    if (objPool_.size() >= 24) {
      // LRU-free simple policy: evict the oldest set. Idle first: an
      // in-flight submit may still reference its image/fb. (G12-498:
      // was 4 - the menu loop alternates >4 (w,h,format) combos, so
      // the old cap evicted dozens of times per flip, each with a
      // full device wait.)
      rt_.vkDeviceWaitIdle(device_);
      DestroyObjSet(objPool_.front());
      objPool_.erase(objPool_.begin());
    }
    MainObjSet s{};
    s.width = width;
    s.height = height;
    s.format = format;
    const size_t bgraBytes =
        static_cast<size_t>(width) * height * 4;
    const size_t colorBytes = format == VK_FORMAT_R16G16B16A16_SFLOAT
                                  ? bgraBytes * 2 : bgraBytes;
    if (!AllocImage(width, height, format,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                    &s.img, &s.mem)) {
      FL_LOG("[g5-draw] color image FAILED");
      DestroyObjSet(s);
      return nullptr;
    }
    VkImageViewCreateInfo cvi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    cvi.image = s.img;
    cvi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    cvi.format = format;
    cvi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (rt_.vkCreateImageView(device_, &cvi, nullptr, &s.view) !=
        VK_SUCCESS) {
      DestroyObjSet(s);
      return nullptr;
    }
    // The view must outlive fb (a framebuffer's attachments stay valid
    // for as long as it is used - E112).
    VkFramebufferCreateInfo fbi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fbi.renderPass = pass_;
    fbi.attachmentCount = 1;
    fbi.pAttachments = &s.view;
    fbi.width = width;
    fbi.height = height;
    fbi.layers = 1;
    if (rt_.vkCreateFramebuffer(device_, &fbi, nullptr, &s.fb) !=
        VK_SUCCESS) {
      DestroyObjSet(s);
      return nullptr;
    }
    (void)bgraBytes;
    (void)colorBytes;
    objPool_.push_back(s);
    return &objPool_.back();
  }();
  if (act == nullptr || act->fb == VK_NULL_HANDLE) return false;

  // Activate the set.
  fb_ = act->fb;
  colorImage_ = act->img;
  colorMem_ = act->mem;
  colorView_ = act->view;

  // Shared scratch: frame upload image + stage/read buffers - keyed by
  // size only, grow on demand (never shrinks).
  const size_t bgraBytes = static_cast<size_t>(width) * height * 4;
  const size_t colorBytes = (format == VK_FORMAT_R16G16B16A16_SFLOAT || format == VK_FORMAT_R16G16B16A16_UNORM)
                                ? bgraBytes * 2 : bgraBytes;
  if (frameImage_ == VK_NULL_HANDLE || frameW_ != width ||
      frameH_ != height) {
    rt_.vkDeviceWaitIdle(device_);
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
    frameW_ = width;
    frameH_ = height;
  }
  if (!EnsureUploadStage(bgraBytes)) return false;
  if (readBuf_ == VK_NULL_HANDLE || readBytes_ < colorBytes) {
    rt_.vkDeviceWaitIdle(device_);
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
    if (!AllocBuffer(colorBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     &readBuf_, &readMem_, &readMap_,
                     VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) {
      return false;
    }
    readBytes_ = colorBytes;
  }
  objWidth_ = width;
  objHeight_ = height;
  return true;
}

void VulkanDrawRenderer::DestroyObjSet(MainObjSet& s) {
  if (fb_ == s.fb) fb_ = VK_NULL_HANDLE;
  if (colorView_ == s.view) colorView_ = VK_NULL_HANDLE;
  if (colorImage_ == s.img) colorImage_ = VK_NULL_HANDLE;
  if (colorMem_ == s.mem) colorMem_ = VK_NULL_HANDLE;
  if (s.fb != VK_NULL_HANDLE) rt_.vkDestroyFramebuffer(device_, s.fb, nullptr);
  if (s.view != VK_NULL_HANDLE)
    rt_.vkDestroyImageView(device_, s.view, nullptr);
  if (s.img != VK_NULL_HANDLE) rt_.vkDestroyImage(device_, s.img, nullptr);
  if (s.mem != VK_NULL_HANDLE) rt_.vkFreeMemory(device_, s.mem, nullptr);
  s = {};
}

}  // namespace fl::gpu
