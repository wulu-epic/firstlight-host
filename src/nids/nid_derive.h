#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace fl::nids {

// Orbis NID derivation (docs/formats.md, VERIFIED): the NID of a symbol is
//
//   sha1 = SHA1(name || kNidSuffixKey)           // kNidSuffixKey: 16 bytes
//   bytes = byte_swap_u64(sha1[0:8])
//   nid = base64_std(bytes) with the trailing '=' stripped, '/' -> '-'
//
// Algorithm + suffix key from OpenOrbis create-fself
// (pkg/oelf/OELFGenDynlibData.go, GPL-3.0) via the OpenOrbis-PS4-Toolchain
// wiki "PS4 ELF Specification - Dynlib Data"; verified against the wiki's
// worked example pairs (tests/nid_derive_test.cpp).

// The 11-char NID display string for a symbol name.
std::string DeriveNid(std::string_view symbolName);

// 11-char NID string <-> the 8 raw hash bytes (base64 variant above).
// False on wrong length or characters outside the alphabet.
bool DecodeNidString(std::string_view nid, uint8_t out8[8]);
std::string EncodeNidString(const uint8_t h8[8]);

// The 64-bit NID value used in tables and worklists: the 8 raw hash bytes
// read little-endian (== big-endian SHA-1 prefix).
uint64_t NidValue(std::string_view symbolName);
bool NidValueFrom11(std::string_view nid, uint64_t* out);

// Inverse of NidValueFrom11: the 11-char NID string for a u64 NID
// (value = LE read of the decoded bytes; VERIFIED round-trip).
std::string NidString11(uint64_t value);

// A dynstr import entry is "<nid>#<libIndexChar>#<moduleIndexChar>"
// (docs/formats.md). Indexes are encoded with the same alphabet, 'A' = 0;
// library indexes start at 0, module indexes at 1 (OpenOrbis wiki).
struct NidEntryName {
    std::string nid;
    int libIndex = -1;
    int moduleIndex = -1;
};
bool ParseNidEntryName(std::string_view entry, NidEntryName* out);

}  // namespace fl::nids
