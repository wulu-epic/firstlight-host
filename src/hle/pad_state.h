#pragma once
// Pad service state: handles, injectable input state (the host-input
// backend drives SetState later), lightbar and vibration sinks.
#include <cstdint>
#include <map>

#include "hle/pad_types.h"

namespace fl::hle {

class PadService {
  public:
    // Open/close: handles are small positive ints (strict resolution,
    // like the sync objects).
    int32_t Open(int32_t userId);
    int32_t Close(int32_t handle);
    bool IsValid(int32_t handle) const;

    // Input state: ReadState writes the current state (neutral default:
    // sticks centered, nothing pressed, connected).
    void SetState(int32_t handle, const GuestPadData& data);
    int32_t ReadState(int32_t handle, GuestPadData* out);
    int32_t GetControllerInformation(int32_t handle, GuestPadInformation* out);

    int32_t SetLightBar(int32_t handle, const GuestPadColor& color);
    int32_t SetVibration(int32_t handle, const GuestPadVibeParam& vibe);
    GuestPadColor LightBar(int32_t handle) const;
    GuestPadVibeParam Vibration(int32_t handle) const;

  private:
    struct Pad {
        GuestPadData data{};
        GuestPadColor lightbar{};
        GuestPadVibeParam vibe{};
        uint64_t ticks = 0;
    };
    std::map<int32_t, Pad> pads_;
    int32_t nextHandle_ = 1;
};

// Process-wide pad service (bring-up; instance injection later).
PadService& GlobalPadService();

}  // namespace fl::hle
