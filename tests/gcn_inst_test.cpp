// G4: the operand-level GCN instruction decode (gcn_inst). Synthetic
// fixtures built from the shadPS4 field layouts; the encodings are
// the live-anchored ones (L148/L149) - no game data in tests.

#include "shaders/gcn_inst.h"

#include "test_harness.h"

using fl::shaders::DecodeInstruction;
using fl::shaders::GcnInst;
using fl::shaders::OperandField;
using fl::shaders::WalkInstructionsToEndpgm;

TEST(gcn_inst_vop2_madak_additional_literal) {
    // v_madak_f32 (VOP2 op 33) carries an ADDITIONAL literal dword (the
    // KIMM constant, shadPS4 HasAdditionalLiteral) beyond its 32-bit
    // word - it consumes the next dword as its K source.
    static const uint32_t code[3] = {0x4202012Cu, 0xDEADBEEFu, 0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 3);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::VOP2);
    CHECK_EQ(inst.opcode, 33);  // V_MADAK_F32
    CHECK_EQ(inst.lengthDwords, 2);
    CHECK_EQ(inst.srcCount, 3);
    CHECK_EQ(static_cast<uint32_t>(inst.src[2].field),
             static_cast<uint32_t>(OperandField::LiteralConst));
    CHECK_EQ(inst.src[2].code, 0xDEADBEEFu);
    // The walk must skip the K literal so s_endpgm lands at d2.
    CHECK_EQ(WalkInstructionsToEndpgm(code, 3), 2);
}

