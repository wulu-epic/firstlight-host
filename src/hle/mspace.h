#pragma once
// Guest heap arena behind the sceLibcMspace* family. The game's main heap
// is an mspace over a caller-provided region (call-site verified from the
// real-eboot smoke: sceLibcMspaceCreate(name, base, size, opt) and
// sceLibcMspaceMemalign(mspace, align, size)). First-fit free list with
// header splitting and boundary coalescing (dlmalloc-lite).
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace fl::hle {

class Mspace {
public:
    Mspace(uint8_t* base, size_t size);

    void* Memalign(size_t alignment, size_t size);
    void* Realign(void* ptr, size_t size, size_t alignment);
    void Free(void* ptr);
    size_t UsableSize(const void* ptr) const;
    size_t Capacity() const { return size_; }
    size_t InUse() const;
    // Largest free block payload (fragmentation indicator for failure
    // diagnostics: 264 B can fail against either full OR shattered).
    size_t LargestFree() const;

private:
    struct Block;  // internal header

    Block* FindFit(size_t payload, size_t alignment) const;
    void InsertFree(Block* b);
    // Must update freeList_ when b is the head: a stale head entry leaves
    // the LIVE block in the free list (session 28d - FindFit then splits
    // live memory and the arena leaks until small allocs fail).
    void UnlinkFree(Block* b);

    uint8_t* base_;
    size_t size_;
    mutable std::mutex m_;
    Block* freeList_ = nullptr;
};

// Opaque handle table: handles are host Mspace* values handed to the guest.
Mspace* CreateMspace(void* base, size_t size);
Mspace* LookupMspace(void* handle);

}  // namespace fl::hle
