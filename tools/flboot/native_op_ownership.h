#pragma once
#include <array>
#include <cstdint>
#include <mutex>

namespace fl::opdeliver {
template <class Next>
bool NativeQueueContains(uint64_t head, uint64_t request, Next next) {
    for (unsigned n = 0; head && n < 1024; ++n) {
        if (head == request) return true;
        const uint64_t following = next(head);
        if (following == head) return false;
        head = following;
    }
    return false;
}
constexpr bool HasValidMovieRelease(uint64_t vtable, uint64_t release) {
    return vtable > 0x10000ull && release > 0x10000ull;
}
constexpr bool CanAdvanceUnboundWorkload(uint32_t fsm, uint64_t bound) {
    return fsm != 2 || bound != 0;
}
constexpr bool CanAdvanceWorkload(uint32_t fsm, uint64_t node, uint64_t child, uint64_t asset) {
    return fsm != 7 || (node != 0 && (child != 0 || asset != 0));
}
constexpr uint64_t NativeSessionMutex(uint64_t session) { return session - 0x10; }
constexpr bool NativeMayPump(uint32_t phase) { return phase != 0xffffffffu && phase >= 2; }
constexpr bool NativeOpSettled(uint32_t phase, uint32_t error) {
    return error != 0 || (phase != 0xffffffffu && phase >= 7);
}
class NativeOpOwnership {
public:
    bool IsOwned(uint64_t op) {
        if (!op) return false;
        std::lock_guard lock(mutex_);
        for (uint64_t seen : ops_) if (seen == op) return true;
        return false;
    }
    void Release(uint64_t op) {
        if (!op) return;
        std::lock_guard lock(mutex_);
        for (uint64_t& seen : ops_) if (seen == op) { seen = 0; return; }
    }
    bool TryClaim(uint64_t op) {
        if (!op) return false;
        std::lock_guard lock(mutex_);
        for (uint64_t seen : ops_) if (seen == op) return false;
        for (uint64_t& seen : ops_) if (!seen) { seen = op; return true; }
        return false;
    }
private:
    std::mutex mutex_;
    std::array<uint64_t, 16> ops_{};
};
inline bool MayForceBlockDrain(NativeOpOwnership& ownership, uint64_t op) {
    return !ownership.IsOwned(op);
}
}  // namespace fl::opdeliver
