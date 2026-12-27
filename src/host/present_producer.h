// G12-525: producer tagging for the ADR-017 present seam. The same
// window receives frames from the host-side boot splash player and from
// the engine's own GNM flip path. Every log line and window capture
// must be able to name which one produced its pixels - a capture that
// cannot name its producer is not usable evidence.
#pragma once

#include <cstdint>
#include <cstdio>

namespace fl::host {

enum class PresentProducer : int {
    kEngine = 0,  // the guest's own flip path (libgnm_submit)
    kHostSplash,  // the host-side pre-engine splash player (flboot)
};

// Stable evidence strings (never change format; logs are grepped).
inline const char* PresentProducerName(PresentProducer producer) {
    return producer == PresentProducer::kHostSplash ? "host-splash" : "engine";
}

// Window title: "inFamous First Light (native port) - engine - vulkan".
// Truncates within |cap| like snprintf.
inline void ComposeWindowTitle(char* out, size_t cap,
                               PresentProducer producer,
                               const char* backend) {
    std::snprintf(out, cap, "inFamous First Light (native port) - %s - %s",
                  PresentProducerName(producer), backend);
}

// Announces a producer transition (log + window title) and stores it.
// Defined in present.cpp; safe from any thread.
void SetPresentProducer(PresentProducer producer);

}  // namespace fl::host
