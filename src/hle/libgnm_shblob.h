#pragma once
#include <cstdint>

namespace fl::hle {

// GnmVsStageRegisters (the register-state blob the game hands to
// sceGnmSetVsShader / UpdateVsShader). 7 dwords, little-endian.
struct VsStageRegs {
    uint32_t pgm_lo;       // spi_shader_pgm_lo_vs (addr >> 8)
    uint32_t pgm_hi;       // spi_shader_pgm_hi_vs (addr >> 40)
    uint32_t rsrc1;        // spi_shader_pgm_rsrc1_vs
    uint32_t rsrc2;        // spi_shader_pgm_rsrc2_vs
    uint32_t vsout_config; // spi_vs_out_config
    uint32_t pos_format;   // spi_shader_pos_format
    uint32_t vs_out_ctl;   // pa_cl_vs_out_CNTL
};

bool DecodeVsStageRegs(const uint32_t* words, VsStageRegs* out);

// Program address = (pgm_hi << 32 | pgm_lo) << 8 (256B aligned).
uint64_t VsProgramAddr(const VsStageRegs& regs);

}  // namespace fl::hle