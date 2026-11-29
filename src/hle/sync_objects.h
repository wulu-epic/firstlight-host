#pragma once
// Host-backed libkernel synchronization objects (P2.3). Semaphores and
// event flags are opaque pointers to the game; the semantics follow the
// Orbis kernel (OpenOrbis libkernel.h signatures, GPL-3.0).
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>

namespace fl::hle {

class Sema {
  public:
    Sema(std::string name, int32_t initCount, int32_t maxCount)
        : name_(std::move(name)), count_(initCount), maxCount_(maxCount) {}

    // Blocks until `need` units are available (timeoutUs == nullptr: forever).
    // Returns 0 or kErrorEtimedout / kErrorEinval.
    uint32_t Wait(int32_t need, const uint32_t* timeoutUs);
    uint32_t Signal(int32_t count);
    int32_t Count() const;

  private:
    const std::string name_;
    std::mutex m_;
    std::condition_variable cv_;
    int32_t count_;
    int32_t maxCount_;
};

class EventFlag {
  public:
    static constexpr uint32_t kWaitAnd = 0x01;
    static constexpr uint32_t kWaitOr = 0x02;
    static constexpr uint32_t kClearAll = 0x10;
    static constexpr uint32_t kClearPat = 0x20;

    explicit EventFlag(std::string name, uint64_t initPattern)
        : name_(std::move(name)), pattern_(initPattern) {}

    // mode: AND/OR + optional CLEAR_ALL/CLEAR_PAT. result gets the matched
    // pattern. Returns 0 or kErrorEtimedout / kErrorEinval.
    uint32_t Wait(uint64_t pattern, uint32_t mode, uint64_t* result,
                  const uint32_t* timeoutUs);
    uint32_t Set(uint64_t bits);
    uint64_t Pattern() const;

  private:
    const std::string name_;
    std::mutex m_;
    std::condition_variable cv_;
    uint64_t pattern_;
};

}  // namespace fl::hle
