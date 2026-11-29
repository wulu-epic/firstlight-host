#include "crypto/cbc_aes128.h"

#include <cstring>
#include <vector>

namespace fl::crypto {
namespace {

constexpr size_t kBlock = 16;

}  // namespace

bool CbcDecrypt(const AesBlock& cipher, std::span<const uint8_t> iv16,
                std::span<const uint8_t> in, uint8_t* out) {
    if (iv16.size() != kBlock || in.size() % kBlock != 0) return false;
    uint8_t prev[kBlock];
    std::memcpy(prev, iv16.data(), kBlock);
    uint8_t block[kBlock];
    for (size_t off = 0; off < in.size(); off += kBlock) {
        std::memcpy(block, in.data() + off, kBlock);
        cipher.Decrypt(block, block);
        for (size_t i = 0; i < kBlock; ++i) out[off + i] = block[i] ^ prev[i];
        std::memcpy(prev, in.data() + off, kBlock);
    }
    return true;
}

bool Cfb128Decrypt(const AesBlock& cipher, std::span<const uint8_t> iv16,
                   std::span<const uint8_t> in, uint8_t* out) {
    if (iv16.size() != kBlock || in.size() % kBlock != 0) return false;
    uint8_t prev[kBlock];
    std::memcpy(prev, iv16.data(), kBlock);
    uint8_t block[kBlock];
    for (size_t off = 0; off < in.size(); off += kBlock) {
        cipher.Encrypt(prev, block);
        for (size_t i = 0; i < kBlock; ++i) out[off + i] = in[off + i] ^ block[i];
        std::memcpy(prev, in.data() + off, kBlock);
    }
    return true;
}

bool CbcRevBlocksDecrypt(const AesBlock& cipher, std::span<const uint8_t> iv16,
                         std::span<const uint8_t> in, uint8_t* out) {
    if (iv16.size() != kBlock || in.size() % kBlock != 0 || in.empty()) return false;
    const size_t n = in.size() / kBlock;
    std::vector<uint8_t> rev(in.size());
    for (size_t b = 0; b < n; ++b) {
        std::memcpy(rev.data() + b * kBlock, in.data() + (n - 1 - b) * kBlock, kBlock);
    }
    std::vector<uint8_t> mid(in.size());
    if (!CbcDecrypt(cipher, iv16, rev, mid.data())) return false;
    for (size_t b = 0; b < n; ++b) {
        std::memcpy(out + b * kBlock, mid.data() + (n - 1 - b) * kBlock, kBlock);
    }
    return true;
}

}  // namespace fl::crypto
