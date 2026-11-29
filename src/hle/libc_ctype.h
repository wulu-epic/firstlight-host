#pragma once
// The CRT ctype table family (_Getpctype/_Getptolower/_Getptoupper/
// _Iswctype). Evidence: the game calls _Getptolower per character in a
// string-processing loop at its boot (trap-log call-site evidence), which
// pins the contract as "returns a stable 256-entry u16 map, index -1
// valid" (the classic table+1 layout). Classification bits use the MSVC
// ctype values (SUPPORTED: refined if the game's checks disagree).
#include <cstdint>

namespace fl::nids {
class Registry;
}
namespace fl::hle {

constexpr uint16_t kCtypeUpper = 0x0001;
constexpr uint16_t kCtypeLower = 0x0002;
constexpr uint16_t kCtypeDigit = 0x0004;
constexpr uint16_t kCtypeSpace = 0x0008;
constexpr uint16_t kCtypePunct = 0x0010;
constexpr uint16_t kCtypeControl = 0x0020;
constexpr uint16_t kCtypeBlank = 0x0040;
constexpr uint16_t kCtypeHex = 0x0080;
constexpr uint16_t kCtypeAlpha = 0x0100;

// Stable tables; safe to index with [-1 .. 255].
const uint16_t* Getpctype();
const uint16_t* Getptolower();
const uint16_t* Getptoupper();
int32_t Iswctype(uint32_t ch, uint16_t desc);

void InstallLibcCtype(fl::nids::Registry* reg);

}  // namespace fl::hle
