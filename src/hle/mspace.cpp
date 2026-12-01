#include "hle/mspace.h"

#include <cstring>

#include "base/log.h"

namespace fl::hle {
namespace {

constexpr size_t kHeader = 48;          // == sizeof(Block) (static_assert below)
constexpr size_t kAlign = 16;
constexpr size_t kMinPayload = 32;

size_t RoundUp(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }

}  // namespace

struct Mspace::Block {
    size_t size;        // payload bytes (header excluded)
    bool free;
    Block* prev;        // physical predecessor (nullptr at region start)
    Block* next;        // physical successor (nullptr at region end)
    Block* freePrev;    // free-list links (valid only when free)
    Block* freeNext;
};

Mspace::Mspace(uint8_t* base, size_t size) : base_(base), size_(size) {
    // The header size MUST track the struct: with an undersized kHeader
    // the back-offset shares a slot with freeNext (session 23: a foreign
    // free leaked the back-offset value 0x30 into a free-list link and
    // corrupted the guest heap).
    static_assert(sizeof(Block) == kHeader, "kHeader must equal sizeof(Block)");
    // One free block spanning the region.
    auto* b = reinterpret_cast<Block*>(base_);
    b->size = size_ - kHeader;
    b->free = true;
    b->prev = nullptr;
    b->next = nullptr;
    b->freePrev = nullptr;
    b->freeNext = nullptr;
    freeList_ = b;
}

void Mspace::UnlinkFree(Block* b) {
    if (b->freePrev != nullptr) b->freePrev->freeNext = b->freeNext;
    else freeList_ = b->freeNext;  // b was the head
    if (b->freeNext != nullptr) b->freeNext->freePrev = b->freePrev;
    b->freePrev = b->freeNext = nullptr;
}

void Mspace::InsertFree(Block* b) {
    b->free = true;
    b->freePrev = nullptr;
    b->freeNext = freeList_;
    if (freeList_ != nullptr) freeList_->freePrev = b;
    freeList_ = b;
}

Mspace::Block* Mspace::FindFit(size_t payload, size_t alignment) const {
    Block* b = freeList_;
    while (b != nullptr) {
        const uint8_t* payloadAddr = reinterpret_cast<const uint8_t*>(b) + kHeader;
        const size_t misalign =
            (reinterpret_cast<uintptr_t>(payloadAddr) & (alignment - 1));
        const size_t pad = misalign == 0 ? 0 : alignment - misalign;
        // A small nonzero pad cannot hold its own split block, and leaving
        // it in place would misalign the payload: not a fit.
        const bool padUsable = (pad == 0 || pad >= kHeader + kMinPayload);
        if (padUsable && b->size >= payload + pad) {
            return b;
        }
        b = b->freeNext;
    }
    return nullptr;
}

void* Mspace::Memalign(size_t alignment, size_t size) {
    if (alignment == 0 || (alignment & (alignment - 1)) != 0) return nullptr;
    if (alignment < kAlign) alignment = kAlign;
    if (size < kMinPayload) size = kMinPayload;
    const size_t payload = RoundUp(size, kAlign);

    std::lock_guard<std::mutex> lk(m_);
    // Layout inside a block: [header][flex pad][back-offset(8)][payload].
    // The back-offset (payload - block start) lets Free/UsableSize find the
    // header from ANY alignment; this is what makes 64..4096-aligned
    // allocations work regardless of where free blocks happen to land.
    Block* b = freeList_;
    while (b != nullptr) {
        const uint8_t* regionStart = reinterpret_cast<const uint8_t*>(b) + kHeader + 8;
        const uintptr_t aligned =
            (reinterpret_cast<uintptr_t>(regionStart) + alignment - 1) & ~(uintptr_t)(alignment - 1);
        const size_t back = aligned - reinterpret_cast<uintptr_t>(b);
        if (b->size + kHeader >= back + payload) break;
        b = b->freeNext;
    }
    if (b == nullptr) return nullptr;
    UnlinkFree(b);

    const uint8_t* regionStart = reinterpret_cast<const uint8_t*>(b) + kHeader + 8;
    const uintptr_t aligned =
        (reinterpret_cast<uintptr_t>(regionStart) + alignment - 1) & ~(uintptr_t)(alignment - 1);
    const size_t back = aligned - reinterpret_cast<uintptr_t>(b);

    // Split the tail remainder off the allocated block.
    const size_t used = back + payload - kHeader;
    if (b->size >= used + kHeader + kMinPayload) {
        auto* tail = reinterpret_cast<Block*>(reinterpret_cast<uint8_t*>(b) + kHeader + used);
        tail->size = b->size - used - kHeader;
        tail->free = true;
        tail->prev = b;
        tail->next = b->next;
        if (b->next != nullptr) b->next->prev = tail;
        b->next = tail;
        b->size = used;
        InsertFree(tail);
    }
    b->free = false;
    *reinterpret_cast<size_t*>(aligned - 8) = back;
    return reinterpret_cast<void*>(aligned);
}

void* Mspace::Realign(void* ptr, size_t size, size_t alignment) {
    if (alignment == 0 || (alignment & (alignment - 1)) != 0) return nullptr;
    void* fresh = Memalign(alignment, size);
    if (fresh == nullptr) return nullptr;
    if (ptr != nullptr) {
        const size_t old = UsableSize(ptr);
        std::memcpy(fresh, ptr, old < size ? old : size);
        Free(ptr);
    }
    return fresh;
}

void Mspace::Free(void* ptr) {
    if (ptr == nullptr) return;
    std::lock_guard<std::mutex> lk(m_);
    auto* p = reinterpret_cast<uint8_t*>(ptr);
    if (p < base_ + kHeader + 8 || p >= base_ + size_) {
        FL_LOG("mspace: free of out-of-range ptr=%p (region %p..%p) — dropped",
               ptr, static_cast<void*>(base_), static_cast<void*>(base_ + size_));
        return;
    }
    const size_t back = *reinterpret_cast<const size_t*>(p - 8);
    auto* b = reinterpret_cast<Block*>(p - back);
    // A foreign or corrupt free must be DROPPED, never linked: linking a
    // bogus block writes free-list pointers over live memory (session 23).
    if (reinterpret_cast<uint8_t*>(b) < base_ ||
        reinterpret_cast<uint8_t*>(b) + kHeader + kMinPayload > base_ + size_ ||
        b->size > size_ || back > size_) {
        FL_LOG("mspace: free of foreign ptr=%p (back=%zu block=%p region %p..%p) — dropped",
               ptr, back, static_cast<void*>(b), static_cast<void*>(base_),
               static_cast<void*>(base_ + size_));
        return;
    }
    if (b->free) {
        FL_LOG("mspace: double free ptr=%p (block=%p size=%zu) — dropped",
               ptr, static_cast<void*>(b), b->size);
        return;
    }
    b->free = true;

    // Coalesce with the physical successor first, then predecessor.
    if (b->next != nullptr && b->next->free) {
        UnlinkFree(b->next);
        b->size += kHeader + b->next->size;
        b->next = b->next->next;
        if (b->next != nullptr) b->next->prev = b;
    }
    if (b->prev != nullptr && b->prev->free) {
        UnlinkFree(b->prev);
        b->prev->size += kHeader + b->size;
        b->prev->next = b->next;
        if (b->next != nullptr) b->next->prev = b->prev;
        InsertFree(b->prev);  // reinsert (already free, keep list consistent)
        return;
    }
    InsertFree(b);
}

size_t Mspace::UsableSize(const void* ptr) const {
    if (ptr == nullptr) return 0;
    std::lock_guard<std::mutex> lk(m_);
    const size_t back = *reinterpret_cast<const size_t*>(reinterpret_cast<const uint8_t*>(ptr) - 8);
    const auto* b = reinterpret_cast<const Block*>(reinterpret_cast<const uint8_t*>(ptr) - back);
    return b->size + kHeader - back;
}

size_t Mspace::InUse() const {
    std::lock_guard<std::mutex> lk(m_);
    size_t used = 0;
    const auto* b = reinterpret_cast<const Block*>(base_);
    while (b != nullptr) {
        if (!b->free) used += kHeader + b->size;
        b = b->next;
    }
    return used;
}

size_t Mspace::LargestFree() const {
    std::lock_guard<std::mutex> lk(m_);
    size_t best = 0;
    for (Block* b = freeList_; b != nullptr; b = b->freeNext) {
        if (b->size > best) best = b->size;
    }
    return best;
}

Mspace* CreateMspace(void* base, size_t size) {
    if (base == nullptr || size < 2 * kHeader + kMinPayload) return nullptr;
    return new Mspace(reinterpret_cast<uint8_t*>(base), size);
}

Mspace* LookupMspace(void* handle) { return reinterpret_cast<Mspace*>(handle); }

}  // namespace fl::hle
