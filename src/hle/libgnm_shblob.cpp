#include "libgnm_shblob.h"

namespace fl::hle {
namespace {

// Every stage's program address uses the same reconstruction:
// (pgm_hi << 32 | pgm_lo) << 8 (256B-aligned, GNM_ALIGNMENT_SHADER_BYTES).
uint64_t ProgramAddrFrom(uint32_t pgmLo, uint32_t pgmHi) {
    const uint64_t joined = (static_cast<uint64_t>(pgmHi) << 32) |
                           static_cast<uint64_t>(pgmLo);
    return joined << 8;
}

} // namespace

bool DecodeVsStageRegs(const uint32_t* words, VsStageRegs* out) {
    if (words == nullptr || out == nullptr) return false;
    out->pgm_lo = words[0];
    out->pgm_hi = words[1];
    out->rsrc1 = words[2];
    out->rsrc2 = words[3];
    out->vsout_config = words[4];
    out->pos_format = words[5];
    out->vs_out_ctl = words[6];
    return true;
}

uint64_t VsProgramAddr(const VsStageRegs& regs) {
    return ProgramAddrFrom(regs.pgm_lo, regs.pgm_hi);
}

bool DecodePsStageRegs(const uint32_t* words, PsStageRegs* out) {
    if (words == nullptr || out == nullptr) return false;
    out->pgm_lo = words[0];
    out->pgm_hi = words[1];
    out->rsrc1 = words[2];
    out->rsrc2 = words[3];
    out->z_format = words[4];
    out->col_format = words[5];
    out->ps_in_ena = words[6];
    out->ps_in_addr = words[7];
    out->ps_in_control = words[8];
    out->baryc_cntl = words[9];
    out->reserved0 = words[10];
    out->reserved1 = words[11];
    return true;
}

uint64_t PsProgramAddr(const PsStageRegs& regs) {
    return ProgramAddrFrom(regs.pgm_lo, regs.pgm_hi);
}

bool DecodeEsStageRegs(const uint32_t* words, EsStageRegs* out) {
    if (words == nullptr || out == nullptr) return false;
    out->pgm_lo = words[0];
    out->pgm_hi = words[1];
    out->rsrc1 = words[2];
    out->rsrc2 = words[3];
    return true;
}

uint64_t EsProgramAddr(const EsStageRegs& regs) {
    return ProgramAddrFrom(regs.pgm_lo, regs.pgm_hi);
}

bool DecodeLsStageRegs(const uint32_t* words, LsStageRegs* out) {
    if (words == nullptr || out == nullptr) return false;
    out->pgm_lo = words[0];
    out->pgm_hi = words[1];
    out->rsrc1 = words[2];
    out->rsrc2 = words[3];
    return true;
}

uint64_t LsProgramAddr(const LsStageRegs& regs) {
    return ProgramAddrFrom(regs.pgm_lo, regs.pgm_hi);
}

bool DecodeHsStageRegs(const uint32_t* words, HsStageRegs* out) {
    if (words == nullptr || out == nullptr) return false;
    out->pgm_lo = words[0];
    out->pgm_hi = words[1];
    out->rsrc1 = words[2];
    out->rsrc2 = words[3];
    out->vgttfparam = words[4];
    out->max_tess_level = words[5];
    out->min_tess_level = words[6];
    return true;
}

uint64_t HsProgramAddr(const HsStageRegs& regs) {
    return ProgramAddrFrom(regs.pgm_lo, regs.pgm_hi);
}

bool DecodeCsStageRegs(const uint32_t* words, CsStageRegs* out) {
    if (words == nullptr || out == nullptr) return false;
    out->pgm_lo = words[0];
    out->pgm_hi = words[1];
    out->rsrc1 = words[2];
    out->rsrc2 = words[3];
    out->num_thread_x = words[4];
    out->num_thread_y = words[5];
    out->num_thread_z = words[6];
    return true;
}

uint64_t CsProgramAddr(const CsStageRegs& regs) {
    return ProgramAddrFrom(regs.pgm_lo, regs.pgm_hi);
}

} // namespace fl::hle