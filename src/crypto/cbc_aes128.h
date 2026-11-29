#pragma once
#include <cstdint>
#include <span>

#include "crypto/aes_xts.h"

namespace fl::crypto {

// The PS4 entry-key cipher ("AesCbcCfb128") is documented inconsistently
// across homebrew sources; these are the three candidate decryptions, all
// no-padding, length a multiple of 16. Callers pick by a verification
// oracle (see pkg/ekpfs.cpp).

// AES-128-CBC decrypt.
bool CbcDecrypt(const AesBlock& cipher, std::span<const uint8_t> iv16,
                std::span<const uint8_t> in, uint8_t* out);

// AES-128-CFB128 (full-block CFB) decrypt.
bool Cfb128Decrypt(const AesBlock& cipher, std::span<const uint8_t> iv16,
                   std::span<const uint8_t> in, uint8_t* out);

// CBC decrypt over the reversed ciphertext blocks (PS4 "reverse chunk"
// processing), output blocks re-reversed.
bool CbcRevBlocksDecrypt(const AesBlock& cipher, std::span<const uint8_t> iv16,
                         std::span<const uint8_t> in, uint8_t* out);

}  // namespace fl::crypto
