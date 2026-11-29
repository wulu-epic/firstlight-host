#include "crypto/aes_xts.h"

#include <cstring>
#include <vector>

namespace fl::crypto {
namespace {

// XTS-AES-128 engine (IEEE P1619 5.3). Tweak = 16-byte data unit value.
// Data units must be a multiple of 16 bytes (PFS blocks are 64 KiB);
// ciphertext stealing for partial final blocks is intentionally out of
// scope — see docs/formats.md.
class XtsEngine final : public XtsAes128 {
public:
    XtsEngine(std::unique_ptr<AesBlock> k1, std::unique_ptr<AesBlock> k2)
        : k1_(std::move(k1)), k2_(std::move(k2)) {}

    void EncryptUnit(std::span<const uint8_t> tweak16, std::span<const uint8_t> in,
                     uint8_t* out) const override {
        Transform(true, tweak16, in, out);
    }

    void DecryptUnit(std::span<const uint8_t> tweak16, std::span<const uint8_t> in,
                     uint8_t* out) const override {
        Transform(false, tweak16, in, out);
    }

private:
    // Multiply tweak by alpha in GF(2^128), P1619 little-endian convention
    // (polynomial x^128 + x^7 + x^2 + x + 1, feedback 0x87 into byte 0).
    static void GfMul2(uint8_t t[16]) {
        uint8_t carry = 0;
        for (int i = 0; i < 16; ++i) {
            const uint8_t nextCarry = static_cast<uint8_t>(t[i] >> 7);
            t[i] = static_cast<uint8_t>((t[i] << 1) | carry);
            carry = nextCarry;
        }
        if (carry != 0) t[0] ^= 0x87;
    }

    void Transform(bool encrypt, std::span<const uint8_t> tweak16,
                   std::span<const uint8_t> in, uint8_t* out) const {
        uint8_t t[16];
        k2_->Encrypt(tweak16.data(), t);

        std::vector<uint8_t> block(16);
        for (size_t off = 0; off < in.size(); off += 16) {
            for (size_t i = 0; i < 16; ++i) block[i] = in[off + i] ^ t[i];
            if (encrypt) {
                k1_->Encrypt(block.data(), block.data());
            } else {
                k1_->Decrypt(block.data(), block.data());
            }
            for (size_t i = 0; i < 16; ++i) out[off + i] = block[i] ^ t[i];
            GfMul2(t);
        }
    }

    std::unique_ptr<AesBlock> k1_;
    std::unique_ptr<AesBlock> k2_;
};

}  // namespace

std::unique_ptr<XtsAes128> XtsAes128::Create(std::span<const uint8_t> keyMaterial,
                                             const char** err) {
    if (keyMaterial.size() != 32) {
        *err = "XTS-AES-128 key material must be 32 bytes (key1 || key2)";
        return nullptr;
    }
    auto k1 = AesBlock::Create(keyMaterial.subspan(0, 16), err);
    if (k1 == nullptr) return nullptr;
    auto k2 = AesBlock::Create(keyMaterial.subspan(16, 16), err);
    if (k2 == nullptr) return nullptr;
    return std::make_unique<XtsEngine>(std::move(k1), std::move(k2));
}

}  // namespace fl::crypto
