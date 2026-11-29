#pragma once
// Host/guest allocation interop guard. Guest code runs natively against
// the host CRT heap; a guest free() of a pointer it never allocated (or a
// corrupted size) silently corrupts the heap and crashes UNRELATED later
// code (the first real-eboot smoke died inside a name-table allocation
// after the game's static constructors ran). The guard validates every
// interop pointer: unknown frees are logged and dropped, never forwarded.
#include <cstddef>

namespace fl::hle {

// Wraps the host allocator with a live-pointer registry.
void* GuardedMalloc(size_t size);
void* GuardedCalloc(size_t n, size_t size);
void* GuardedRealloc(void* ptr, size_t size);
void* GuardedMemalign(size_t alignment, size_t size);
void GuardedFree(void* ptr);
size_t GuardedUsableSize(void* ptr);  // 0 for unknown pointers

// Drops every tracked entry WITHOUT freeing (process teardown only).
void GuardedAllocShutdown();

}  // namespace fl::hle
