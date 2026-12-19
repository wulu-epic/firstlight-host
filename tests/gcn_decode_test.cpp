// G4 (goal ladder): the GCN3 ISA stream decoder. The instruction
// ENCODING scheme follows shadPS4's frontend (GPL-2.0-or-later,
// src/shader_recompiler/frontend/decode.cpp) - the measured PS4
// ground truth. This first slice decodes the instruction STREAM:
// encoding classification, instruction length (32/64-bit), the
// per-encoding opcode field, and the OrbShdr binary-info tail walk.
// Operand-level decoding and the SPIR-V translation land with the
// translation slice.

#include "shaders/gcn_decode.h"

#include "test_harness.h"

using fl::shaders::DecodeEncoding;
using fl::shaders::DecodeInst;
using fl::shaders::EncodedInst;
using fl::shaders::InstEncoding;

namespace {

// The measured live anchors (PROGRESS.md L148): five families pinned
// in the movie VS, encoded here as synthetic single dwords. Same
// encodings, synthetic context (no game data in tests).
constexpr uint32_t kEndPgm = 0xBF810000u;    // SOPP opcode 1
constexpr uint32_t kWaitCnt = 0xBF8C0F71u;   // SOPP opcode 4
constexpr uint32_t kMovVcchi = 0xBEEB03FFu;  // the shader-head token
constexpr uint32_t kVop = 0x7E000280u;       // VOP1 family
constexpr uint32_t kExp = 0xF80008CFu;       // EXP family (64-bit)
constexpr uint32_t kMubuf = 0xE0F00200u;     // MUBUF family (64-bit)
constexpr uint32_t kMimg = 0xF0800701u;      // MIMG family (the movie PS sample)
constexpr uint32_t kMtbuf = 0xEBF32000u;     // MTBUF family (64-bit)
constexpr uint32_t kSopk = 0xBEFC03FFu;      // SOPK family (bit 28.. = B)

}  // namespace

TEST(gcn_decode_encoding_classification) {
    CHECK_EQ(DecodeEncoding(kEndPgm), InstEncoding::SOPP);
    CHECK_EQ(DecodeEncoding(kWaitCnt), InstEncoding::SOPP);
    CHECK_EQ(DecodeEncoding(kMovVcchi), InstEncoding::SOP1);
    CHECK_EQ(DecodeEncoding(kSopk), InstEncoding::SOP1);
    CHECK_EQ(DecodeEncoding(kVop), InstEncoding::VOP1);
    CHECK_EQ(DecodeEncoding(kExp), InstEncoding::EXP);
    CHECK_EQ(DecodeEncoding(kMubuf), InstEncoding::MUBUF);
    CHECK_EQ(DecodeEncoding(kMtbuf), InstEncoding::MTBUF);
}

TEST(gcn_decode_instruction_length_dwords) {
    CHECK_EQ(DecodeInst(kEndPgm).lengthDwords, 1);
    CHECK_EQ(DecodeInst(kWaitCnt).lengthDwords, 1);
    CHECK_EQ(DecodeInst(kMovVcchi).lengthDwords, 1);
    CHECK_EQ(DecodeInst(kVop).lengthDwords, 1);
    CHECK_EQ(DecodeInst(kMubuf).lengthDwords, 2);
    CHECK_EQ(DecodeInst(kExp).lengthDwords, 2);
    CHECK_EQ(DecodeInst(kMtbuf).lengthDwords, 2);
}

TEST(gcn_decode_opcode_extraction_per_encoding) {
    // SOPP: opcode = bits [22:16] (shadPS4 layout; S_WAITCNT = 12).
    CHECK_EQ(DecodeInst(kEndPgm).opcode, 1);    // S_ENDPGM
    CHECK_EQ(DecodeInst(kWaitCnt).opcode, 12);  // S_WAITCNT
    // VOP1: opcode = bits [16:9] (op 1 = V_MOV_B32).
    CHECK_EQ(DecodeInst(kVop).opcode, 1);
    // SOP1: opcode = bits [15:8] (op 3 = S_MOV_B64).
    CHECK_EQ(DecodeInst(kMovVcchi).opcode, 3);
}

TEST(gcn_decode_sop2_not_b64_measured_word) {
    // G12-331: the LDR display writer's second sample loop inverts
    // the exec mask - S_NOT_B64 EXEC, EXEC measured at writer d050
    // (0x8AFE7E1E = op 21<<23 | 126<<16 | 126<<8 | 30).
    const auto inst = DecodeInst(0x8AFE7E1Eu);
    CHECK(inst.encoding == InstEncoding::SOP2);
    CHECK_EQ(inst.opcode, 21);
    CHECK_EQ(inst.lengthDwords, 1);
}

TEST(gcn_decode_binary_info_tail_walk) {
    // The L148 law: the OrbShdr tail sits at (code[1] + 1) * 2 dwords
    // when code[0] is the s_mov_vcchi head token (the fast path),
    // else the magic scan finds it. The 'length' field = the code
    // length in BYTES (measured: VS 76 = 19 dwords, PS 240 = 60).
    static const uint32_t stream[30] = {
        kMovVcchi, 11,         kSopk,   0x529286b5, kEndPgm,
        0x7409ab21, 4,         0x802,   0x302,      0x1b0bca8,
        0,          0,         0,       0,          0,
        0,          0,         0,       0,          0,
        0,          0,         0,       0,
        0x5362724f, 0x07726468, 0x00004c45, 0x040c0102,
        0x7409ab21, 0,
    };
    const uint32_t headAt = fl::shaders::BinaryInfoOffset(stream, 30);
    CHECK_EQ(headAt, 24);
    CHECK_EQ(fl::shaders::CodeLengthBytes(stream, 30), 76);
    // The fast path and the scan agree when both are possible.
    static const uint32_t stream2[30] = {
        kSopk, 11,             kSopk,   0x529286b5, kEndPgm,
        0x7409ab21, 4,         0x802,   0x302,      0x1b0bca8,
        0,          0,         0,       0,          0,
        0,          0,         0,       0,          0,
        0,          0,         0,       0,
        0x5362724f, 0x07726468, 0x00004c45, 0x040c0102,
        0x7409ab21, 0,
    };
    CHECK_EQ(fl::shaders::BinaryInfoOffset(stream2, 30), 24);
    CHECK_EQ(fl::shaders::CodeLengthBytes(stream2, 30), 76);
}

TEST(gcn_decode_walk_terminates_at_endpgm) {
    // A synthetic mirror of the movie VS stream shape: the decoder
    // walks instructions and stops exactly on S_ENDPGM.
    static const uint32_t code[5] = {
        kMovVcchi, kSopk, kVop, kWaitCnt, kEndPgm,
    };
    const uint32_t endAt = fl::shaders::WalkToEndpgm(code, 5);
    CHECK_EQ(endAt, 4);
}
