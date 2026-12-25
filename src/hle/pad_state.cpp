#include "hle/pad_state.h"

#include <cstring>

#include "host/pad_keyboard.h"

namespace fl::hle {

int32_t PadService::Open(int32_t /*userId*/) {
    const int32_t handle = nextHandle_++;
    Pad p;
    // Neutral state: sticks centered (128), nothing pressed, connected.
    std::memset(&p.data, 0, sizeof(p.data));
    p.data.leftStick = {128, 128};
    p.data.rightStick = {128, 128};
    p.data.connected = 1;
    p.data.connectedCount = 1;
    p.data.orientation.w = 1.0f;
    pads_.emplace(handle, p);
    return handle;
}

int32_t PadService::Close(int32_t handle) {
    return pads_.erase(handle) == 1 ? 0 : -1;
}

bool PadService::IsValid(int32_t handle) const {
    return pads_.find(handle) != pads_.end();
}

void PadService::SetState(int32_t handle, const GuestPadData& data) {
    auto it = pads_.find(handle);
    if (it == pads_.end()) return;
    it->second.data = data;
}

int32_t PadService::ReadState(int32_t handle, GuestPadData* out) {
    auto it = pads_.find(handle);
    if (it == pads_.end() || out == nullptr) return -1;
    *out = it->second.data;
    out->buttons |= fl::host::KeyboardPadButtons();
    out->timestamp = ++it->second.ticks;
    return 0;
}

int32_t PadService::GetControllerInformation(int32_t handle,
                                             GuestPadInformation* out) {
    auto it = pads_.find(handle);
    if (it == pads_.end() || out == nullptr) return -1;
    std::memset(out, 0, sizeof(*out));
    out->connected = 1;
    out->deviceClass = 0;       // ORBIS_PAD_DEVICE_CLASS_PAD
    out->connectionType = 0;    // ORBIS_PAD_CONNECTION_TYPE_STANDARD
    out->count = 1;
    out->touchResolutionX = 1920;  // DS4 touchpad
    out->touchResolutionY = 942;
    return 0;
}

int32_t PadService::SetLightBar(int32_t handle, const GuestPadColor& color) {
    auto it = pads_.find(handle);
    if (it == pads_.end()) return -1;
    it->second.lightbar = color;
    return 0;
}

int32_t PadService::SetVibration(int32_t handle, const GuestPadVibeParam& vibe) {
    auto it = pads_.find(handle);
    if (it == pads_.end()) return -1;
    it->second.vibe = vibe;
    return 0;
}

GuestPadColor PadService::LightBar(int32_t handle) const {
    auto it = pads_.find(handle);
    return it == pads_.end() ? GuestPadColor{} : it->second.lightbar;
}

GuestPadVibeParam PadService::Vibration(int32_t handle) const {
    auto it = pads_.find(handle);
    return it == pads_.end() ? GuestPadVibeParam{} : it->second.vibe;
}

PadService& GlobalPadService() {
    static PadService service;
    return service;
}

}  // namespace fl::hle
