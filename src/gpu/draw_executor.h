// G5 slice 2: the frame-executor seam. The decoded PM4 stream feeds a
// STATE MODEL (the user-data slots, the sampled surface, the display
// base) plus one DrawPlan per DRAW_INDEX_AUTO - the state snapshot at
// the draw moment. The Vulkan executor plugs into this model (the
// instant-GPU counter executor runs BESIDE it, unchanged).
//
// Register laws (E-G5.1/E-G5.2/E-G5.4, all live-measured):
//   SET_SH_REG      rel+0x2C00 = absolute SH reg. PS user data =
//   rel 0x00..0x07, VS user data = rel 0x40..0x47, the display-base
//   law = rel 0x318 (0x2F18). Values that name a surface are in
//   256B-page form (addr >> 8).
//   SET_CONTEXT_REG rel+0xA000 = absolute context reg. Rel 0x0C
//   carries the sampled surface base (the decoder frame) in page
//   form. Rel 0x318 = CB_COLOR0_BASE (the MRT base, page form).
//   DRAW_INDEX_AUTO (0x2D): payload {index_count, draw_initiator=2}.
// Synthetic fixtures only (ADR-005) - the laws above are the fixture's
// shape source, no game data.
#ifndef FL_GPU_DRAW_EXECUTOR_H_
#define FL_GPU_DRAW_EXECUTOR_H_

#include <cstdint>
#include <vector>

#include "gpu/command_sink.h"

namespace fl::gpu {

struct DrawPlan {
    uint32_t vertexCount = 0;
    uint32_t drawInitiator = 0;
    uint32_t userDataPs[8] = {};   // SH rel 0x00..0x07 at draw time
    uint32_t userDataVs[8] = {};   // SH rel 0x40..0x47 at draw time
    uint32_t sampledSurfacePage = 0;  // CTX rel 0x0C (the YUV frame)
    uint32_t mrtBasePage = 0;         // CTX rel 0x318 (CB_COLOR0_BASE)
    uint32_t displayBasePage = 0;     // SH rel 0x318 (0x2F18 law)
    uint32_t indexType = 0;           // INDEX_TYPE payload (0 = none)
};

class FrameExecutor : public ICommandSink {
  public:
    void Packet(const Pm4Packet& packet) override;
    void Reset();

    const std::vector<DrawPlan>& plans() const { return plans_; }
    // The live state (not a draw snapshot) - the descriptors' current
    // values, for the executor's Vulkan side to read at draw time.
    const DrawPlan& state() const { return state_; }

  private:
    DrawPlan state_{};
    std::vector<DrawPlan> plans_;
};

}  // namespace fl::gpu

#endif  // FL_GPU_DRAW_EXECUTOR_H_
