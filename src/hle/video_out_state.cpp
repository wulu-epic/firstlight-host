#include "hle/video_out_state.h"

#include <cstring>

#include "base/log.h"

namespace fl::hle {

int32_t VideoOutService::Open(int32_t /*userId*/, int32_t /*busType*/) {
    const int32_t handle = nextHandle_++;
    ports_.emplace(handle, Port{});
    return handle;
}

int32_t VideoOutService::Close(int32_t handle) {
    return ports_.erase(handle) == 1 ? 0 : -1;
}

bool VideoOutService::IsValid(int32_t handle) const {
    return ports_.find(handle) != ports_.end();
}

int32_t VideoOutService::RegisterBuffers(int32_t handle, int32_t startIndex,
                                         void* const* addresses, int32_t count) {
    auto it = ports_.find(handle);
    if (it == ports_.end() || addresses == nullptr || count < 0) return -1;
    auto& buffers = it->second.buffers;
    if (buffers.size() < static_cast<size_t>(startIndex) + count) {
        buffers.resize(static_cast<size_t>(startIndex) + count, nullptr);
    }
    for (int32_t i = 0; i < count; ++i) {
        buffers[static_cast<size_t>(startIndex + i)] = addresses[i];
        // G12-201: the display-bound draw route needs the registered
        // buffers' pages - the plans' MRT pages are 256B-page form,
        // so log the same form here (bounded to the first per slot).
        static bool logged[16] = {};
        const int slot = startIndex + i;
        if (slot < 16 && !logged[slot]) {
            logged[slot] = true;
            FL_LOG("[g12-vout] register handle=%d idx=%d page=%llx",
                   handle, slot,
                   static_cast<unsigned long long>(
                       reinterpret_cast<uintptr_t>(addresses[i]) >> 8));
        }
    }
    return 0;
}

int32_t VideoOutService::UnregisterBuffers(int32_t handle, int32_t startIndex) {
    auto it = ports_.find(handle);
    if (it == ports_.end() || startIndex < 0) return -1;
    auto& buffers = it->second.buffers;
    if (static_cast<size_t>(startIndex) < buffers.size()) {
        buffers[static_cast<size_t>(startIndex)] = nullptr;
    }
    return 0;
}

int32_t VideoOutService::SetFlipRate(int32_t handle, int32_t rate) {
    auto it = ports_.find(handle);
    if (it == ports_.end()) return -1;
    it->second.flipRate = rate;
    return 0;
}

int32_t VideoOutService::SubmitFlip(int32_t handle, int32_t bufferIndex) {
    auto it = ports_.find(handle);
    if (it == ports_.end()) return -1;
    it->second.flips += 1;
    it->second.currentBuffer = bufferIndex;
    return 0;
}

int32_t VideoOutService::GetFlipStatus(int32_t handle, GuestFlipStatus* out) {
    auto it = ports_.find(handle);
    if (it == ports_.end() || out == nullptr) return -1;
    std::memset(out, 0, sizeof(*out));
    out->num = it->second.flips;  // completed flips (submit == done, ADR-019)
    out->currentBuffer = it->second.currentBuffer;
    return 0;
}

int32_t VideoOutService::IsFlipPending(int32_t handle) const {
    return ports_.find(handle) == ports_.end() ? -1 : 0;
}

const std::vector<void*>& VideoOutService::Buffers(int32_t handle) const {
    auto it = ports_.find(handle);
    return it == ports_.end() ? empty_ : it->second.buffers;
}

VideoOutService& GlobalVideoOutService() {
    static VideoOutService service;
    return service;
}

}  // namespace fl::hle
