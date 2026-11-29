#include "nids/nid_derive.h"

#include <vector>

#include "crypto/sha1.h"

namespace fl::nids {
namespace {

// The Orbis NID suffix key (16 bytes), from OpenOrbis create-fself
// pkg/oelf/OELFGenDynlibData.go (nidSuffixKey). Public by design — it is
// shared, non-secret platform configuration, not a retail secret.
constexpr uint8_t kNidSuffixKey[16] = {0x51, 0x8D, 0x64, 0xA6, 0x35, 0xDE, 0xD8, 0xC1,
                                       0xE6, 0xB0, 0x39, 0xB1, 0xC3, 0xE5, 0x52, 0x30};

// base64 std alphabet with '/' rendered as '-' (also the index encoding).
constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";

int DecodeChar(char c) {
    for (int i = 0; i < 64; ++i) {
        if (kAlphabet[i] == c) return i;
    }
    return -1;
}

}  // namespace

std::string DeriveNid(std::string_view symbolName) {
    std::vector<uint8_t> input(symbolName.begin(), symbolName.end());
    input.insert(input.end(), std::begin(kNidSuffixKey), std::end(kNidSuffixKey));
    uint8_t digest[crypto::Sha1::kDigestSize];
    crypto::Sha1::Digest(input, digest);
    uint8_t bytes[8];
    for (int i = 0; i < 8; ++i) bytes[i] = digest[7 - i];  // byte swap
    return EncodeNidString(bytes);
}

std::string EncodeNidString(const uint8_t h8[8]) {
    // 8 bytes -> 11 base64 chars + one '=' pad, stripped at the end.
    std::string out;
    uint32_t acc = 0;
    int bits = 0;
    for (int i = 0; i < 8; ++i) {
        acc = (acc << 8) | h8[i];
        bits += 8;
        while (bits >= 6) {
            out.push_back(kAlphabet[(acc >> (bits - 6)) & 0x3F]);
            bits -= 6;
        }
    }
    if (bits > 0) out.push_back(kAlphabet[(acc << (6 - bits)) & 0x3F]);
    return out;  // 8*8=64 bits -> 11 chars (last char carries 4 bits)
}

bool DecodeNidString(std::string_view nid, uint8_t out8[8]) {
    if (nid.size() != 11) return false;
    uint32_t acc = 0;
    int bits = 0;
    int at = 0;
    for (char c : nid) {
        const int v = DecodeChar(c);
        if (v < 0) return false;
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            if (at >= 8) return false;
            out8[at++] = static_cast<uint8_t>(acc >> (bits - 8));
            bits -= 8;
        }
    }
    return at == 8;  // 66 bits encoded; 64 land in out8, 2 remain
}

uint64_t NidValue(std::string_view symbolName) {
    uint8_t bytes[8];
    const std::string s = DeriveNid(symbolName);
    DecodeNidString(s, bytes);
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | bytes[i];
    return v;
}

bool NidValueFrom11(std::string_view nid, uint64_t* out) {
    uint8_t bytes[8];
    if (!DecodeNidString(nid, bytes)) return false;
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | bytes[i];
    *out = v;
    return true;
}

std::string NidString11(uint64_t value) {
    uint8_t bytes[8];
    for (int i = 0; i < 8; ++i) bytes[i] = static_cast<uint8_t>(value >> (8 * i));
    return EncodeNidString(bytes);
}

bool ParseNidEntryName(std::string_view entry, NidEntryName* out) {
    // "<11-char nid>#<libChar>#<modChar>" = 15 chars.
    if (entry.size() != 15 || entry[11] != '#' || entry[13] != '#') return false;
    uint8_t raw[8];
    if (!DecodeNidString(entry.substr(0, 11), raw)) return false;
    const int lib = DecodeChar(entry[12]);
    const int mod = DecodeChar(entry[14]);
    if (lib < 0 || mod < 0) return false;
    out->nid = std::string(entry.substr(0, 11));
    out->libIndex = lib;
    out->moduleIndex = mod;
    return true;
}

}  // namespace fl::nids
