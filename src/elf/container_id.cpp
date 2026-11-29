#include "elf/container_id.h"

#include <cstring>

namespace fl::elf {
namespace {

bool StartsWith(std::span<const uint8_t> d, const char* magic, size_t len) {
    return d.size() >= len && std::memcmp(d.data(), magic, len) == 0;
}

}  // namespace

ContainerInfo IdentifyContainer(std::span<const uint8_t> data) {
    ContainerInfo info;
    if (StartsWith(data, "\x7f""ELF", 4)) {
        info.kind = ContainerKind::kElf64;
        info.name = "ELF64 (decrypted executable)";
        info.guidance = "ready for direct parsing";
    } else if (StartsWith(data, "\x4f\x15\x3d\x1d", 4)) {
        info.kind = ContainerKind::kSelf;
        info.name = "SELF (PS4 signed ELF)";
        info.guidance =
            "flinspect unwraps the embedded ELF; segment table is the "
            "physical layout (see docs/formats.md)";
    } else if (StartsWith(data, "\x7f""CNT", 4)) {
        info.kind = ContainerKind::kPkg;
        info.name = "PKG/FPKG (PS4 package)";
        info.guidance = "use flpkg (list/sfo/extract, pfs probe/decrypt/extract)";
    } else if (data.size() > 0x8001 + 5 && std::memcmp(data.data() + 0x8001, "CD001", 5) == 0) {
        info.kind = ContainerKind::kIso;
        info.name = "ISO 9660 disc image";
        info.guidance = "extraction tooling planned Phase 2";
    }
    return info;
}

}  // namespace fl::elf
