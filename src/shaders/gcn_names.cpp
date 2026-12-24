// G4/G12: opcode-name tables for the shadPS4 numbering (ADR-001 ground
// truth). Names are shadPS4's frontend/opcodes.h spellings; the VOP3
// encoding uses their unified opcode space (the VOP2 window at
// 256..319, the VOP1 window at 384..447, the VOP3-only ops in
// between and above). Coverage: the small SOPP/VINTRP families plus
// every movie-pair opcode (L150/L151) plus observed G12 producer opcodes;
// unknown pairs return nullptr.

#include "shaders/gcn_names.h"

namespace fl::shaders {

namespace {

// SOPP 0..26 (complete family).
const char* const kSoppNames[27] = {
    "S_NOP",          "S_ENDPGM",       "S_BRANCH",       nullptr,
    "S_CBRANCH_SCC0", "S_CBRANCH_SCC1", "S_CBRANCH_VCCZ", "S_CBRANCH_VCCNZ",
    "S_CBRANCH_EXECZ", "S_CBRANCH_EXECNZ", "S_BARRIER",   "S_SETKILL",
    "S_WAITCNT",      "S_SETHALT",      "S_SLEEP",        "S_SETPRIO",
    "S_SENDMSG",      "S_SENDMSGHALT",  "S_TRAP",         "S_ICACHE_INV",
    "S_INCPERFLEVEL", "S_DECPERFLEVEL", "S_TTRACEDATA",   "S_CBRANCH_CDBG_SCC0",
    "S_CBRANCH_CDBG_SCC1", "S_CBRANCH_CDBGSYS_SCC0",
    "S_CBRANCH_CDBGSYS_SCC1",
};

// VINTRP 0..2 (complete family).
const char* const kVintrpNames[3] = {
    "V_INTERP_P1_F32", "V_INTERP_P2_F32", "V_INTERP_MOV_F32",
};

const char* Sop1Name(uint32_t op) {
    switch (op) {
    case 3: return "S_MOV_B32";
    case 4: return "S_MOV_B64";
    case 10: return "S_WQM_B64";
    default: return nullptr;
    }
}

const char* SopkName(uint32_t op) {
    switch (op) {
    case 21: return "S_SETREG_IMM32_B32";
    default: return nullptr;
    }
}

const char* SmrdName(uint32_t op) {
    switch (op) {
    case 0: return "S_LOAD_DWORD";
    case 1: return "S_LOAD_DWORDX2";
    case 2: return "S_LOAD_DWORDX4";
    case 3: return "S_LOAD_DWORDX8";
    case 4: return "S_LOAD_DWORDX16";
    case 8: return "S_BUFFER_LOAD_DWORD";
    case 9: return "S_BUFFER_LOAD_DWORDX2";
    case 10: return "S_BUFFER_LOAD_DWORDX4";
    case 11: return "S_BUFFER_LOAD_DWORDX8";
    case 12: return "S_BUFFER_LOAD_DWORDX16";
    default: return nullptr;
    }
}

const char* Vop1Name(uint32_t op) {
    switch (op) {
    case 1: return "V_MOV_B32";
    case 37: return "V_EXP_F32";
    case 39: return "V_LOG_F32";
    case 51: return "V_SQRT_F32";
    default: return nullptr;
    }
}

const char* Vop2Name(uint32_t op) {
    switch (op) {
    case 0: return "V_CNDMASK_B32";
    case 3: return "V_ADD_F32";
    case 4: return "V_SUB_F32";
    case 5: return "V_SUBREV_F32";
    case 8: return "V_MUL_F32";
    case 15: return "V_MIN_F32";
    case 16: return "V_MAX_F32";
    case 22: return "V_LSHRREV_B32";
    case 27: return "V_AND_B32";
    case 31: return "V_MAC_F32";
    case 32: return "V_MADMK_F32";
    case 33: return "V_MADAK_F32";
    case 47: return "V_CVT_PKRTZ_F16_F32";
    default: return nullptr;
    }
}

const char* VopcName(uint32_t op) {
    switch (op) {
    case 6: return "V_CMP_GE_F32";
    default: return nullptr;
    }
}

// shadPS4's unified VOP3 opcode space.
const char* Vop3Name(uint32_t op) {
    if (op < 256) {
        return VopcName(op);  // the VOPC window
    }
    if (op < 320) {
        return Vop2Name(op - 256);  // the VOP2 window
    }
    switch (op) {
    case 321: return "V_MAD_F32";
    case 349: return "V_SAD_U32";  // VOP3-only
    default: break;
    }
    if (op < 448) {
        return Vop1Name(op - 384);  // the VOP1 window
    }
    return nullptr;
}

const char* MtbufName(uint32_t op) {
    switch (op) {
    case 1: return "TBUFFER_LOAD_FORMAT_XY";
    case 3: return "TBUFFER_LOAD_FORMAT_XYZW";
    default: return nullptr;
    }
}

const char* MimgName(uint32_t op) {
    switch (op) {
    case 1: return "IMAGE_LOAD_MIP";
    case 8: return "IMAGE_STORE";
    case 32: return "IMAGE_SAMPLE";
    case 39: return "IMAGE_SAMPLE_LZ";
    case 71: return "IMAGE_GATHER4_LZ";
    default: return nullptr;
    }
}

const char* MubufName(uint32_t op) {
    switch (op) {
    case 0: return "BUFFER_LOAD_FORMAT_X";
    case 1: return "BUFFER_LOAD_FORMAT_XY";
    case 2: return "BUFFER_LOAD_FORMAT_XYZ";
    case 3: return "BUFFER_LOAD_FORMAT_XYZW";
    case 4: return "BUFFER_STORE_FORMAT_X";
    case 5: return "BUFFER_STORE_FORMAT_XY";
    case 6: return "BUFFER_STORE_FORMAT_XYZ";
    case 7: return "BUFFER_STORE_FORMAT_XYZW";
    case 0x0c: return "BUFFER_LOAD_DWORD";
    case 0x0d: return "BUFFER_LOAD_DWORDX2";
    case 0x0e: return "BUFFER_LOAD_DWORDX4";
    case 0x0f: return "BUFFER_LOAD_DWORDX3";
    case 0x1c: return "BUFFER_STORE_DWORD";
    case 0x1d: return "BUFFER_STORE_DWORDX2";
    case 0x1e: return "BUFFER_STORE_DWORDX4";
    case 0x1f: return "BUFFER_STORE_DWORDX3";
    default: return nullptr;
    }
}

}  // namespace

const char* OpcodeName(InstEncoding encoding, uint32_t opcode) {
    switch (encoding) {
    case InstEncoding::SOP1: return Sop1Name(opcode);
    case InstEncoding::SOPP:
        return opcode < 27 ? kSoppNames[opcode] : nullptr;
    case InstEncoding::SOPK: return SopkName(opcode);
    case InstEncoding::VOP1: return Vop1Name(opcode);
    case InstEncoding::VOPC: return VopcName(opcode);
    case InstEncoding::VOP2: return Vop2Name(opcode);
    case InstEncoding::VOP3: return Vop3Name(opcode);
    case InstEncoding::VINTRP:
        return opcode < 3 ? kVintrpNames[opcode] : nullptr;
    case InstEncoding::SMRD: return SmrdName(opcode);
    case InstEncoding::MUBUF: return MubufName(opcode);
    case InstEncoding::MTBUF: return MtbufName(opcode);
    case InstEncoding::MIMG: return MimgName(opcode);
    case InstEncoding::EXP: return opcode == 0 ? "EXP" : nullptr;
    default: return nullptr;
    }
}

}  // namespace fl::shaders
