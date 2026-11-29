#pragma once
#include <cstdint>
#include <span>
#include <string>

namespace fl::elf {

// Container sniffing by magic bytes (docs/formats.md tracks which magics are
// verified vs expected). Pure function — lives in the library so it is unit
// testable; flinspect just prints the result.

enum class ContainerKind { kElf64, kSelf, kPkg, kIso, kUnknown };

struct ContainerInfo {
    ContainerKind kind = ContainerKind::kUnknown;
    const char* name = "unknown";     // short label
    std::string guidance;             // what to do next (empty when ready)
};

ContainerInfo IdentifyContainer(std::span<const uint8_t> data);

}  // namespace fl::elf
