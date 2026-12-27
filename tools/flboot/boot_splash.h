#pragma once
// Boot splash (Milestone 2): plays the game's own splash video
// (art/movies/cutscene/splash_america.bsf - raw Annex-B H.264) through the
// ADR-017 PresentFrame seam before the guest entry runs.  ADR-020: this is
// the pre-Phase-3 display bridge - the engine's movie player drives the
// same lib::media pipeline once its playback state is reached.
//
// G12-525: the host splash is DEMOTED to opt-in scaffolding. The engine's
// own splash path is verified (G12-210), so a default-on host player
// would put host-drawn frames into captures before the engine runs -
// evidence poisoning. Default off; enable with --host-splash or
// FL_HOST_SPLASH=1.
#include <string>
#include <vector>

namespace fl::boot {

// True when the host-side pre-engine splash should play: the --host-splash
// flag or FL_HOST_SPLASH=1. Default is OFF.
bool HostSplashEnabled(bool cliFlag);

// Plays the splash found in the highest-priority game-root layer that
// ships it.  No-op (with a log line) when missing or when built without
// the vendored ffmpeg decoder.
void PlayBootSplash(const std::vector<std::string>& rootLayers);

}  // namespace fl::boot
