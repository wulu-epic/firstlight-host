#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace fl::pkg {

// EKPFS recovery + PFS key derivation for fake packages (docs/formats.md).
//
// Chain (documented in LibOrbisPkg/psdevwiki/ShadPKG, verified empirically
// on CUSA00575): the IMAGE_KEY entry (id 0x0020) is the EKPFS RSA-2048
// encrypted with the public homebrew "fake mount-image" keyset. The PFS
// XTS keys come from HMAC-SHA256(EKPFS, le32(index) || seed16) where the
// seed lives at image offset 0x370 and index 1 yields tweakKey || dataKey.

struct PfsKeys {
    std::vector<uint8_t> ekpfs;      // 32 bytes
    std::vector<uint8_t> tweakKey;   // 16 bytes
    std::vector<uint8_t> dataKey;    // 16 bytes
    std::vector<uint8_t> xtsMaterial() const {  // key1(data) || key2(tweak)
        std::vector<uint8_t> m = dataKey;
        m.insert(m.end(), tweakKey.begin(), tweakKey.end());
        return m;
    }
};

// Recovers the EKPFS by RSA-decrypting the image-key entry (tries PKCS#1
// v1.5 first, then raw). Empty + *err on failure.
std::vector<uint8_t> RecoverEkpfs(std::span<const uint8_t> imageKeyEntry256,
                                  const char** err);

// Derives tweak/data keys: HMAC-SHA256(ekpfs, le32(1) || seed16).
PfsKeys DerivePfsKeys(const std::vector<uint8_t>& ekpfs32,
                      std::span<const uint8_t> seed16);

}  // namespace fl::pkg
