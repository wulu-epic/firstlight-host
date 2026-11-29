#include "crypto/sha1.h"

#include <cstring>

namespace fl::crypto {

namespace {
inline uint32_t Rol(uint32_t v, int n) {
    return (v << n) | (v >> (32 - n));
}
}  // namespace

void Sha1::Reset() {
    state_[0] = 0x67452301;
    state_[1] = 0xEFCDAB89;
    state_[2] = 0x98BADCFE;
    state_[3] = 0x10325476;
    state_[4] = 0xC3D2E1F0;
    totalBytes_ = 0;
    bufferLen_ = 0;
}

void Sha1::Compress(const uint8_t p[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) {
        w[i] = (static_cast<uint32_t>(p[i * 4]) << 24) |
               (static_cast<uint32_t>(p[i * 4 + 1]) << 16) |
               (static_cast<uint32_t>(p[i * 4 + 2]) << 8) | p[i * 4 + 3];
    }
    for (int i = 16; i < 80; ++i) w[i] = Rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3], e = state_[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f = 0, k = 0;
        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDC;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6;
        }
        const uint32_t t = Rol(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = Rol(b, 30);
        b = a;
        a = t;
    }
    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
}

void Sha1::Update(std::span<const uint8_t> data) {
    totalBytes_ += data.size();
    size_t at = 0;
    if (bufferLen_ > 0) {
        const size_t need = 64 - bufferLen_;
        const size_t take = data.size() < need ? data.size() : need;
        std::memcpy(buffer_ + bufferLen_, data.data(), take);
        bufferLen_ += take;
        at = take;
        if (bufferLen_ == 64) {
            Compress(buffer_);
            bufferLen_ = 0;
        }
    }
    while (at + 64 <= data.size()) {
        Compress(data.data() + at);
        at += 64;
    }
    if (at < data.size()) {
        std::memcpy(buffer_ + bufferLen_, data.data() + at, data.size() - at);
        bufferLen_ += data.size() - at;
    }
}

void Sha1::Final(uint8_t out[kDigestSize]) {
    const uint64_t totalBits = totalBytes_ * 8;
    const uint8_t pad = 0x80;
    Update({&pad, 1});
    const uint8_t zero = 0;
    while (bufferLen_ != 56) Update({&zero, 1});
    uint8_t len[8];
    for (int i = 0; i < 8; ++i) len[i] = static_cast<uint8_t>(totalBits >> (56 - 8 * i));
    Update({len, 8});
    for (int i = 0; i < 5; ++i) {
        out[i * 4] = static_cast<uint8_t>(state_[i] >> 24);
        out[i * 4 + 1] = static_cast<uint8_t>(state_[i] >> 16);
        out[i * 4 + 2] = static_cast<uint8_t>(state_[i] >> 8);
        out[i * 4 + 3] = static_cast<uint8_t>(state_[i]);
    }
}

void Sha1::Digest(std::span<const uint8_t> data, uint8_t out[kDigestSize]) {
    Sha1 h;
    h.Update(data);
    h.Final(out);
}

}  // namespace fl::crypto
