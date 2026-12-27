// G4: the operand-level GCN instruction decode (gcn_inst). Synthetic
// fixtures built from the shadPS4 field layouts; the encodings are
// the live-anchored ones (L148/L149) - no game data in tests.

#include "shaders/gcn_inst.h"
#include "shaders/gcn_names.h"

#include <string_view>

#include "test_harness.h"

using fl::shaders::DecodeInstruction;
using fl::shaders::GcnInst;
using fl::shaders::OperandField;
using fl::shaders::WalkInstructionsToEndpgm;

TEST(gcn_scalar_buffer_use_distinguishes_loads_from_literals_and_fetches) {
    const uint32_t plain[] = {0xbeeb03ff, 0xc284051c, 0xebf32000,
                              0x80000100, 0xbf810000};
    const uint32_t scalar[] = {0xc284051c, 0xbf810000};
    CHECK(!fl::shaders::UsesScalarBufferLoads(plain));
    CHECK(fl::shaders::UsesScalarBufferLoads(scalar));
}

TEST(gcn_inst_g12_vop2_add_reads_sgpr_and_vgpr) {
    // Captured #22 VS d024: V_ADD_F32 v22, s24, v5. In this VOP2
    // form src0 is a 9-bit SGPR-capable selector; src1 is a VGPR selector.
    static const uint32_t code[] = {0x062C0A18u};
    const GcnInst inst = DecodeInstruction(code, 1);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::VOP2);
    CHECK_EQ(inst.opcode, 3u);
    CHECK_EQ(inst.dst[0].code, 22u);
    CHECK_EQ(static_cast<uint32_t>(inst.src[0].field),
             static_cast<uint32_t>(OperandField::ScalarGpr));
    CHECK_EQ(inst.src[0].code, 24u);
    CHECK_EQ(static_cast<uint32_t>(inst.src[1].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.src[1].code, 5u);
}

TEST(gcn_inst_vop2_madmk_additional_literal) {
    // PS4/GFX7 v_madmk_f32 (VOP2 op 32) carries an additional literal
    // dword for K; the walker must consume it before reaching s_endpgm.
    static const uint32_t code[3] = {0x4002012Cu, 0x3F800000u, 0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 3);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::VOP2);
    CHECK_EQ(inst.opcode, 32);  // V_MADMK_F32
    CHECK_EQ(inst.lengthDwords, 2);
    CHECK_EQ(inst.srcCount, 3);
    CHECK_EQ(static_cast<uint32_t>(inst.src[2].field),
             static_cast<uint32_t>(OperandField::LiteralConst));
    CHECK_EQ(inst.src[2].code, 0x3F800000u);
    CHECK_EQ(WalkInstructionsToEndpgm(code, 3), 2);
}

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
    // Captured PS #11 d10 (log G12-61): IMAGE_SAMPLE_LZ with vaddr=v7,
    // vdata=v11, srsrc slot4, and sampler slot2. Selector fields occupy
    // bits [52:48]/[57:53]; vdata also lands in dst[0] (shadPS4).
    static const uint32_t code[3] = {0xF09C0800u, 0x00440B07u,
                                     0xBF810000u};
    const GcnInst inst = DecodeInstruction(code, 3);
    CHECK_EQ(inst.encoding, fl::shaders::InstEncoding::MIMG);
    CHECK_EQ(inst.opcode, 39u);  // IMAGE_SAMPLE_LZ
    CHECK_EQ(static_cast<uint32_t>(inst.src[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.src[0].code, 7u);   // vaddr = v7
    CHECK_EQ(static_cast<uint32_t>(inst.src[1].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.src[1].code, 11u);  // vdata = v11
    CHECK_EQ(static_cast<uint32_t>(inst.src[2].field),
             static_cast<uint32_t>(OperandField::ScalarGpr));
    CHECK_EQ(inst.src[2].code, 4u);   // srsrc slot4 -> s16
    CHECK_EQ(static_cast<uint32_t>(inst.src[3].field),
             static_cast<uint32_t>(OperandField::ScalarGpr));
    CHECK_EQ(inst.src[3].code, 2u);   // ssamp slot2 -> s8
    CHECK_EQ(static_cast<uint32_t>(inst.dst[0].field),
             static_cast<uint32_t>(OperandField::VectorGpr));
    CHECK_EQ(inst.dst[0].code, 11u);  // vdata = v11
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
    CHECK_EQ(inst.mtbufDfmt, 14u);
    CHECK_EQ(inst.mtbufNfmt, 7u);
    CHECK_EQ(inst.lengthDwords, 2);
}

TEST(gcn_inst_gfx7_buffer_stores_use_storage_resource_slots) {
    using fl::shaders::InstEncoding;
    const uint32_t typed[] = {0xe0102000u, 0x80020100u};
    const auto argument = DecodeInstruction(typed, 2);
    CHECK_EQ(argument.encoding, InstEncoding::MUBUF);
    CHECK_EQ(argument.opcode, 4u);
    CHECK_EQ(argument.src[2].code * 4, 8u);
    CHECK_EQ(argument.src[1].code, 1u);
    CHECK_TRUE(argument.bufIdxen);
    const uint32_t untyped[] = {0xe0742000u, 0x80010406u};
    const auto pair = DecodeInstruction(untyped, 2);
    CHECK_EQ(pair.encoding, InstEncoding::MUBUF);
    CHECK_EQ(pair.opcode, 0x1du);
    CHECK_EQ(pair.src[2].code * 4, 4u);
    const char* name = fl::shaders::OpcodeName(pair.encoding, pair.opcode);
    CHECK(name != nullptr);
    CHECK_EQ(std::string_view(name), "BUFFER_STORE_DWORDX2");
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

    // G12-61 PS #11 d006/d308: two immediate SMRD loads from user-data
    // pointer s12:s13 populate the image descriptor groups s16-s23 and
    // s20-s27 used by MIMG slots 4 and 5.
    static const uint32_t atlasLoads[] = {0xC0C80D00u, 0xC0CA0D08u};
    const auto slot4 = DecodeInstruction(atlasLoads, 1);
    CHECK_EQ(slot4.encoding, fl::shaders::InstEncoding::SMRD);
    CHECK_EQ(slot4.opcode, 3u);
    CHECK_EQ(slot4.dst[0].code, 16u);
    CHECK_EQ(slot4.src[0].code, 12u);
    CHECK(slot4.smrdImm);
    CHECK_EQ(slot4.smrdOffset, 0u);
    CHECK_EQ(slot4.smrdCount, 8u);
    const auto slot5 = DecodeInstruction(atlasLoads + 1, 1);
    CHECK_EQ(slot5.encoding, fl::shaders::InstEncoding::SMRD);
    CHECK_EQ(slot5.dst[0].code, 20u);
    CHECK_EQ(slot5.src[0].code, 12u);
    CHECK(slot5.smrdImm);
    CHECK_EQ(slot5.smrdOffset, 8u);
    CHECK_EQ(slot5.smrdCount, 8u);
}
