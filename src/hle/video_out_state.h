#pragma once
// Video-out service state: handles, registered buffers, flip bookkeeping.
// The flip SUBMIT path is Gnm-side (Phase 3); this surface covers setup
// and status queries.
#include <cstdint>
#include <map>
#include <vector>

#include "hle/pad_types.h"

namespace fl::hle {

class VideoOutService {
  public:
    int32_t Open(int32_t userId, int32_t busType);
    int32_t Close(int32_t handle);
    bool IsValid(int32_t handle) const;

    int32_t RegisterBuffers(int32_t handle, int32_t startIndex,
                            void* const* addresses, int32_t count);
    int32_t UnregisterBuffers(int32_t handle, int32_t startIndex);
    int32_t SetFlipRate(int32_t handle, int32_t rate);

    // Flip accounting (instant-GPU model, ADR-019: a flip completes at
    // submit time because the present is synchronous).  SubmitFlip
    // advances the completed-flip count the engine polls via
    // GetFlipStatus - its frame loop waits on that count.
    int32_t SubmitFlip(int32_t handle, int32_t bufferIndex);
    int32_t GetFlipStatus(int32_t handle, GuestFlipStatus* out);
    int32_t IsFlipPending(int32_t handle) const;

    const std::vector<void*>& Buffers(int32_t handle) const;

  private:
    struct Port {
        std::vector<void*> buffers;
        uint64_t flips = 0;
        int32_t flipRate = 0;
        int32_t currentBuffer = -1;
    };
    std::map<int32_t, Port> ports_;
    int32_t nextHandle_ = 1;
    std::vector<void*> empty_;
};

// Process-wide video-out service (bring-up; instance injection later).
VideoOutService& GlobalVideoOutService();

}  // namespace fl::hle
