#pragma once
namespace fl::gpu {
template <typename Ensure, typename Upload, typename Bind>
bool PrepareUiScalar(bool readable, Ensure ensure, Upload upload, Bind bind) {
  if (!readable || !ensure()) return false;
  upload();
  bind();
  return true;
}
}  // namespace fl::gpu
