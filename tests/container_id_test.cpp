#include "test_harness.h"

#include <vector>

#include "elf/container_id.h"

namespace {
std::vector<uint8_t> PadTo(size_t size, std::initializer_list<uint8_t> head) {
    std::vector<uint8_t> v(size, 0);
    size_t i = 0;
    for (uint8_t b : head) v[i++] = b;
    return v;
}
}  // namespace

TEST(container_id_identifies_elf) {
    auto d = PadTo(64, {0x7f, 'E', 'L', 'F', 2, 1, 1});
    auto info = fl::elf::IdentifyContainer(d);
    CHECK(info.kind == fl::elf::ContainerKind::kElf64);
}

TEST(container_id_identifies_self) {
    auto d = PadTo(64, {0x4f, 0x15, 0x3d, 0x1d});
    auto info = fl::elf::IdentifyContainer(d);
    CHECK(info.kind == fl::elf::ContainerKind::kSelf);
    CHECK(!info.guidance.empty());  // must tell the user what to do next
}

TEST(container_id_identifies_pkg) {
    auto d = PadTo(64, {0x7f, 'C', 'N', 'T'});
    auto info = fl::elf::IdentifyContainer(d);
    CHECK(info.kind == fl::elf::ContainerKind::kPkg);
}

TEST(container_id_identifies_iso) {
    auto d = PadTo(0x9000, {});
    d[0x8001] = 'C'; d[0x8002] = 'D'; d[0x8003] = '0';
    d[0x8004] = '0'; d[0x8005] = '1';
    auto info = fl::elf::IdentifyContainer(d);
    CHECK(info.kind == fl::elf::ContainerKind::kIso);
}

TEST(container_id_unknown_is_safe_on_tiny_input) {
    auto info = fl::elf::IdentifyContainer({});
    CHECK(info.kind == fl::elf::ContainerKind::kUnknown);
    auto d = PadTo(2, {0x7f, 'E'});  // truncated magic must not match
    CHECK(fl::elf::IdentifyContainer(d).kind == fl::elf::ContainerKind::kUnknown);
}
