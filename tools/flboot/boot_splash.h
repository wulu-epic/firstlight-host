#pragma once
// Boot splash (Milestone 2): plays the game's own splash video
// (art/movies/cutscene/splash_america.bsf - raw Annex-B H.264) through the
// ADR-017 PresentFrame seam before the guest entry runs.  ADR-020: this is
// the pre-Phase-3 display bridge - the engine's movie player will drive the
// same lib::media pipeline once its playback state is reached.
#include <string>
#include <vector>

namespace fl::boot {

// Plays the splash found in the highest-priority game-root layer that
// ships it.  No-op (with a log line) when missing or when built without
// the vendored ffmpeg decoder.
void PlayBootSplash(const std::vector<std::string>& rootLayers);

}  // namespace fl::boot
