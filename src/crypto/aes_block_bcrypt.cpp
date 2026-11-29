#include "crypto/aes_xts.h"

// AES-128 block primitive on Windows CNG (BCrypt) — an OS API, not a
// dependency. Linux will provide an OpenSSL-backed impl behind the same
// interface (ADR-003 platform notes).

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

namespace fl::crypto {
namespace {

class BcryptAes final : public AesBlock {
public:
    ~BcryptAes() override {
        if (key_ != nullptr) BCryptDestroyKey(key_);
        if (alg_ != nullptr) BCryptCloseAlgorithmProvider(alg_, 0);
    }

    bool Init(std::span<const uint8_t> key16, const char** err) {
        if (key16.size() != 16) {
            *err = "AES-128 key must be 16 bytes";
            return false;
        }
        if (BCryptOpenAlgorithmProvider(&alg_, BCRYPT_AES_ALGORITHM, nullptr, 0) < 0) {
            *err = "BCrypt: cannot open AES provider";
            return false;
        }
        // BCRYPT_CHAIN_MODE / BCRYPT_CHAIN_MODE_ECB are L"ChainingMode" /
        // L"ChainingModeECB"; use the literals so sizeof gets the string
        // bytes (not a pointer size).
        if (BCryptSetProperty(alg_, L"ChainingMode",
                              reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(L"ChainingModeECB")),
                              sizeof(L"ChainingModeECB"), 0) < 0) {
            *err = "BCrypt: cannot set ECB mode";
            return false;
        }
        if (BCryptGenerateSymmetricKey(alg_, &key_, nullptr, 0,
                                       const_cast<PUCHAR>(key16.data()), 16, 0) < 0) {
            *err = "BCrypt: cannot import AES key";
            return false;
        }
        return true;
    }

    void Encrypt(const uint8_t in[16], uint8_t out[16]) const override {
        ULONG done = 0;
        BCryptEncrypt(key_, const_cast<PUCHAR>(in), 16, nullptr, nullptr, 0, out, 16, &done, 0);
    }

    void Decrypt(const uint8_t in[16], uint8_t out[16]) const override {
        ULONG done = 0;
        BCryptDecrypt(key_, const_cast<PUCHAR>(in), 16, nullptr, nullptr, 0, out, 16, &done, 0);
    }

    void EncryptEcb(std::span<const uint8_t> in, uint8_t* out) const override {
        ULONG done = 0;
        BCryptEncrypt(key_, const_cast<PUCHAR>(in.data()), static_cast<ULONG>(in.size()),
                      nullptr, nullptr, 0, out, static_cast<ULONG>(in.size()), &done, 0);
    }

    void DecryptEcb(std::span<const uint8_t> in, uint8_t* out) const override {
        ULONG done = 0;
        BCryptDecrypt(key_, const_cast<PUCHAR>(in.data()), static_cast<ULONG>(in.size()),
                      nullptr, nullptr, 0, out, static_cast<ULONG>(in.size()), &done, 0);
    }

private:
    BCRYPT_ALG_HANDLE alg_ = nullptr;
    BCRYPT_KEY_HANDLE key_ = nullptr;
};

}  // namespace

std::unique_ptr<AesBlock> AesBlock::Create(std::span<const uint8_t> key16, const char** err) {
    auto impl = std::make_unique<BcryptAes>();
    if (!impl->Init(key16, err)) return nullptr;
    return impl;
}

}  // namespace fl::crypto

#else
// Linux implementation lands with the OpenSSL backend (roadmap Phase 2).
namespace fl::crypto {
std::unique_ptr<AesBlock> AesBlock::Create(std::span<const uint8_t>, const char** err) {
    *err = "AES block primitive not implemented on this platform yet";
    return nullptr;
}
}  // namespace fl::crypto
#endif
