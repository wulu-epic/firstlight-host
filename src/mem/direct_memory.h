#pragma once
// Direct-memory pool (P2.5): a first-fit offset allocator over the game's
// "direct memory" (the GPU-visible pool). Offsets are what the kernel
// returns; mapping brings them into the guest address space.
#include <cstdint>
#include <mutex>
#include <vector>

namespace fl::mem {

class AddressSpace;

class DirectMemory {
  public:
    // The pool is [0, poolBytes). Default matches a base console budget.
    static constexpr uint64_t kPoolBytes = 4ull << 30;

    DirectMemory() : poolBytes_(kPoolBytes) {}
    explicit DirectMemory(uint64_t poolBytes) : poolBytes_(poolBytes) {}

    uint64_t PoolSize() const { return poolBytes_; }

    // First-fit allocation inside [start, end) with alignment. Returns 0 on
    // success and writes the offset; kErrorEinval/kErrorEnomem on failure.
    uint32_t Allocate(uint64_t start, uint64_t end, uint64_t len, uint64_t alignment,
                      uint64_t* offset);
    uint32_t Release(uint64_t offset, uint64_t len);

    // True when [offset, offset+len) is fully allocated.
    bool IsAllocated(uint64_t offset, uint64_t len) const;

    // Maps allocated offset range into `as` at (mapBase + offset), writing
    // the chosen guest vaddr to *addr.
    uint32_t Map(AddressSpace& as, uint64_t mapBase, void** addr, uint64_t len,
                 uint64_t offset);

  private:
    struct Block {
        uint64_t offset = 0;
        uint64_t len = 0;
    };
    bool OverlapsAny(uint64_t offset, uint64_t len) const;

    const uint64_t poolBytes_;
    mutable std::mutex m_;
    std::vector<Block> used_;
};

}  // namespace fl::mem
