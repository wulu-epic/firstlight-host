#pragma once

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "gpu/command_sink.h"

namespace fl::gpu {

struct ComputeDispatchPlan {
    uint64_t programAddress = 0;
    std::array<uint32_t, 3> groups{};
    std::array<uint32_t, 3> localSize{};
    std::array<uint32_t, 2> resources{};
    std::array<uint32_t, 16> userData{};
    uint32_t initiator = 0;
};

inline constexpr uint64_t kTitleLightingCs = 0x16dadc800ull;

struct OrderedLightingDispatch {
    size_t followingDraw;
    ComputeDispatchPlan plan;
};

class ComputeRegisterState {
public:
    std::optional<ComputeDispatchPlan> Packet(const Pm4Packet& packet);

private:
    std::array<uint32_t, 2> program_{};
    ComputeDispatchPlan state_{};
};

bool UiComputeExecutionEnabled();
bool UiComputeContinuousReplay();
void RunUiComputeProgram(const ComputeDispatchPlan& plan);
bool IsTitleSkinDispatch(const ComputeDispatchPlan& plan);
bool RunTitleSkinDispatch(const ComputeDispatchPlan& plan);
class VulkanDrawRenderer;
bool RunTitleLightingProgram(const ComputeDispatchPlan& plan, VulkanDrawRenderer& renderer);
void RunUiComputeQueuePacket(const Pm4Packet& packet);
struct DrawPlan;
inline constexpr uint32_t kUiQuadProbeTarget = 0xff000001u;
struct UiQuadProbe {
    uint32_t dword;
    std::vector<uint32_t> pixelModule;
};
struct SceneMaterial;
struct UiQuadDraw {
    std::vector<std::array<uint32_t, 4>> texels;
    std::vector<uint32_t> vertexModule;
    std::vector<uint32_t> pixelModule;
    std::vector<UiQuadProbe> probes;
    std::vector<uint8_t> linearTexture;
    std::shared_ptr<const SceneMaterial> sceneMaterial;
};
UiQuadDraw PrepareUiQuadDraw(const DrawPlan& plan, std::span<const uint32_t, 4> args);
bool IsUiGlyphDraw(const DrawPlan& plan);
UiQuadDraw PrepareUiGlyphDraw(const DrawPlan& plan);
constexpr uint64_t kUiGlyphPs = 0x16da89000ull;
class VulkanDrawRenderer;
bool SubmitUiQuadDraw(VulkanDrawRenderer& renderer, const DrawPlan& plan, UiQuadDraw quad);
bool RenderIndexedUi(VulkanDrawRenderer& renderer, const DrawPlan& plan);
void TraceIndexedUi(const DrawPlan& plan);
bool RenderTitleMrt1(VulkanDrawRenderer& renderer, const DrawPlan& plan, bool loadPreviousColor,
                     bool& depthWritten, bool& sceneColorWritten);
bool RenderLargeTitleMesh(VulkanDrawRenderer& renderer, const DrawPlan& plan,
                         std::array<bool, 5>& colorWritten, bool& loadDepth, bool& loadStencil);
bool RenderTitleCompositor(VulkanDrawRenderer& renderer, const DrawPlan& plan);
bool RenderTitleDecal(VulkanDrawRenderer& renderer, const DrawPlan& plan);
bool RenderTitleHdrGeometry(VulkanDrawRenderer& renderer, const DrawPlan& plan);
bool RenderTitleActorLighting(VulkanDrawRenderer& renderer, const DrawPlan& plan);
bool RenderTitleDepthCopy(VulkanDrawRenderer& renderer, const DrawPlan& plan);
bool IsTitleWorldShadowDraw(const DrawPlan& plan);
inline constexpr uint64_t TitleLayerPage(uint32_t page, uint32_t layer) {
    return (uint64_t{layer} << 32) | page;
}
bool RenderTitleShadow(VulkanDrawRenderer& renderer, const DrawPlan& plan, uint64_t& previousPage);
bool RenderTitleMaskDepth(VulkanDrawRenderer& renderer, const DrawPlan& plan);
std::vector<uint8_t> DetileBcAtlas(std::span<const uint8_t> tiled, uint32_t width,
                                   uint32_t height, uint32_t blockSize);
constexpr uint64_t kTitleMrt1Ps = 0x160001c00ull;

}  // namespace fl::gpu
