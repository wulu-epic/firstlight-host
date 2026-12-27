// G12-525: producer tagging for the ADR-017 present seam. The same
// window receives frames from the host-side boot splash player and from
// the engine's own flip path; captures and logs must name the producer.
#include "host/present_producer.h"
#include "test_harness.h"

#include <cstring>

TEST(present_producer_names_are_stable_evidence_strings) {
    CHECK(std::strcmp(fl::host::PresentProducerName(
              fl::host::PresentProducer::kEngine), "engine") == 0);
    CHECK(std::strcmp(fl::host::PresentProducerName(
              fl::host::PresentProducer::kHostSplash), "host-splash") == 0);
}

TEST(present_producer_title_carries_producer_and_backend) {
    char buf[128];
    fl::host::ComposeWindowTitle(buf, sizeof buf,
                                 fl::host::PresentProducer::kEngine,
                                 "vulkan");
    CHECK(std::strcmp(buf, "inFamous First Light (native port) - engine"
                           " - vulkan") == 0);
    fl::host::ComposeWindowTitle(buf, sizeof buf,
                                 fl::host::PresentProducer::kHostSplash,
                                 "gdi");
    CHECK(std::strcmp(buf, "inFamous First Light (native port) -"
                           " host-splash - gdi") == 0);
}

TEST(present_producer_title_truncates_within_the_buffer) {
    char buf[8];
    fl::host::ComposeWindowTitle(buf, sizeof buf,
                                 fl::host::PresentProducer::kEngine,
                                 "vulkan");
    CHECK(std::strlen(buf) < 8);
}