TEST(gcn_inst_vop2_src1_field_is_vector_or_inline) {
    // The VOP2 src1 field is 8 bits: 0-63 = VGPR, 128+ = the inline
    // space (CLRX GcnOperands: VSRC1 = the second VECTOR source;
    // no SGPRs). 0x100800FF = v_mul_f32 v4, lit, v0.
    static const uint32_t code[3] = {0x100800FFu, 0x3ED55555u,
                                     0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 3);
    CHECK_EQ(static_cast<uint32_t>(inst.src[1].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.src[1].code, 0u);
    CHECK_EQ(static_cast<uint32_t>(inst.dst[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.dst[0].code, 4u);
    // 0x0003022C = v_cndmask_b32 v1, s44, 1 (src1 129 = inline int 1).
    static const uint32_t code2[2] = {0x0003022Cu, 0xBF810000u};
    const GcnInst c = DecodeInstruction(code2, 2);
    CHECK_EQ(static_cast<uint32_t>(c.src[0].field),
             static_cast<uint32_t>(OperandField::ScalarGpr));
    CHECK_EQ(c.src[0].code, 44u);
    CHECK_EQ(static_cast<uint32_t>(c.src[1].field),
             static_cast<uint32_t>(OperandField::SignedConstIntPos));
    CHECK_EQ(c.src[1].code, 129u);
    CHECK_EQ(static_cast<uint32_t>(c.dst[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(c.dst[0].code, 1u);
}

TEST(gcn_inst_vopc_dst_records_vcc) {
    // VOPC's destination is VCC (shadPS4 stores it in dst[1]).
    static const uint32_t code[2] = {0x7C0C0000u, 0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 2);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::VOPC);
    CHECK_EQ(inst.dstCount, 2);
    CHECK_EQ(static_cast<uint32_t>(inst.dst[1].field),
             static_cast<uint32_t>(OperandField::VccLo));
}

TEST(gcn_inst_vintrp_dst_and_src_are_vgprs) {
    // 0xC8080000 = v_interp_p1_f32 v2, a2.c0: both vdst and vsrc are
    // forced VGPRs (shadPS4 decodeInstructionVINTRP).
    static const uint32_t code[2] = {0xC8080000u, 0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 2);
    CHECK_EQ(static_cast<uint32_t>(inst.src[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(static_cast<uint32_t>(inst.dst[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.dst[0].code, 2u);
    CHECK_EQ(inst.vintrpAttr, 0u);
    CHECK_EQ(inst.vintrpChan, 0u);
}

TEST(gcn_inst_mimg_vdata_is_dst_and_vgprs_forced) {
    // MIMG: vaddr/vdata forced VGPRs, srsrc/ssamp forced SGPRs, and
    // the result register (vdata) lands in dst[0] (shadPS4).
    static const uint32_t code[3] = {0xF0800701u, 0x00000104u,
                                     0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 3);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::MIMG);
    CHECK_EQ(static_cast<uint32_t>(inst.src[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.src[0].code, 4u);   // vaddr = v4
    CHECK_EQ(static_cast<uint32_t>(inst.src[2].field),
             static_cast<uint32_t>(OperandField::ScalarGpr));
    CHECK_EQ(inst.src[2].code, 0u);   // srsrc = s0
    CHECK_EQ(static_cast<uint32_t>(inst.dst[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.dst[0].code, 1u);   // vdata = v1
}

TEST(gcn_inst_vop1_dst_is_vgpr) {
    // 0x7E004B00 = v_exp_f32 v0, v0: the dst is a forced VGPR.
    static const uint32_t code[2] = {0x7E004B00u, 0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 2);
    CHECK_EQ(static_cast<uint32_t>(inst.dst[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.dst[0].code, 0u);
    CHECK_EQ(static_cast<uint32_t>(inst.src[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.src[0].code, 0u);
}

TEST(gcn_inst_sopk_setreg_imm32_additional_literal) {
    // s_setreg_imm32_b32 (SOPK op 21) is a 64-bit form: the SIMM16's
    // hwRegId rides in SIMM16 and the 32-bit value = the next dword.
    // op21 sdst=s6, simm encodes size/offset/reg; + literal dword.
    static const uint32_t code[3] = {
        0xB0000000u | (21u << 23) | (6u << 16), 0x12345678u, 0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 3);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::SOPK);
    CHECK_EQ(inst.opcode, 21);  // S_SETREG_IMM32_B32
    CHECK_EQ(inst.lengthDwords, 2);
    CHECK_EQ(inst.srcCount, 1);
    CHECK_EQ(static_cast<uint32_t>(inst.src[0].field),
             static_cast<uint32_t>(OperandField::LiteralConst));
    CHECK_EQ(inst.src[0].code, 0x12345678u);
    CHECK_EQ(WalkInstructionsToEndpgm(code, 3), 2);
}

TEST(gcn_inst_vop1_literal_consumes_dword) {
    // v_mov_b32 v0, <literal>: src0 code 255 -> the next dword is the
    // literal value and the instruction occupies 2 dwords.
    static const uint32_t code[2] = {0x7E0002FFu, 0x12345678u};
    const GcnInst inst = DecodeInstruction(code, 2);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::VOP1);
    CHECK_EQ(inst.opcode, 1);  // V_MOV_B32
    CHECK_EQ(inst.lengthDwords, 2);
    CHECK_TRUE(inst.hasLiteral);
    CHECK_EQ(inst.literalDword, 0x12345678);
    CHECK_EQ(static_cast<uint32_t>(inst.src[0].field),
             static_cast<uint32_t>(OperandField::LiteralConst));
}

TEST(gcn_inst_mtbuf_tbuffer_load_format_x_fields) {
    // The live anchor ebf32000 80000100 (L148, corrected in L150):
    // MTBUF op [18:16]=3 = tbuffer_load_format_xyzw; vaddr = w1[7:0]=0,
    // vdata = w1[15:8]=1 (v1); srsrc = w1[52:48]=0 (s[0:3]);
    // soffset = w1[63:56]=0x80 = code 128 = the constant-zero source;
    // offset [11:0] = w0 bits = 0 (the offset rides in dword 0).
    static const uint32_t code[2] = {0xEBF32000u, 0x80000100u};
    const GcnInst inst = DecodeInstruction(code, 2);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::MTBUF);
    CHECK_EQ(inst.opcode, 3);  // tbuffer_load_format_xyzw
    CHECK_EQ(inst.src[0].code, 0);   // vaddr = v0
    CHECK_EQ(inst.src[1].code, 1);   // vdata = v1
    CHECK_EQ(inst.src[2].code, 0);   // srsrc = s[0:3]
    CHECK_EQ(static_cast<uint32_t>(inst.src[3].field),
             static_cast<uint32_t>(OperandField::ConstZero));  // soffset
    CHECK_EQ(inst.bufOffset, 0);
    CHECK_FALSE(inst.bufOffen);
    CHECK_TRUE(inst.bufIdxen);  // w0 bit13: indexed fetch (vaddr = index)
    CHECK_EQ(inst.lengthDwords, 2);
}

TEST(gcn_inst_exp_position_export_fields) {
    // The live anchor f80008cf 04030201 (L148): en=0xf, target=12
    // (POS0), done=1, sources v1..v4 (little-endian byte order).
    static const uint32_t code[2] = {0xF80008CFu, 0x04030201u};
    const GcnInst inst = DecodeInstruction(code, 2);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::EXP);
    CHECK_EQ(inst.expEn, 0xF);
    CHECK_EQ(inst.expTarget, 12);
    CHECK_TRUE(inst.expDone);
    CHECK_EQ(inst.src[0].code, 1);
    CHECK_EQ(inst.src[1].code, 2);
    CHECK_EQ(inst.src[2].code, 3);
    CHECK_EQ(inst.src[3].code, 4);
}

TEST(gcn_inst_exp_sources_are_vgprs) {
    // E129: the EXP sources = VGPR indices (8-bit fields, whole range
    // 0..255) - the generic Src() classifier maps codes 0..103 to
    // ScalarGpr, so the POS0 sources v1..v4 decoded as s1..s4 and the
    // translator emitted the ud slots (push constants) as the Position
    // - a degenerate point at the origin, the black-render root cause.
    static const uint32_t code[2] = {0xF80008CFu, 0x04030201u};
    const GcnInst inst = DecodeInstruction(code, 2);
    for (int i = 0; i < 4; ++i) {
        CHECK_EQ(static_cast<uint32_t>(inst.src[i].field),
                 static_cast<uint32_t>(OperandField::VectorGpr));
    }
    CHECK_EQ(inst.src[0].code, 1);
    CHECK_EQ(inst.src[3].code, 4);
    // High VGPR indices stay vectors too (the byte law: src3 = word1
    // byte 3; v"137" = 0x89).
    static const uint32_t hi[2] = {0xF80008CFu, 0x89203d01u};
    const GcnInst h = DecodeInstruction(hi, 2);
    CHECK_EQ(static_cast<uint32_t>(h.src[3].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(h.src[3].code, 137);
}

TEST(gcn_inst_operand_field_ranges) {
    // v_mov_b32 v0, s0 (VOP1: op [16:9]=1, vdst [24:17]=0, src [8:0]=0).
    static const uint32_t s[1] = {(0x3Fu << 25) | (1u << 9) | 0u};
    const GcnInst movS0 = DecodeInstruction(s, 1);
    CHECK_EQ(movS0.opcode, 1);            // v_mov_b32
    CHECK_EQ(movS0.dst[0].code, 0);       // v0
    CHECK_EQ(movS0.src[0].code, 0);       // code 0 = s0
    CHECK_EQ(static_cast<uint32_t>(movS0.src[0].field),
             static_cast<uint32_t>(OperandField::ScalarGpr));
    // v_mov_b32 v5, v44: src code 300 = the VectorGpr range
    // (normalized to the 0-255 register index, shadPS4).
    static const uint32_t v[1] = {(0x3Fu << 25) | (1u << 9) | (5u << 17) | 300u};
    const GcnInst movV = DecodeInstruction(v, 1);
    CHECK_EQ(static_cast<uint32_t>(movV.src[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(movV.src[0].code, 44);
}

TEST(gcn_inst_vintrp_interp_fields) {
    // v_interp_p1_f32 v2, v3, attr0.chan1 (VINTRP: op [17:16]=0,
    // vdst [25:18]=2, attr [15:10]=0, chan [9:8]=1, vsrc [7:0]=3).
    static const uint32_t code[1] = {0xC8080103u};
    const GcnInst inst = DecodeInstruction(code, 1);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::VINTRP);
    CHECK_EQ(inst.opcode, 0);
    CHECK_EQ(inst.vintrpAttr, 0);
    CHECK_EQ(inst.vintrpChan, 1);
    CHECK_EQ(inst.src[0].code, 3);
    CHECK_EQ(inst.dst[0].code, 2);
    CHECK_EQ(inst.lengthDwords, 1);
}

TEST(gcn_inst_walk_with_literals) {
    // The movie VS shape (L148/L149): the head token's literal + the
    // hash literal must be consumed so s_endpgm lands at d18.
    static const uint32_t vs[20] = {
        0xBEEB03FFu, 11,          0xBEFC03FFu, 0xEAC4ED47u, 0xBF960000u,
        0xEBF32000u, 0x80000100u, 0xD2BA0000u, 0x04010084u, 0xEBF12000u,
        0x80000500u, 0x7E000280u, 0xBF8C0F71u, 0xF80008CFu, 0x04030201u,
        0xBF8C0F70u, 0xF800020Fu, 0x00000605u, 0xBF810000u, 0x0001E8CDu,
    };
    CHECK_EQ(WalkInstructionsToEndpgm(vs, 20), 18);
}

TEST(gcn_inst_smrd_separates_offset_mode_and_register_pair) {
    const uint32_t words[] = {
        (0x18u << 27) | (10u << 22) | (8u << 15) | (6u << 9) | 0x120u,
        (0x18u << 27) | (2u << 22) | (16u << 15) | (5u << 9) | 0xffu,
        0x100u,
    };
    const auto immediate = DecodeInstruction(words, 3);
    CHECK_EQ(immediate.encoding, fl::shaders::InstEncoding::SMRD);
    CHECK_EQ(immediate.opcode, 10u);
    CHECK_EQ(immediate.dst[0].code, 8u);
    CHECK_EQ(immediate.src[0].code, 12u);
    CHECK(immediate.smrdImm);
    CHECK_EQ(immediate.smrdOffset, 32u);
    CHECK_EQ(immediate.smrdCount, 4u);
    CHECK_EQ(immediate.lengthDwords, 1u);

    const auto literal = DecodeInstruction(words + 1, 2);
    CHECK_EQ(literal.src[0].code, 10u);
    CHECK(!literal.smrdImm);
    CHECK(literal.hasLiteral);
    CHECK_EQ(literal.literalDword, 0x100u);
    CHECK_EQ(literal.lengthDwords, 2u);
}
