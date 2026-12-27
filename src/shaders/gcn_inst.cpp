#include "shaders/gcn_inst.h"

namespace fl::shaders {
namespace {

constexpr uint32_t Extract(uint32_t v, uint32_t hi, uint32_t lo) {
    return (v >> lo) & ~(~0u << (hi - lo + 1));
}

constexpr uint32_t Extract64(uint64_t v, uint32_t hi, uint32_t lo) {
    return static_cast<uint32_t>((v >> lo) & ~(~0ull << (hi - lo + 1)));
}

// shadPS4's getOperandField ranges.
OperandField FieldOf(uint32_t code) {
    if (code <= 103) return OperandField::ScalarGpr;
    if (code >= 129 && code <= 192) return OperandField::SignedConstIntPos;
    if (code >= 193 && code <= 208) return OperandField::SignedConstIntNeg;
    if (code >= 256 && code <= 511) return OperandField::VectorGpr;
    return static_cast<OperandField>(code);
}

Operand Src(uint32_t code) {
    Operand o{};
    o.field = FieldOf(code);
    // shadPS4 normalizes VGPR codes to the 0-255 register index.
    o.code = o.field == OperandField::VectorGpr ? code - 256 : code;
    return o;
}

// The 8-bit src1 field of VOP2/VOPC: 0-63 = VGPRs, 102+ = the shared
// space (specials, inlines, literal). No SGPRs (CLRX GcnOperands:
// VSRC1 = the second VECTOR source operand; the movie shader's src1
// = 129 confirms the inline reading).
OperandField FieldOf8(uint32_t code) {
    if (code < 64) return OperandField::VectorGpr;
    return FieldOf(code);
}

// Forced-field operand helpers (shadPS4 assigns vector/scalar fields
// directly where the encoding has no ambiguity).
Operand SrcV(uint32_t code) {
    Operand o{};
    o.field = OperandField::VectorGpr;
    o.code = code;
    return o;
}

Operand SrcS(uint32_t code) {
    Operand o{};
    o.field = OperandField::ScalarGpr;
    o.code = code;
    return o;
}

void SetDst(GcnInst* inst, uint32_t slot, uint32_t code) {
    inst->dst[slot] = Src(code);
    inst->dstCount = slot + 1;
}

void SetDstV(GcnInst* inst, uint32_t slot, uint32_t code) {
    inst->dst[slot] = SrcV(code);
    inst->dstCount = slot + 1;
}

}  // namespace

GcnInst DecodeInstruction(const uint32_t* code, uint32_t maxDwords) {
    GcnInst inst{};
    const uint32_t w0 = code[0];
    inst.encoding = DecodeEncoding(w0);
    const EncodedInst head = DecodeInst(w0);
    inst.opcode = head.opcode;
    inst.lengthDwords = head.lengthDwords;
    inst.hex = w0;
    if (head.lengthDwords == 2 && maxDwords >= 2) {
        inst.hex |= static_cast<uint64_t>(code[1]) << 32;
    }
    switch (inst.encoding) {
        case InstEncoding::SOP1:
            inst.src[0] = Src(Extract(w0, 7, 0));
            inst.srcCount = 1;
            SetDst(&inst, 0, Extract(w0, 22, 16));
            break;
        case InstEncoding::SOPC:
            inst.src[0] = Src(Extract(w0, 7, 0));
            inst.src[1] = Src(Extract(w0, 15, 8));
            inst.srcCount = 2;
            break;
        case InstEncoding::SOPK:
            SetDst(&inst, 0, Extract(w0, 22, 16));
            inst.sopkSimm = static_cast<int32_t>(
                static_cast<int16_t>(Extract(w0, 15, 0)));
            break;
        case InstEncoding::SOP2:
            inst.src[0] = Src(Extract(w0, 7, 0));
            inst.src[1] = Src(Extract(w0, 15, 8));
            inst.srcCount = 2;
            SetDst(&inst, 0, Extract(w0, 22, 16));
            break;
        case InstEncoding::VOP1:
            inst.src[0] = Src(Extract(w0, 8, 0));
            inst.srcCount = 1;
            SetDstV(&inst, 0, Extract(w0, 24, 17));
            break;
        case InstEncoding::VOPC:
            inst.src[0] = Src(Extract(w0, 8, 0));
            inst.src[1].field = FieldOf8(Extract(w0, 16, 9));
            inst.src[1].code = Extract(w0, 16, 9);
            inst.srcCount = 2;
            // VOPC's destination is VCC (shadPS4 dst[1]).
            inst.dst[1] = Src(106);
            inst.dstCount = 2;
            break;
        case InstEncoding::VOP2:
            inst.src[0] = Src(Extract(w0, 8, 0));
            inst.src[1].field = FieldOf8(Extract(w0, 16, 9));
            inst.src[1].code = Extract(w0, 16, 9);
            inst.srcCount = 2;
            SetDstV(&inst, 0, Extract(w0, 24, 17));
            break;
        case InstEncoding::SMRD: {
            inst.smrdOffset = Extract(w0, 7, 0);
            inst.smrdImm = Extract(w0, 8, 8) != 0;
            inst.src[0] = SrcS(Extract(w0, 14, 9) * 2);
            inst.srcCount = 1;
            SetDst(&inst, 0, Extract(w0, 21, 15));
            if (inst.opcode <= 4 || (inst.opcode >= 8 && inst.opcode <= 12)) {
                inst.smrdCount = 1u << (inst.opcode & 7u);
                if (!inst.smrdImm) {
                    inst.src[1] = inst.smrdOffset == 255 ? Src(255)
                                                       : SrcS(inst.smrdOffset);
                    inst.srcCount = 2;
                }
            }
            break;
        }
        case InstEncoding::VINTRP: {
            const uint64_t hex = inst.hex;
            inst.src[0] = SrcV(Extract(w0, 7, 0));
            inst.srcCount = 1;
            inst.vintrpChan = Extract64(hex, 9, 8);
            inst.vintrpAttr = Extract64(hex, 15, 10);
            SetDstV(&inst, 0, Extract64(hex, 25, 18));
            break;
        }
        case InstEncoding::VOP3: {
            const uint64_t hex = inst.hex;
            SetDstV(&inst, 0, Extract64(hex, 7, 0));
            inst.src[0] = Src(Extract64(hex, 40, 32));
            inst.src[1] = Src(Extract64(hex, 49, 41));
            inst.src[2] = Src(Extract64(hex, 58, 50));
            inst.srcCount = 3;
            break;
        }
        case InstEncoding::VOP3P: {
            const uint64_t hex = inst.hex;
            SetDstV(&inst, 0, Extract64(hex, 7, 0));
            inst.src[0] = Src(Extract64(hex, 40, 32));
            inst.src[1] = Src(Extract64(hex, 49, 41));
            inst.src[2] = Src(Extract64(hex, 58, 50));
            inst.srcCount = 3;
            break;
        }
        case InstEncoding::MUBUF: {
            const uint64_t hex = inst.hex;
            inst.bufOffset = Extract64(hex, 11, 0);
            inst.bufOffen = Extract64(hex, 12, 12) != 0;
            inst.bufIdxen = Extract64(hex, 13, 13) != 0;
            inst.src[0] = SrcV(Extract64(hex, 39, 32));  // vaddr
            inst.src[1] = SrcV(Extract64(hex, 47, 40));  // vdata
            inst.src[2] = SrcS(Extract64(hex, 52, 48));  // srsrc
            inst.src[3] = Src(Extract64(hex, 63, 56));   // soffset
            inst.srcCount = 4;
            break;
        }
        case InstEncoding::MTBUF: {
            const uint64_t hex = inst.hex;
            inst.bufOffset = Extract64(hex, 11, 0);
            inst.bufOffen = Extract64(hex, 12, 12) != 0;
            inst.bufIdxen = Extract64(hex, 13, 13) != 0;
            inst.mtbufDfmt = Extract64(hex, 22, 19);
            inst.mtbufNfmt = Extract64(hex, 25, 23);
            inst.src[0] = SrcV(Extract64(hex, 39, 32));  // vaddr
            inst.src[1] = SrcV(Extract64(hex, 47, 40));  // vdata
            inst.src[2] = SrcS(Extract64(hex, 52, 48));  // srsrc
            inst.src[3] = Src(Extract64(hex, 63, 56));   // soffset
            inst.srcCount = 4;
            break;
        }
        case InstEncoding::MIMG: {
            const uint64_t hex = inst.hex;
            inst.src[0] = SrcV(Extract64(hex, 39, 32));  // vaddr
            inst.src[1] = SrcV(Extract64(hex, 47, 40));  // vdata
            inst.src[2] = SrcS(Extract64(hex, 52, 48));  // srsrc
            inst.src[3] = SrcS(Extract64(hex, 57, 53));  // ssamp
            inst.srcCount = 4;
            SetDstV(&inst, 0, Extract64(hex, 47, 40));   // vdata = dst
            break;
        }
        case InstEncoding::DS: {
            const uint64_t hex = inst.hex;
            inst.src[0] = SrcV(Extract64(hex, 39, 32));  // addr
            inst.src[1] = SrcV(Extract64(hex, 47, 40));  // data0
            inst.src[2] = SrcV(Extract64(hex, 55, 48));  // data1
            inst.srcCount = 3;
            SetDstV(&inst, 0, Extract64(hex, 63, 56));
            break;
        }
        case InstEncoding::EXP: {
            const uint64_t hex = inst.hex;
            inst.expEn = Extract64(hex, 3, 0);
            inst.expTarget = Extract64(hex, 9, 4);
            inst.expCompressed = Extract64(hex, 10, 10) != 0;
            inst.expDone = Extract64(hex, 11, 11) != 0;
            // E129: the EXP sources = VGPR indices (8-bit fields, the
            // full 0..255 range) - the encoding has no inline constants
            // or SGPRs in these slots. The generic Src() classifier
            // mapped codes 0..103 to ScalarGpr, so POS0's sources
            // v1..v4 became "s1..s4" and the translator emitted the
            // ud slots (the push constants) as the Position - the
            // degenerate-point black render (investigation 9).
            inst.src[0] = SrcV(Extract64(hex, 39, 32));
            inst.src[1] = SrcV(Extract64(hex, 47, 40));
            inst.src[2] = SrcV(Extract64(hex, 55, 48));
            inst.src[3] = SrcV(Extract64(hex, 63, 56));
            inst.srcCount = 4;
            break;
        }
        default:
            break;
    }
    // The literal rules (shadPS4 decodeLiteralConstant):
    // (1) HasAdditionalLiteral: V_MADMK_F32/V_MADAK_F32 (VOP2) and
    //     S_SETREG_IMM32_B32 (SOPK) append their literal dword as an
    //     extra source and short-circuit the operand scan.
    // (2) Otherwise a src operand whose code is 255 (LiteralConst)
    //     consumes the following dword as its value.
    const bool additionalLiteral =
        (inst.encoding == InstEncoding::VOP2 &&
         (inst.opcode == 32 || inst.opcode == 33)) ||
        (inst.encoding == InstEncoding::SOPK && inst.opcode == 21);
    if (additionalLiteral) {
        if (inst.lengthDwords < maxDwords) {
            inst.src[inst.srcCount] = Src(255);
            inst.src[inst.srcCount].code = code[inst.lengthDwords];
            inst.srcCount += 1;
            inst.literalDword = code[inst.lengthDwords];
            inst.hasLiteral = true;
            inst.lengthDwords += 1;
        }
    } else {
        for (uint32_t k = 0; k < inst.srcCount; ++k) {
            if (inst.src[k].field == OperandField::LiteralConst) {
                if (inst.lengthDwords < maxDwords) {
                    inst.literalDword = code[inst.lengthDwords];
                    inst.hasLiteral = true;
                    inst.lengthDwords += 1;
                }
                break;
            }
        }
    }
    return inst;
}

bool UsesScalarBufferLoads(std::span<const uint32_t> code) {
    while (!code.empty()) {
        const auto inst = DecodeInstruction(code.data(), static_cast<uint32_t>(code.size()));
        if (inst.encoding == InstEncoding::SMRD && inst.opcode >= 8 && inst.opcode <= 15)
            return true;
        if (inst.encoding == InstEncoding::SOPP && inst.opcode == 1) return false;
        if (inst.lengthDwords == 0 || inst.lengthDwords > code.size()) return false;
        code = code.subspan(inst.lengthDwords);
    }
    return false;
}

uint32_t WalkInstructionsToEndpgm(const uint32_t* code, uint32_t maxDwords,
                                  bool keepForwardBranchTails) {
    uint32_t d = 0;
    uint32_t lastForwardTarget = 0;
    while (d < maxDwords) {
        const GcnInst inst = DecodeInstruction(code + d, maxDwords - d);
        if (inst.encoding == InstEncoding::SOPP) {
            if (inst.opcode == 1 && d >= lastForwardTarget) return d;
            if (keepForwardBranchTails && (inst.opcode == 2 ||
                                           (inst.opcode >= 4 && inst.opcode <= 9))) {
                const auto offset = static_cast<int16_t>(inst.hex & 0xffffu);
                const int64_t target = static_cast<int64_t>(d) + 1 + offset;
                if (target > lastForwardTarget && target < maxDwords)
                    lastForwardTarget = static_cast<uint32_t>(target);
            }
        }
        d += inst.lengthDwords;
    }
    return maxDwords;
}

}  // namespace fl::shaders
