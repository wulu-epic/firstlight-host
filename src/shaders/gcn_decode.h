#pragma once
#include <cstdint>

namespace fl::shaders {

// The GCN3 instruction encodings (the 9/7/6/5/4/2/1-bit prefix cascade
// follows shadPS4's frontend decode, GPL-2.0-or-later - the measured
// PS4 ground truth).
enum class InstEncoding : uint32_t {
    SOP1,
    SOPP,
    SOPC,
    SOPK,
    SOP2,
    VOP1,
    VOPC,
    VOP2,
    VOP3,
    VOP3P,
    VINTRP,
    SMRD,
    DS,
    MUBUF,
    MTBUF,
    MIMG,
    EXP,
    Illegal,
};

// One decoded instruction head: the encoding, the family-specific
// opcode, and the instruction length in dwords (32- or 64-bit).
struct EncodedInst {
    InstEncoding encoding;
    uint32_t opcode;
    uint32_t lengthDwords;
};

// Classify a 32-bit instruction word into its encoding family.
InstEncoding DecodeEncoding(uint32_t w0);

// Decode the head (encoding + opcode + length) of an instruction.
EncodedInst DecodeInst(uint32_t w0);

// The OrbShdr binary-info tail: its dword position within the shader
// program (fast path (code[1]+1)*2 when code[0] is the head token,
// else the magic scan), and the code length in bytes from its
// 'length' field. Returns ~0u when the tail is not found.
constexpr uint32_t kBinaryInfoNotFound = ~0u;
uint32_t BinaryInfoOffset(const uint32_t* code, uint32_t maxDwords);
uint32_t CodeLengthBytes(const uint32_t* code, uint32_t maxDwords);

// Walk an instruction stream until S_ENDPGM (SOPP opcode 1); returns
// the dword index of the s_endpgm, or maxDwords when none.
uint32_t WalkToEndpgm(const uint32_t* code, uint32_t maxDwords);

}  // namespace fl::shaders
