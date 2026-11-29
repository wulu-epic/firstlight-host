#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace fl::pkg {

// EKPFS recovery + PFS key derivation for fake packages.
// Chain VERIFIED against LibOrbisPkg Pkg.GetEkpfs / Crypto.PfsGenEncKey
// (docs/formats.md): the ENTRY_KEYS entry wraps dk3 under the homebrew
// PkgDerivedKey3Keyset; SHA256(meta||dk3) keys the AES-CBC layer around the
// IMAGE_KEY entry; the FakeMountImageKeyset RSA layer yields the EKPFS.

struct PfsKeys {
    std::vector<uint8_t> ekpfs;      // 32 bytes
    std::vector<uint8_t> tweakKey;   // 16 bytes (HMAC out[0:16])
    std::vector<uint8_t> dataKey;    // 16 bytes (HMAC out[16:32])
    // XTS material = key1 (data) || key2 (tweak) — PfsGenEncKey order.
    std::vector<uint8_t> xtsMaterial() const {
        std::vector<uint8_t> m = dataKey;
        m.insert(m.end(), tweakKey.begin(), tweakKey.end());
        return m;
    }
};

// Full fake-pkg recovery (Pkg.cs GetEkpfs). Inputs: the 2048-byte ENTRY_KEYS
// entry, the IMAGE_KEY entry's 32-byte big-endian meta record, and its
// 256-byte data. Verifies both derived-key digests (SHA256(dk) XOR dk).
// Empty + *err on any failure.
std::vector<uint8_t> RecoverEkpfs(std::span<const uint8_t> entryKeys2048,
                                  std::span<const uint8_t> imageKeyMeta32,
                                  std::span<const uint8_t> imageKeyData256,
                                  const char** err);

// Derives (tweakKey, dataKey) = split(HMAC-SHA256(hmacKey, le32(index)||seed16)).
// hmacKey = newCrypt ? HMAC-SHA256(ekpfs, seed16) : ekpfs (PfsGenEncKey).
PfsKeys DerivePfsKeys(const std::vector<uint8_t>& ekpfs32,
                      std::span<const uint8_t> seed16, bool newCrypt = false,
                      uint32_t index = 1);

}  // namespace fl::pkg
