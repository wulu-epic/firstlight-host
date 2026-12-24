// G4/G12: the shadPS4 opcode-name tables (gcn_names). The pairs cover the
// movie shader surface plus the newly named atlas-producer opcodes; each name
// is shadPS4's frontend/opcodes.h spelling. Synthetic only - the codes
// exercise the table, not game data.

#include "shaders/gcn_names.h"

#include <string>

#include "test_harness.h"

using fl::shaders::InstEncoding;
using fl::shaders::OpcodeName;

TEST(gcn_names_movie_and_atlas_surface) {
    // One entry per movie-pair surface opcode plus the newly named G12
    // atlas-producer opcodes.
    struct Pair {
        InstEncoding encoding;
        uint32_t opcode;
        const char* name;
    };
    static const Pair pairs[] = {
        {InstEncoding::EXP, 0, "EXP"},
        {InstEncoding::MIMG, 1, "IMAGE_LOAD_MIP"},
        {InstEncoding::MIMG, 32, "IMAGE_SAMPLE"},
        {InstEncoding::MIMG, 39, "IMAGE_SAMPLE_LZ"},
        {InstEncoding::MTBUF, 1, "TBUFFER_LOAD_FORMAT_XY"},
        {InstEncoding::MTBUF, 3, "TBUFFER_LOAD_FORMAT_XYZW"},
        {InstEncoding::SMRD, 10, "S_BUFFER_LOAD_DWORDX4"},
        {InstEncoding::SMRD, 11, "S_BUFFER_LOAD_DWORDX8"},
        {InstEncoding::SMRD, 12, "S_BUFFER_LOAD_DWORDX16"},
        {InstEncoding::SOP1, 3, "S_MOV_B32"},
        {InstEncoding::SOP1, 4, "S_MOV_B64"},
        {InstEncoding::SOP1, 10, "S_WQM_B64"},
        {InstEncoding::SOPP, 12, "S_WAITCNT"},
        {InstEncoding::SOPP, 22, "S_TTRACEDATA"},
        {InstEncoding::SOPK, 21, "S_SETREG_IMM32_B32"},
        {InstEncoding::VINTRP, 0, "V_INTERP_P1_F32"},
        {InstEncoding::VINTRP, 1, "V_INTERP_P2_F32"},
        {InstEncoding::VOP1, 1, "V_MOV_B32"},
        {InstEncoding::VOP1, 37, "V_EXP_F32"},
        {InstEncoding::VOP1, 39, "V_LOG_F32"},
        {InstEncoding::VOP1, 51, "V_SQRT_F32"},
        {InstEncoding::VOP2, 0, "V_CNDMASK_B32"},
        {InstEncoding::VOP2, 3, "V_ADD_F32"},
        {InstEncoding::VOP2, 8, "V_MUL_F32"},
        {InstEncoding::VOP2, 27, "V_AND_B32"},
        {InstEncoding::VOP2, 31, "V_MAC_F32"},
        {InstEncoding::VOP2, 32, "V_MADMK_F32"},
        {InstEncoding::VOP2, 33, "V_MADAK_F32"},
        {InstEncoding::VOP2, 47, "V_CVT_PKRTZ_F16_F32"},
        {InstEncoding::VOPC, 6, "V_CMP_GE_F32"},
        // The VOP3 encoding uses shadPS4's unified opcode space: the
        // VOP2 window sits at 256..319, the VOP1 window at 384..447.
        {InstEncoding::VOP3, 303, "V_CVT_PKRTZ_F16_F32"},
        {InstEncoding::VOP3, 321, "V_MAD_F32"},
        {InstEncoding::VOP3, 349, "V_SAD_U32"},
        {InstEncoding::VOP3, 423, "V_LOG_F32"},
    };
    for (const Pair& p : pairs) {
        const char* name = OpcodeName(p.encoding, p.opcode);
        CHECK(name != nullptr);
        CHECK_EQ(std::string(name), std::string(p.name));
    }
}

TEST(gcn_names_unknown_returns_nullptr) {
    CHECK(OpcodeName(InstEncoding::VOP2, 200) == nullptr);
    CHECK(OpcodeName(InstEncoding::SOPP, 27) == nullptr);
    CHECK(OpcodeName(InstEncoding::Illegal, 0) == nullptr);
}

TEST(gcn_names_covers_sopp_and_vintrp_families) {
    // The small families are complete: SOPP 0..26 and VINTRP 0..2.
    for (uint32_t op = 0; op <= 26; ++op) {
        CHECK((OpcodeName(InstEncoding::SOPP, op) != nullptr) == (op != 3));
    }
    CHECK_EQ(std::string(OpcodeName(InstEncoding::SOPP, 4)), std::string("S_CBRANCH_SCC0"));
    CHECK_EQ(std::string(OpcodeName(InstEncoding::SOPP, 9)), std::string("S_CBRANCH_EXECNZ"));
    for (uint32_t op = 0; op <= 2; ++op) {
        CHECK(OpcodeName(InstEncoding::VINTRP, op) != nullptr);
    }
    CHECK_EQ(std::string(OpcodeName(InstEncoding::SOPP, 1)),
             std::string("S_ENDPGM"));
    CHECK_EQ(std::string(OpcodeName(InstEncoding::VINTRP, 2)),
             std::string("V_INTERP_MOV_F32"));
}
