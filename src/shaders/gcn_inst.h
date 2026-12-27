#pragma once
#include <cstdint>
#include <span>

#include "shaders/gcn_decode.h"

namespace fl::shaders {

// The GCN src-operand code space (shadPS4 gcn_operand_field /
// instruction.h ranges, GPL-2.0-or-later).
enum class OperandField : uint32_t {
    ScalarGpr = 0,        // code 0..103 (the raw sgpr index)
    VccLo = 106,
    VccHi = 107,
    M0 = 124,
    ExecLo = 126,
    ExecHi = 127,
    ConstZero = 128,
    SignedConstIntPos = 129,  // code = 1..64
    SignedConstIntNeg = 193,  // code = -1..-64
    ConstFloatPos0_5 = 240,
    ConstFloatNeg0_5,
    ConstFloatPos1_0,
    ConstFloatNeg1_0,
    ConstFloatPos2_0,
    ConstFloatNeg2_0,
    ConstFloatPos4_0,
    ConstFloatNeg4_0,
    Inv2Pi = 248,
    Sdwa = 249,
    Dpp = 250,
    VccZ = 251,
    ExecZ = 252,
    Scc = 253,
    LdsDirect = 254,
    LiteralConst = 255,
    VectorGpr = 256,      // code = 256..511 (the raw vgpr index)
    Undefined = 0xFFFFFFFF,
};

struct Operand {
    OperandField field;
    uint32_t code;  // the operand code (the gpr index for gpr fields)
};

struct GcnInst {
    InstEncoding encoding;
    uint32_t opcode;
    uint32_t lengthDwords;
    uint64_t hex;       // the raw 64-bit instruction word
    Operand src[4];
    uint32_t srcCount;
    Operand dst[2];
    uint32_t dstCount;
    // Control fields (only the ones the movie shaders use now).
    uint32_t literalDword;  // the consumed literal (0 when none)
    bool hasLiteral;
    // SMRD: raw offset field, immediate flag, and loaded dword count.
    uint32_t smrdOffset;
    bool smrdImm;
    uint32_t smrdCount;
    // SOPK: the sign-extended SIMM16.
    int32_t sopkSimm;
    // VINTRP: the attribute index and channel.
    uint32_t vintrpAttr;
    uint32_t vintrpChan;
    // EXP: the export target and enabled-component mask.
    uint32_t expTarget;
    uint32_t expEn;
    bool expCompressed;
    bool expDone;
    // MUBUF/MTBUF/MIMG: the buffer offset / offen / idxen.
    uint32_t bufOffset;
    bool bufOffen;
    bool bufIdxen;
    // MTBUF format fields (dfmt/nfmt).
    uint32_t mtbufDfmt;
    uint32_t mtbufNfmt;
};

// Decode one full instruction (operands + control) from the stream.
// Returns lengthDwords = base length + any consumed literal dword.
GcnInst DecodeInstruction(const uint32_t* code, uint32_t maxDwords);
bool UsesScalarBufferLoads(std::span<const uint32_t> code);

// Walk an instruction stream until S_ENDPGM (SOPP opcode 1); returns
// the dword index of the s_endpgm, or maxDwords when none. Literal
// dwords are consumed correctly.
uint32_t WalkInstructionsToEndpgm(const uint32_t* code, uint32_t maxDwords,
                                  bool keepForwardBranchTails = false);

}  // namespace fl::shaders
