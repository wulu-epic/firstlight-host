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
    o.code = code;
    return o;
}

void SetDst(GcnInst* inst, uint32_t slot, uint32_t code) {
    inst->dst[slot] = Src(code);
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
            SetDst(&inst, 0, Extract(w0, 24, 17));
            break;
        case InstEncoding::VOPC:
            inst.src[0] = Src(Extract(w0, 8, 0));
            inst.src[1] = Src(Extract(w0, 16, 9));
            inst.srcCount = 2;
            break;
        case InstEncoding::VOP2:
            inst.src[0] = Src(Extract(w0, 8, 0));
            inst.src[1] = Src(Extract(w0, 16, 9));
            inst.srcCount = 2;
            SetDst(&inst, 0, Extract(w0, 24, 17));
            break;
        case InstEncoding::SMRD: {
            const uint64_t hex = inst.hex;
            inst.smrdOffset = Extract64(hex, 8, 0);
            inst.smrdImm = Extract64(hex, 8, 8) != 0;
            inst.src[0] = Src(Extract(w0, 14, 9));
            inst.srcCount = 1;
            SetDst(&inst, 0, Extract(w0, 21, 15));
            inst.smrdCount = inst.opcode <= 7 ? 1u << inst.opcode
                                              : (inst.opcode >= 8 &&
                                                 inst.opcode <= 15
                                                     ? 1u << (inst.opcode - 8)
                                                     : 1);
            break;
        }
        case InstEncoding::VINTRP: {
            const uint64_t hex = inst.hex;
            inst.src[0] = Src(Extract(w0, 7, 0));
            inst.srcCount = 1;
            inst.vintrpChan = Extract64(hex, 9, 8);
            inst.vintrpAttr = Extract64(hex, 15, 10);
            SetDst(&inst, 0, Extract64(hex, 25, 18));
            break;
        }
        case InstEncoding::VOP3: {
            const uint64_t hex = inst.hex;
            SetDst(&inst, 0, Extract64(hex, 7, 0));
            inst.src[0] = Src(Extract64(hex, 40, 32));
            inst.src[1] = Src(Extract64(hex, 49, 41));
            inst.src[2] = Src(Extract64(hex, 58, 50));
            inst.srcCount = 3;
            break;
        }
        case InstEncoding::VOP3P: {
            const uint64_t hex = inst.hex;
            SetDst(&inst, 0, Extract64(hex, 7, 0));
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
            inst.src[0] = Src(Extract64(hex, 39, 32));  // vaddr
            inst.src[1] = Src(Extract64(hex, 47, 40));  // vdata
            inst.src[2] = Src(Extract64(hex, 52, 48));  // srsrc
            inst.src[3] = Src(Extract64(hex, 63, 56));  // soffset
            inst.srcCount = 4;
            break;
        }
        case InstEncoding::MTBUF: {
            const uint64_t hex = inst.hex;
            inst.bufOffset = Extract64(hex, 11, 0);
            inst.bufOffen = Extract64(hex, 12, 12) != 0;
            inst.bufIdxen = Extract64(hex, 13, 13) != 0;
            inst.mtbufDfmt = Extract64(hex, 17, 14);
            inst.mtbufNfmt = Extract64(hex, 20, 18);
            inst.src[0] = Src(Extract64(hex, 39, 32));
            inst.src[1] = Src(Extract64(hex, 47, 40));
            inst.src[2] = Src(Extract64(hex, 52, 48));
            inst.src[3] = Src(Extract64(hex, 63, 56));
            inst.srcCount = 4;
            break;
        }
        case InstEncoding::MIMG: {
            const uint64_t hex = inst.hex;
            inst.src[0] = Src(Extract64(hex, 39, 32));  // vaddr
            inst.src[1] = Src(Extract64(hex, 47, 40));  // vdata
            inst.src[2] = Src(Extract64(hex, 52, 48));  // srsrc
            inst.src[3] = Src(Extract64(hex, 57, 53));  // ssamp
            inst.srcCount = 4;
            break;
        }
        case InstEncoding::DS: {
            const uint64_t hex = inst.hex;
            inst.src[0] = Src(Extract64(hex, 39, 32));  // addr
            inst.src[1] = Src(Extract64(hex, 47, 40));  // data0
            inst.src[2] = Src(Extract64(hex, 55, 48));  // data1
            inst.srcCount = 3;
            SetDst(&inst, 0, Extract64(hex, 63, 56));
            break;
        }
        case InstEncoding::EXP: {
            const uint64_t hex = inst.hex;
            inst.expEn = Extract64(hex, 3, 0);
            inst.expTarget = Extract64(hex, 9, 4);
            inst.expDone = Extract64(hex, 11, 11) != 0;
            inst.src[0] = Src(Extract64(hex, 39, 32));
            inst.src[1] = Src(Extract64(hex, 47, 40));
            inst.src[2] = Src(Extract64(hex, 55, 48));
            inst.src[3] = Src(Extract64(hex, 63, 56));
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
            if (inst.src[k].code == 255) {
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

uint32_t WalkInstructionsToEndpgm(const uint32_t* code, uint32_t maxDwords) {
    uint32_t d = 0;
    while (d < maxDwords) {
        const GcnInst inst = DecodeInstruction(code + d, maxDwords - d);
        if (inst.encoding == InstEncoding::SOPP && inst.opcode == 1) {
            return d;
        }
        d += inst.lengthDwords;
    }
    return maxDwords;
}

}  // namespace fl::shaders
