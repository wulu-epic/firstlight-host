#include "hle/sync_objects.h"

#include <chrono>
#include <functional>

#include "hle/kernel_errors.h"

namespace fl::hle {
namespace {

uint32_t WaitOn(std::condition_variable& cv, std::unique_lock<std::mutex>& lk,
                const uint32_t* timeoutUs, const std::function<bool()>& ready) {
    if (timeoutUs == nullptr) {
        cv.wait(lk, ready);
        return 0;
    }
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::microseconds(*timeoutUs);
    return cv.wait_until(lk, deadline, ready) ? 0 : kErrorEtimedout;
}

}  // namespace

uint32_t Sema::Wait(int32_t need, const uint32_t* timeoutUs) {
    if (need <= 0) return kErrorEinval;
    std::unique_lock<std::mutex> lk(m_);
    const uint32_t r = WaitOn(cv_, lk, timeoutUs, [&] { return count_ >= need; });
    if (r != 0) return r;
    count_ -= need;  // still under the lock after reacquire
    return 0;
}

uint32_t Sema::Signal(int32_t count) {
    if (count <= 0) return kErrorEinval;
    std::unique_lock<std::mutex> lk(m_);
    if (count_ + count > maxCount_) return kErrorEinval;
    count_ += count;
    lk.unlock();
    cv_.notify_all();
    return 0;
}

int32_t Sema::Count() const { return count_; }

uint32_t EventFlag::Wait(uint64_t pattern, uint32_t mode, uint64_t* result,
                         const uint32_t* timeoutUs) {
    // G7-53: result == nullptr is LEGAL on Orbis (the engine's AkEvent
    // path waits with (ef, 1, 0x12, NULL, NULL) - Tier B decode at
    // FUN_008dfcf0 0x8dfdbf..0x8dfdc9). The old EINVAL early-return
    // broke every AkEvent wait; the late completions then wrote their
    // status into RECYCLED stack slots (the whole G7 death family).
    const bool andMode = (mode & kWaitAnd) != 0;
    const bool orMode = (mode & kWaitOr) != 0;
    if (andMode == orMode) return kErrorEinval;  // exactly one of AND/OR
    std::unique_lock<std::mutex> lk(m_);
    const auto ready = [&] {
        return andMode ? ((pattern_ & pattern) == pattern) : ((pattern_ & pattern) != 0);
    };
    const uint32_t r = WaitOn(cv_, lk, timeoutUs, ready);
    if (r != 0) return r;
    const uint64_t matched = pattern_ & pattern;
    if ((mode & kClearAll) != 0) {
        pattern_ = 0;
    } else if ((mode & kClearPat) != 0) {
        pattern_ &= ~pattern;
    }
    if (result != nullptr) *result = matched;
    return 0;
}

uint32_t EventFlag::Set(uint64_t bits) {
    {
        std::lock_guard<std::mutex> lk(m_);
        pattern_ |= bits;
    }
    cv_.notify_all();
    return 0;
}

uint64_t EventFlag::Pattern() const { return pattern_; }

}  // namespace fl::hle
