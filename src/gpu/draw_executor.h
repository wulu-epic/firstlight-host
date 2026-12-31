// G5 slice 2: the frame-executor seam. The decoded PM4 stream feeds a
// STATE MODEL (the user-data slots, the sampled surface, the MRT base)
// plus one DrawPlan per supported draw packet - the state snapshot at
// the draw moment. The Vulkan executor plugs into this model (the
// instant-GPU counter executor runs BESIDE it, unchanged).
//
// Register laws (E127, the AMD PM4 opcode table + the gfx8 SPI map,
// cross-checked against shadPS4's AmdGpu::PM4ItOpcode and SetShReg
// call sites; replaces the E-G5.1/E-G5.2 laws that measured through
// the swapped 0x69/0x76 map):
//   SET_SH_REG (0x76) rel+0x2C00 = absolute SH reg. PS user data =
//   rel 0x0C..0x1B (ud_PS_0..15; ud 0..3 = the T#, 4..7 = the S#),
//   VS user data = rel 0x4C..0x5B (ud_VS_0..3 = the V#). PGM_LO_VS =
//   rel 0x48, PGM_LO_PS = rel 0x08. Values that name a surface are
//   in 256B-page form (addr >> 8).
//   SET_CONTEXT_REG (0x69) rel+0xA000 = absolute context reg. Rel
//   0x318 = CB_COLOR0_BASE (the MRT base, page form).
//   The sampled surface = ud_PS_0 (SH rel 0x0C), the T# base.
//   DRAW_INDEX_AUTO (0x2D): payload {index_count, draw_initiator=2}.
// Synthetic fixtures only (ADR-005) - the laws above are the fixture's
// shape source, no game data.
#ifndef FL_GPU_DRAW_EXECUTOR_H_
#define FL_GPU_DRAW_EXECUTOR_H_

#include <cstdint>
#include <vector>

#include "gpu/command_sink.h"
#include "gpu/compute_packet_trace.h"

namespace fl::gpu {

enum class DrawKind { Auto, Indexed, Indirect };

struct ColorBufferLayout {
    uint32_t pitch = 0;
    uint32_t slice = 0;
    uint32_t view = 0;
    uint32_t info = 0;
    uint32_t attrib = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct DrawPlan {
    DrawKind kind = DrawKind::Auto;
    uint64_t vsProgramAddress = 0;
    uint64_t psProgramAddress = 0;
    uint64_t indexAddress = 0;
    uint64_t indirectArgumentsAddress = 0;
    uint32_t vertexCount = 0;
    uint32_t maxIndexCount = 0;
    uint32_t drawInitiator = 0;
    uint32_t indirectBaseVertexSgpr = 0;
    uint32_t indirectStartInstanceSgpr = 0;
    uint32_t userDataPs[16] = {};  // SH rel 0x0C..0x1B at draw time
    uint32_t userDataVs[16] = {};  // SH rel 0x4C..0x5B at draw time
    uint32_t psInputControl[8] = {};  // CTX rel 0x191..0x198
    uint32_t psInputControlMask = 0;
    uint32_t psInputAddress = 0;    // SPI_PS_INPUT_ADDR
    uint32_t sampledSurfacePage = 0;  // ud_PS_0 (the T# base, page form)
    uint32_t vsRsrc1 = 0;  // SH rel 0x4A (SPI_SHADER_PGM_RSRC1_VS)
    uint32_t psRsrc1 = 0;  // SH rel 0x0A (SPI_SHADER_PGM_RSRC1_PS)
    uint32_t mrtBasePage = 0;         // CTX rel 0x318 (CB_COLOR0_BASE)
    ColorBufferLayout color0;        // CTX rel 0x319..0x31d
    uint32_t mrt1BasePage = 0;        // CTX rel 0x327 (CB_COLOR1_BASE)
    ColorBufferLayout color1;        // CTX rel 0x328..0x32c
    uint32_t sceneColorPages[3] = {};  // CB_COLOR2_BASE through CB_COLOR4_BASE
    uint32_t color2Info = 0;
    uint32_t color3Info = 0;
    uint32_t color4Info = 0;
    uint32_t color5BasePage = 0;
    uint32_t color5Info = 0;
    uint32_t blendControl5 = 0;
    uint32_t blendControl2 = 0;
    uint32_t blendControl3 = 0;
    uint32_t blendControl4 = 0;
    uint32_t colorTargetMask = 0;    // CTX rel 0x08e (CB_TARGET_MASK)
    uint32_t colorExportTarget = 0;  // Selected output for an isolated host draw
    uint32_t blendControl1 = 0;     // CTX rel 0x1e1
    uint32_t primitiveType = 0;     // UCONFIG rel 0x242
    uint32_t rasterModeControl = 0;
    uint32_t clipControl = 0;
    uint32_t blendControl = 0;      // CTX rel 0x1e0
    uint32_t indexType = 0;           // INDEX_TYPE payload (0 = uint16)
    uint32_t depthWritePage = 0;
    uint32_t depthReadPage = 0;
    uint32_t depthView = 0;
    uint32_t depthInfo = 0;
    uint32_t depthControl = 0;
    uint32_t depthRenderControl = 0;
    uint32_t depthClear = 0;
    uint32_t stencilReadPage = 0;
    uint32_t stencilWritePage = 0;
    uint32_t stencilControl = 0;
    uint32_t stencilReferenceMask = 0;
};

// A title-chain pass: a fullscreen fan/triangle writing a display-
// sized target with both programs set. The predicate is the filter
// the chain renderer executes in plan order (G7, the composite chain
// ebd700/ec5680/ecd600 ping-pong).
bool IsTitleChainPass(const DrawPlan& plan);

// An atlas draw: a 4-vertex triangle strip rendering a small UI-atlas
// target (the observed mip chain 64x64..8x8; the BC-texture PS pairs
// with the atlas VS). Pairs with RouteChainPass's kAtlas class.
bool IsTitleAtlasPass(const DrawPlan& plan);

// An upstream producer pass (investigation 12, G12-104): a triangle-
// list draw at a sub-display extent (the 960x540 / 480x270 HDR chain)
// with both programs set. Routes fail closed; only measured program
// identities execute.
bool IsTitleProducerPass(const DrawPlan& plan);

class FrameExecutor : public ICommandSink {
  public:
    void Packet(const Pm4Packet& packet) override;
    void Reset();

    const std::vector<DrawPlan>& plans() const { return plans_; }
    std::span<const OrderedLightingDispatch> lightingDispatches() const { return lightingDispatches_; }
    // The live state (not a draw snapshot) - the descriptors' current
    // values, for the executor's Vulkan side to read at draw time.
    const DrawPlan& state() const { return state_; }

  private:
    DrawPlan state_{};
    uint64_t indirectBaseAddress_ = 0;
    bool expectColorExtent_ = false;
    bool expectColor1Extent_ = false;
    ComputePacketTrace computeTrace_;
    ComputeRegisterState computeDispatch_;
    std::vector<DrawPlan> plans_;
    std::vector<OrderedLightingDispatch> lightingDispatches_;
};

}  // namespace fl::gpu

#endif  // FL_GPU_DRAW_EXECUTOR_H_
