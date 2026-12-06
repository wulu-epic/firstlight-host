#include "shaders/gcn_decode.h"

namespace fl::shaders {
namespace {

// Encoding masks (shadPS4 frontend/decode.cpp, GPL-2.0-or-later).
constexpr uint32_t kMask9 = 0x1FFu << 23;
constexpr uint32_t kMask7 = 0x7Fu << 25;
constexpr uint32_t kMask6 = 0x3Fu << 26;
constexpr uint32_t kMask5 = 0x1Fu << 27;
constexpr uint32_t kMask4 = 0xFu << 28;
constexpr uint32_t kMask2 = 0x3u << 30;
constexpr uint32_t kMask1 = 1u << 31;

constexpr uint32_t kSop1Base = 0x17Du << 23;
constexpr uint32_t kSoppBase = 0x17Fu << 23;
constexpr uint32_t kSopcBase = 0x17Eu << 23;
constexpr uint32_t kVop1Base = 0x3Fu << 25;
constexpr uint32_t kVopcBase = 0x3Eu << 25;
constexpr uint32_t kVop3Base = 0x34u << 26;
constexpr uint32_t kExpBase = 0x3Eu << 26;
constexpr uint32_t kVop3pBase = 0x33u << 26;
constexpr uint32_t kVintrpBase = 0x32u << 26;
constexpr uint32_t kDsBase = 0x36u << 26;
constexpr uint32_t kMubufBase = 0x38u << 26;
constexpr uint32_t kMtbufBase = 0x3Au << 26;
constexpr uint32_t kMimgBase = 0x3Cu << 26;
constexpr uint32_t kSmrdBase = 0x18u << 27;
constexpr uint32_t kSopkBase = 0xBu << 28;
constexpr uint32_t kSop2Base = 0x2u << 30;

// The s_mov_b64-with-literal head token (shadPS4's token_mov_vcchi):
// when code[0] is this word, the binary-info tail sits at
// (code[1] + 1) * 2 dwords (measured on the movie VS: (11+1)*2 = 24).
constexpr uint32_t kMovVcchi = 0xBEEB03FFu;

constexpr uint32_t kMagicLo = 0x5362724Fu;  // 'OrbS'
constexpr uint32_t kMagicHi = 0x07726468u;  // 'hdr' + version 7

constexpr uint32_t Extract(uint32_t v, uint32_t hi, uint32_t lo) {
    return (v >> lo) & ~(~0u << (hi - lo + 1));
}

}  // namespace

InstEncoding DecodeEncoding(uint32_t w0) {
    switch (w0 & kMask9) {
        case kSop1Base: return InstEncoding::SOP1;
        case kSoppBase: return InstEncoding::SOPP;
        case kSopcBase: return InstEncoding::SOPC;
        default: break;
    }
    switch (w0 & kMask7) {
        case kVop1Base: return InstEncoding::VOP1;
        case kVopcBase: return InstEncoding::VOPC;
        default: break;
    }
    switch (w0 & kMask6) {
        case kVop3Base: return InstEncoding::VOP3;
        case kExpBase: return InstEncoding::EXP;
        case kVop3pBase: return InstEncoding::VOP3P;
        case kVintrpBase: return InstEncoding::VINTRP;
        case kDsBase: return InstEncoding::DS;
        case kMubufBase: return InstEncoding::MUBUF;
        case kMtbufBase: return InstEncoding::MTBUF;
        case kMimgBase: return InstEncoding::MIMG;
        default: break;
    }
    switch (w0 & kMask5) {
        case kSmrdBase: return InstEncoding::SMRD;
        default: break;
    }
    switch (w0 & kMask4) {
        case kSopkBase: return InstEncoding::SOPK;
        default: break;
    }
    switch (w0 & kMask2) {
        case kSop2Base: return InstEncoding::SOP2;
        default: break;
    }
    switch (w0 & kMask1) {
        case 0: return InstEncoding::VOP2;
        default: break;
    }
    return InstEncoding::Illegal;
}

EncodedInst DecodeInst(uint32_t w0) {
    EncodedInst inst{};
    inst.encoding = DecodeEncoding(w0);
    // 32- vs 64-bit encodings (shadPS4 getEncodingLength).
    switch (inst.encoding) {
        case InstEncoding::SOP1:
        case InstEncoding::SOPP:
        case InstEncoding::SOPC:
        case InstEncoding::SOPK:
        case InstEncoding::SOP2:
        case InstEncoding::VOP1:
        case InstEncoding::VOPC:
        case InstEncoding::VOP2:
        case InstEncoding::SMRD:
        case InstEncoding::VINTRP:
            inst.lengthDwords = 1;
            break;
        default:
            inst.lengthDwords = 2;
            break;
    }
    // The per-encoding opcode fields (shadPS4 decodeInstruction*).
    switch (inst.encoding) {
        case InstEncoding::SOP1:
            inst.opcode = Extract(w0, 15, 8);
            break;
        case InstEncoding::SOPP:
        case InstEncoding::SOPC:
            inst.opcode = Extract(w0, 22, 16);
            break;
        case InstEncoding::SOPK:
            inst.opcode = Extract(w0, 27, 23);
            break;
        case InstEncoding::SOP2:
            inst.opcode = Extract(w0, 29, 23);
            break;
        case InstEncoding::VOP1:
            inst.opcode = Extract(w0, 16, 9);
            break;
        case InstEncoding::VOPC:
            inst.opcode = Extract(w0, 24, 17);
            break;
        case InstEncoding::VOP2:
            inst.opcode = Extract(w0, 30, 25);
            break;
        case InstEncoding::SMRD:
            inst.opcode = Extract(w0, 26, 22);
            break;
        case InstEncoding::VINTRP:
            inst.opcode = Extract(w0, 17, 16);
            break;
        case InstEncoding::VOP3:
            inst.opcode = Extract(w0, 25, 17) + Extract(w0, 16, 16) * 512;
            break;
        case InstEncoding::VOP3P:
            inst.opcode = Extract(w0, 22, 16);
            break;
        case InstEncoding::MUBUF:
        case InstEncoding::MIMG:
            inst.opcode = Extract(w0, 24, 18);
            break;
        case InstEncoding::MTBUF:
            inst.opcode = Extract(w0, 18, 16);
            break;
        case InstEncoding::DS:
            inst.opcode = Extract(w0, 25, 18);
            break;
        case InstEncoding::EXP:
            inst.opcode = 0;  // the EXP family has a single opcode
            break;
        default:
            inst.opcode = 0;
            break;
    }
    return inst;
}

uint32_t BinaryInfoOffset(const uint32_t* code, uint32_t maxDwords) {
    if (code == nullptr || maxDwords < 2) return kBinaryInfoNotFound;
    if (code[0] == kMovVcchi) {
        const uint32_t fast = (code[1] + 1) * 2;
        if (fast + 1 < maxDwords && code[fast] == kMagicLo &&
            code[fast + 1] == kMagicHi) {
            return fast;
        }
    }
    for (uint32_t q = 0; q + 1 < maxDwords; ++q) {
        if (code[q] == kMagicLo && code[q + 1] == kMagicHi) return q;
    }
    return kBinaryInfoNotFound;
}

uint32_t CodeLengthBytes(const uint32_t* code, uint32_t maxDwords) {
    const uint32_t head = BinaryInfoOffset(code, maxDwords);
    if (head == kBinaryInfoNotFound || head + 2 >= maxDwords) {
        return 0;
    }
    // The 'length' bitfield: bits [31:8] of the info's dword 2 (the
    // code length in bytes; measured: VS 0x4C=76 = 19 dwords ending at
    // s_endpgm d18, PS 0xF0=240 = 60 dwords ending at s_endpgm d59).
    return (code[head + 2] >> 8) & 0xFFFFFFu;
}

uint32_t WalkToEndpgm(const uint32_t* code, uint32_t maxDwords) {
    uint32_t d = 0;
    while (d < maxDwords) {
        const EncodedInst inst = DecodeInst(code[d]);
        if (inst.encoding == InstEncoding::SOPP && inst.opcode == 1) {
            return d;
        }
        d += inst.lengthDwords;
    }
    return maxDwords;
}

}  // namespace fl::shaders
