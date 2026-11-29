#pragma once
// Host-backed kernel event queue (P2.3): handle table + user events.
// OrbisKernelEqueue is a u64 handle; events are BSD kevent-shaped
// (32 bytes on x64, docs/formats.md).
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace fl::hle {

// The kevent layout the guest reads (ident/filter/flags/fflags/data/udata).
struct GuestEvent {
    uint64_t ident = 0;
    int16_t filter = 0;
    uint16_t flags = 0;
    uint32_t fflags = 0;
    int64_t data = 0;
    void* udata = nullptr;
};
static_assert(sizeof(GuestEvent) == 32, "kevent is 32 bytes on x64");

constexpr int16_t kEvfiltUser = -11;

class Equeue {
  public:
    // User events (sceKernelAddUserEvent / Edge / Trigger / Delete).
    // Level semantics: a triggered event keeps reporting until deleted;
    // Edge events auto-clear when reported.
    uint32_t AddUserEvent(int id, bool edge);
    uint32_t DeleteUserEvent(int id);
    uint32_t TriggerUserEvent(int id, void* udata);
    // Waits for any triggered event; fills up to maxOut. timeoutUs == nullptr:
    // forever. Returns 0 (>= 1 written) or kErrorEtimedout.
    uint32_t Wait(GuestEvent* out, int32_t maxOut, int32_t* numOut,
                  const uint32_t* timeoutUs);
    size_t UserEventCount() const;

  private:
    struct UserEvent {
        int id = 0;
        bool edge = false;
        bool triggered = false;
        void* udata = nullptr;
    };
    mutable std::mutex m_;
    std::condition_variable cv_;
    std::vector<UserEvent> users_;
};

// Process-wide handle table for equeues.
uint64_t EqueueCreate(Equeue** out);
Equeue* EqueueLookup(uint64_t handle);
bool EqueueDestroy(uint64_t handle);

}  // namespace fl::hle
