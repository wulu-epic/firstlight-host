#pragma once
#include <cstddef>

namespace fl::gpu {
template <typename Allocate>
bool EnsureReadbackCapacity(size_t& capacity, size_t required, Allocate allocate) {
  if (required <= capacity) return true;
  if (!allocate(required)) return false;
  capacity = required;
  return true;
}
}  // namespace fl::gpu
