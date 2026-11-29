#include "hle/alloc_guard.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <malloc.h>
#include <windows.h>
#endif

namespace fl::hle {
namespace {

std::mutex g_guardM;

// pointer -> isAligned (aligned blocks must free via the aligned path).
std::unordered_map<void*, bool>& Live() {
    static auto* s = new std::unordered_map<void*, bool>();
    return *s;
}

void Track(void* p, bool aligned) {
    if (p == nullptr) return;
    std::lock_guard<std::mutex> lk(g_guardM);
    Live()[p] = aligned;
}

}  // namespace

void* GuardedMalloc(size_t size) {
    void* p = std::malloc(size);
    Track(p, false);
    return p;
}

void* GuardedCalloc(size_t n, size_t size) {
    void* p = std::calloc(n, size);
    Track(p, false);
    return p;
}

void* GuardedMemalign(size_t alignment, size_t size) {
    if (alignment < sizeof(void*)) alignment = sizeof(void*);
#ifdef _WIN32
    void* p = _aligned_malloc(size, alignment);
    Track(p, true);
    return p;
#else
    void* p = nullptr;
    if (posix_memalign(&p, alignment, size) != 0) p = nullptr;
    Track(p, true);
    return p;
#endif
}

void* GuardedRealloc(void* ptr, size_t size) {
    if (ptr != nullptr) {
        std::lock_guard<std::mutex> lk(g_guardM);
        auto it = Live().find(ptr);
        if (it == Live().end()) {
            std::fprintf(stderr,
                         "[alloc-guard] realloc of unknown pointer %p size=%zu DROPPED\n",
                         ptr, size);
            return nullptr;
        }
        const bool aligned = it->second;
        Live().erase(it);
        if (aligned) {
            // Host realloc has no aligned flavor: allocate-copy-free.
            void* p = std::malloc(size);
            if (p != nullptr) {
                std::memcpy(p, ptr, size);  // may read past the block; guarded sizes are the game's contract
            }
#ifdef _WIN32
            _aligned_free(ptr);
#else
            std::free(ptr);
#endif
            Track(p, false);
            return p;
        }
    }
    void* p = std::realloc(ptr, size);
    Track(p, false);
    return p;
}

void GuardedFree(void* ptr) {
    if (ptr == nullptr) return;
    bool aligned = false;
    {
        std::lock_guard<std::mutex> lk(g_guardM);
        auto it = Live().find(ptr);
        if (it == Live().end()) {
            // Unknown pointer: the guest freed memory it does not own.
            // Dropping it keeps the host heap intact (forwarding would
            // corrupt or crash). The log names the culprit address.
            std::fprintf(stderr, "[alloc-guard] free of unknown pointer %p DROPPED\n", ptr);
            return;
        }
        aligned = it->second;
        Live().erase(it);
    }
#ifdef _WIN32
    if (aligned) {
        _aligned_free(ptr);
    } else {
        std::free(ptr);
    }
#else
    std::free(ptr);
#endif
}

size_t GuardedUsableSize(void* ptr) {
    if (ptr == nullptr) return 0;
    std::lock_guard<std::mutex> lk(g_guardM);
    if (Live().find(ptr) == Live().end()) return 0;
#ifdef _WIN32
    return _msize(ptr);
#else
    return malloc_usable_size(ptr);
#endif
}

void GuardedAllocShutdown() {
    std::lock_guard<std::mutex> lk(g_guardM);
    Live().clear();
}

}  // namespace fl::hle
