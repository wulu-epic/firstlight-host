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
// GnmPsStageRegisters (0x30 bytes = 12 dwords).  10 fields are in
// the public Gnm reference; the final two slots are named Reserved
// here (their semantics land with M3's PS input).
struct PsStageRegs {
    uint32_t pgm_lo;        // spi_shader_pgm_lo_ps (addr >> 8)
    uint32_t pgm_hi;        // spi_shader_pgm_hi_ps (addr >> 40)
    uint32_t rsrc1;         // spi_shader_pgm_rsrc1_ps
    uint32_t rsrc2;         // spi_shader_pgm_rsrc2_ps
    uint32_t z_format;      // spi_shader_z_format
    uint32_t col_format;    // spi_shader_col_format (GnmPsExportFormat)
    uint32_t ps_in_ena;     // spi_ps_input_ena
    uint32_t ps_in_addr;    // spi_ps_input_addr
    uint32_t ps_in_control; // spi_ps_in_control
    uint32_t baryc_cntl;    // spi_baryc_cntl
    uint32_t reserved0;     // (captured value 0x10)
    uint32_t reserved1;     // (captured value 0xf)
};

bool DecodePsStageRegs(const uint32_t* words, PsStageRegs* out);
uint64_t PsProgramAddr(const PsStageRegs& regs);

// Program address = (pgm_hi << 32 | pgm_lo) << 8 (256B aligned).
uint64_t VsProgramAddr(const VsStageRegs& regs);

}  // namespace fl::hle