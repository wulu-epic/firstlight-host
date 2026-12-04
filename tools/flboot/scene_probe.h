// flboot development instrumentation (dev tool, ADR-004, never ships).
// INT3 probes on the engine's splash/movie command path: the splash tick
// (guest 0x5c9c20), the splash getter (0x5c9670), the movie submitter
// (0x5c97f0), the registration/wait path and the loader completers
// (LAB_00532f00 / LAB_00532f10 / stub 0x532f50). Tick and sample sites are
// kept live via trap-flag single-step re-arm (log-on-change tuple sampling);
// getters stay one-shot with a full gate dump + E28 frame-relative return
// chain. The tick hit also runs the engine-op delivery (op_delivery.h).
// This is the instrument that produced the Track-2 completion proof
// (PROGRESS.md L38-L68); it is fault-diagnostic scaffolding, not game
// functionality - do not confuse the log lines with engine behavior.
#pragma once
#include <cstdint>

namespace fl::sceneprobe {

// Plant the INT3 probe sites (guest vaddr + loadBias) and install the
// vectored exception filter that services them. Dev builds only.
void PlantSceneProbes(uint64_t loadBias);

}  // namespace fl::sceneprobe