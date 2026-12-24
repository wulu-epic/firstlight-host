#pragma once
#include <cstdint>
#include <vector>

#include "shaders/gcn_spirv.h"

namespace fl::hle {

// G4 (goal ladder): dump the shader binary at a decoded program
// address - the first measurement of the GCN->SPIR-V ladder. Bounded
// (a fixed cap on total dumps per process) and logged, never silent.
// rsrc1/rsrc2 are the SPI_SHADER_PGM_RSRC1/2 values beside the program
// (they encode the resource allocation the ISA decode needs).
void DumpShaderProgram(const char* stage, uint64_t addr, uint32_t rsrc1,
                       uint32_t rsrc2, bool bypassCap = false,
                       bool translationFailure = false);

// G5: translate the program at a live guest address (the same decode
// the dump performs, without the logging). Returns false outside the
// movie subset. The caller's translation interface (the descriptor
// bindings the module declares) reaches the module - a null pointer
// keeps the stage's default interface (E116: the renderer's VkBuffer
// contract also lives here, not only in the translator's tests).
bool TranslateProgram(uint64_t addr, bool isPs,
                      std::vector<uint32_t>* out,
                      const fl::shaders::VsSpirvIntr* vsIface = nullptr,
                      const fl::shaders::GcnSpirvIntr* psIface = nullptr);

// GnmVsStageRegisters (the register-state blob the game hands to
// sceGnmSetVsShader / UpdateVsShader). 7 dwords, little-endian.
struct VsStageRegs {
    uint32_t pgm_lo; // spi_shader_pgm_lo_vs (addr >> 8)
    uint32_t pgm_hi; // spi_shader_pgm_hi_vs (addr >> 40)
    uint32_t rsrc1; // spi_shader_pgm_rsrc1_vs
    uint32_t rsrc2; // spi_shader_pgm_rsrc2_vs
    uint32_t vsout_config; // spi_vs_out_config
    uint32_t pos_format; // spi_shader_pos_format
    uint32_t vs_out_ctl; // pa_cl_vs_out_CNTL
};

bool DecodeVsStageRegs(const uint32_t* words, VsStageRegs* out);
// GnmPsStageRegisters (0x30 bytes = 12 dwords). 10 fields are in
// the public Gnm reference; the final two slots are named Reserved
// here (their semantics land with M3's PS input).
struct PsStageRegs {
    uint32_t pgm_lo; // spi_shader_pgm_lo_ps (addr >> 8)
    uint32_t pgm_hi; // spi_shader_pgm_hi_ps (addr >> 40)
    uint32_t rsrc1; // spi_shader_pgm_rsrc1_ps
    uint32_t rsrc2; // spi_shader_pgm_rsrc2_ps
    uint32_t z_format; // spi_shader_z_format
    uint32_t col_format; // spi_shader_col_format (GnmPsExportFormat)
    uint32_t ps_in_ena; // spi_ps_input_ena
    uint32_t ps_in_addr; // spi_ps_input_addr
    uint32_t ps_in_control; // spi_ps_in_control
    uint32_t baryc_cntl; // spi_baryc_cntl
    uint32_t reserved0; // (captured value 0x10)
    uint32_t reserved1; // (captured value 0xf)
};

bool DecodePsStageRegs(const uint32_t* words, PsStageRegs* out);
uint64_t PsProgramAddr(const PsStageRegs& regs);

// Program address = (pgm_hi << 32 | pgm_lo) << 8 (256B aligned).
uint64_t VsProgramAddr(const VsStageRegs& regs);

void EmitVsShaderRegisters(uint32_t* buffer, uint32_t capacity,
                           uint64_t payload, uint32_t modifier);
void EmitPsShaderRegisters(uint32_t* buffer, uint32_t capacity, uint64_t payload);

// GnmEsStageRegisters (0x10 bytes = 4 dwords): export shader stage
// (hull-shader predecessor). ABI layout pinned from the published Gnm
// reference (opengnm); NOT yet cross-verified against a live boot
// capture (this game's splash-only boot likely never exercises ES).
struct EsStageRegs {
    uint32_t pgm_lo; // spi_shader_pgm_lo_es (addr >> 8)
    uint32_t pgm_hi; // spi_shader_pgm_hi_es (addr >> 40)
    uint32_t rsrc1;  // spi_shader_pgm_rsrc1_es
    uint32_t rsrc2;  // spi_shader_pgm_rsrc2_es
};

bool DecodeEsStageRegs(const uint32_t* words, EsStageRegs* out);
uint64_t EsProgramAddr(const EsStageRegs& regs);

// GnmLsStageRegisters (0x10 bytes = 4 dwords): local shader stage.
struct LsStageRegs {
    uint32_t pgm_lo; // spi_shader_pgm_lo_ls (addr >> 8)
    uint32_t pgm_hi; // spi_shader_pgm_hi_ls (addr >> 40)
    uint32_t rsrc1;  // spi_shader_pgm_rsrc1_ls
    uint32_t rsrc2;  // spi_shader_pgm_rsrc2_ls
};

bool DecodeLsStageRegs(const uint32_t* words, LsStageRegs* out);
uint64_t LsProgramAddr(const LsStageRegs& regs);

// GnmHsStageRegisters (0x1C bytes = 7 dwords): hull shader stage
// (tessellation) - carries tess-factor params / max / min levels.
struct HsStageRegs {
    uint32_t pgm_lo;         // spi_shader_pgm_lo_hs (addr >> 8)
    uint32_t pgm_hi;         // spi_shader_pgm_hi_hs (addr >> 40)
    uint32_t rsrc1;          // spi_shader_pgm_rsrc1_hs
    uint32_t rsrc2;          // spi_shader_pgm_rsrc2_hs
    uint32_t vgttfparam;     // vgt_tf_param (tessellation factor params)
    uint32_t max_tess_level; // vgt_hs_max_tess_level
    uint32_t min_tess_level; // vgt_hs_min_tess_level
};

bool DecodeHsStageRegs(const uint32_t* words, HsStageRegs* out);
uint64_t HsProgramAddr(const HsStageRegs& regs);

// GnmCsStageRegisters (0x1C bytes = 7 dwords): compute shader stage
// (thread-group dimensions x/y/z).
struct CsStageRegs {
    uint32_t pgm_lo;       // compute_pgm_lo (addr >> 8)
    uint32_t pgm_hi;       // compute_pgm_hi (addr >> 40)
    uint32_t rsrc1;        // compute_pgm_rsrc1
    uint32_t rsrc2;        // compute_pgm_rsrc2
    uint32_t num_thread_x; // compute_num_thread_x
    uint32_t num_thread_y; // compute_num_thread_y
    uint32_t num_thread_z; // compute_num_thread_z
};

bool DecodeCsStageRegs(const uint32_t* words, CsStageRegs* out);
uint64_t CsProgramAddr(const CsStageRegs& regs);
bool EmitCsShaderRegisters(uint32_t* buffer, uint32_t capacity,
                           uint64_t payload, uint32_t modifier);

} // namespace fl::hle
