#include "libgnm_shblob.h"

#include "base/log.h"
#include "libgnm_queue.h"
#include "libgnm_regstate.h"
#include "shaders/gcn_inst.h"
#include "shaders/gcn_names.h"
#include "shaders/gcn_spirv.h"
#include "shaders/shader_cache.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace fl::hle {
namespace {

// Every stage's program address uses the same reconstruction:
// (pgm_hi << 32 | pgm_lo) << 8 (256B-aligned, GNM_ALIGNMENT_SHADER_BYTES).
uint64_t ProgramAddrFrom(uint32_t pgmLo, uint32_t pgmHi) {
    const uint64_t joined = (static_cast<uint64_t>(pgmHi) << 32) |
                           static_cast<uint64_t>(pgmLo);
    return joined << 8;
}

void RegisterPacket(uint32_t*& dst, uint32_t opcode, uint32_t first,
                    std::initializer_list<uint32_t> values) {
    *dst++ = 0xc0000000u | (static_cast<uint32_t>(values.size()) << 16) | (opcode << 8);
    *dst++ = first;
    for (const uint32_t value : values) *dst++ = value;
}

void PadRegisterSpan(uint32_t* dst, uint32_t* end) {
    const auto remaining = static_cast<uint32_t>(end - dst);
    if (remaining == 0) return;
    if (remaining == 1) {
        *dst = 0x80000000u;  // single-word type-2 padding
        return;
    }
    *dst++ = 0xc0001000u | ((remaining - 2) << 16);
    while (dst != end) *dst++ = 0;
}

} // namespace

void DumpShaderProgram(const char* stage, uint64_t addr, uint32_t rsrc1,
                       uint32_t rsrc2) {
    // Bounded + deduped per stage: the emitters re-fire every frame
    // with the same programs (plain arrays; the render thread is the
    // only emitter in practice, races are a duplicate dump at worst).
    static unsigned dumpedVs = 0;
    static unsigned dumpedPs = 0;
    static uint64_t seenVs[4] = {};
    static uint64_t seenPs[4] = {};
    const bool isPs = stage[0] == 'P';
    unsigned& cap = isPs ? dumpedPs : dumpedVs;
    uint64_t* seen = isPs ? seenPs : seenVs;
    for (int k = 0; k < 4; ++k) {
        if (seen[k] == addr) return;  // already dumped this address
        if (seen[k] == 0) {
            seen[k] = addr;
            break;
        }
    }
    if (++cap > 3) return;
    if (!fl::hle::ReadableRange(addr, 8192)) {
        FL_LOG("[g4-prog] %s @%llx unreadable", stage,
               static_cast<unsigned long long>(addr));
        return;
    }
    FL_LOG("[g4-prog] %s @%llx rsrc1=%08x rsrc2=%08x:", stage,
           static_cast<unsigned long long>(addr), rsrc1, rsrc2);
    const uint32_t* w = reinterpret_cast<const uint32_t*>(addr);
    // E2: scan for the OrbShdr binary-info tail ('OrbS' 'hdr\x07')
    // - it replaces guessing the shader length.
    int tailAt = -1;
    for (int q = 4; q + 1 < 2048; ++q) {
        if (w[q] == 0x5362724fu && w[q + 1] == 0x07726468u) {
            tailAt = q;
            break;
        }
    }
    if (tailAt < 0) {
        FL_LOG("[g4-prog] %s: no OrbShdr within 8KB", stage);
        return;
    }
    FL_LOG("[g4-prog] %s: code dwords=%d, header @d%d:", stage,
           tailAt, tailAt);
    for (int q = tailAt; q < tailAt + 24 && q < 2048; q += 8) {
        FL_LOG(
            "[g4-prog]   h%02d.. %08x %08x %08x %08x %08x %08x %08x %08x",
            q, w[q], w[q + 1], w[q + 2], w[q + 3], w[q + 4], w[q + 5],
            w[q + 6], w[q + 7]);
    }
    // The full instruction stream (bounded by the header position).
    for (int q = 0; q < tailAt; q += 8) {
        FL_LOG(
            "[g4-prog]   d%03d.. %08x %08x %08x %08x %08x %08x %08x %08x",
            q, w[q], w[q + 1], w[q + 2], w[q + 3], w[q + 4], w[q + 5],
            w[q + 6], w[q + 7]);
    }
    // Decoded instruction walk (uses the operand-level decoder; stops
    // at s_endpgm or the code boundary; literal dwords are consumed).
    const uint32_t endpgmAt = fl::shaders::WalkInstructionsToEndpgm(
        w, tailAt);
    fl::shaders::GcnInst isa[64];
    uint32_t isaCount = 0;
    for (uint32_t d = 0; d < endpgmAt && isaCount < 64;) {
        const fl::shaders::GcnInst inst =
            fl::shaders::DecodeInstruction(w + d, tailAt - d);
        if (inst.encoding == fl::shaders::InstEncoding::SOPP &&
            inst.opcode == 1) {
            break;
        }
        FL_LOG("[g4-prog]   isa d%03u %08x len=%u %s", d,
               static_cast<uint32_t>(inst.hex & 0xFFFFFFFFu),
               inst.lengthDwords,
               fl::shaders::OpcodeName(inst.encoding, inst.opcode));
        isa[isaCount++] = inst;
        d += inst.lengthDwords;
    }
    // The SPIR-V translation (both stages; the movie pair's
    // subset). Cached per (program hash, layout hash) - a shader
    // the engine re-references never retranslates (architecture.md
    // "on first sight (cached)").
    if (isaCount > 0 && isaCount < 64) {
        std::vector<uint32_t> module;
        const bool translated = fl::shaders::TranslateCached(
            isa, isaCount, isPs, &module);
        if (translated) {
            // Structural self-check: every op's word count covers it.
            size_t i = 5;
            while (i < module.size()) {
                const uint32_t wc = module[i] >> 16;
                if (wc == 0 || i + wc > module.size()) break;
                i += wc;
            }
            FL_LOG("[g4-spirv] %s @%x words=%zu walkOk=%d", stage, addr,
                   module.size(), i == module.size() ? 1 : 0);
            // TEMP (g4 slice 6 FACT loop): env-gated module dump for
            // the offline driver-acceptance debugging.
            const char* dumpDir = std::getenv("FL_DUMP_SPIRV");
            if (dumpDir != nullptr) {
                char pth[256];
                std::snprintf(pth, sizeof(pth),
                              "%s/fl_%s_%x.spv", dumpDir, stage, addr);
                FILE* f = std::fopen(pth, "wb");
                if (f != nullptr) {
                    std::fwrite(module.data(), 4, module.size(), f);
                    std::fclose(f);
                    FL_LOG("[g4-spirv] dumped %s", pth);
                }
            }
        } else {
            FL_LOG("[g4-spirv] %s @%x TRANSLATE FAILED (outside the "
                   "movie subset)", stage, addr);
        }
    }
}

// G5: translate the program at a live guest address - the same decode
// the dump performs (the OrbShdr tail bounds the code, the operand-
// level walk to s_endpgm), without the logging. Returns false outside
// the movie subset. The renderer's pipeline builder consumes this.
bool TranslateProgram(uint64_t addr, bool isPs,
                      std::vector<uint32_t>* out,
                      const fl::shaders::VsSpirvIntr* vsIface,
                      const fl::shaders::GcnSpirvIntr* psIface) {
    // (revert with investigation 11) bounded failure diagnostics: the
    // chain pairs never translated before, so name the failing stage.
    static unsigned dbgLogged = 0;
    const auto dbg = [&](const char* what) {
        if (dbgLogged++ < 6) {
            FL_LOG("[g7-shdbg] %s isPs=%d addr=%llx", what, isPs ? 1 : 0,
                   static_cast<unsigned long long>(addr));
        }
    };
    if (out == nullptr || !fl::hle::ReadableRange(addr, 8192)) {
        dbg("unreadable");
        return false;
    }
    const uint32_t* w = reinterpret_cast<const uint32_t*>(addr);
    int tailAt = -1;
    for (int q = 4; q + 1 < 2048; ++q) {
        if (w[q] == 0x5362724fu && w[q + 1] == 0x07726468u) {
            tailAt = q;
            break;
        }
    }
    if (tailAt < 0) {
        dbg("no-orbshdr-magic");
        return false;
    }
    const uint32_t endpgmAt =
        fl::shaders::WalkInstructionsToEndpgm(w, tailAt);
    std::vector<fl::shaders::GcnInst> isa;
    isa.reserve(endpgmAt);
    for (uint32_t d = 0; d < endpgmAt;) {
        const auto inst = fl::shaders::DecodeInstruction(w + d, endpgmAt - d);
        if (inst.lengthDwords > endpgmAt - d) {
            dbg("decode-overrun");
            return false;
        }
        isa.push_back(inst);
        d += inst.lengthDwords;
    }
    const bool ok = fl::shaders::TranslateCached(
        isa.data(), static_cast<uint32_t>(isa.size()), isPs, out, nullptr,
        vsIface, psIface);
    // (revert with investigation 11) success-path stream dump for the
    // chain video-present PS: the dataflow evidence for the VOP2
    // operand semantics (the SPIR-V showed the matrix results being
    // overwritten by literal moves).
    static const bool dumpOk = std::getenv("FL_G7_SHDBG_OK") != nullptr;
    if (ok && dumpOk && dbgLogged < 2 &&
        isPs && addr == 0x16da94400ull) {
        // The census: which encodings appear and which shapes the PS
        // subset would reject (VOP3-only ops, MIMG non-sample, SMRD
        // bases outside the declared iface, VINTRP attrs).
        unsigned encCount[18] = {};
        unsigned vop3Ops[8] = {};
        unsigned mimgOps[8] = {};
        unsigned smrdBase = 0xffffffff;
        unsigned vintrpAttr = 0xffffffff;
        unsigned smrdCount = 0;
        for (const auto& inst : isa) {
            const unsigned e = static_cast<unsigned>(inst.encoding);
            if (e < 18) ++encCount[e];
            if (inst.encoding == fl::shaders::InstEncoding::VOP3) {
                if (inst.opcode < 512 && vop3Ops[inst.opcode & 7] < 255) {
                    ++vop3Ops[inst.opcode & 7];
                }
            } else if (inst.encoding == fl::shaders::InstEncoding::MIMG) {
                if ((inst.opcode & 7) < 8) ++mimgOps[inst.opcode & 7];
            } else if (inst.encoding == fl::shaders::InstEncoding::SMRD) {
                ++smrdCount;
                if (smrdBase == 0xffffffff) smrdBase = inst.src[0].code;
            } else if (inst.encoding == fl::shaders::InstEncoding::VINTRP) {
                if (vintrpAttr == 0xffffffff) vintrpAttr = inst.vintrpAttr;
            }
        }
        FL_LOG("[g7-shdbg] FAIL addr=%llx isPs=%d enc: sopp=%u vop1=%u "
               "vopc=%u vop2=%u vop3=%u smrd=%u vintrp=%u mimg=%u exp=%u | "
               "vop3op0=%u vop3op1=%u mimgop=%u smrdBase=%x smrdN=%u "
               "vintrpAttr=%x",
               static_cast<unsigned long long>(addr), isPs ? 1 : 0,
               encCount[1], encCount[5], encCount[6], encCount[7],
               encCount[8], encCount[11], encCount[10], encCount[15],
               encCount[16],
               vop3Ops[0], vop3Ops[1], mimgOps[0], smrdBase, smrdCount,
               vintrpAttr);
        // The instruction stream (bounded): the dataflow decides the
        // fix shape (SMRD as dead descriptor fetch vs live constants).
        unsigned shown = 0;
        for (const auto& inst : isa) {
            if (shown++ >= 64) break;
            FL_LOG("[g7-shdbg]   [%2u] hex=%016llx enc=%u op=%u dst=%x "
                   "src0=%x/%u src1=%x/%u src2=%x/%u src3=%x/%u "
                   "smrdOff=%x imm=%d n=%u lit=%u",
                   shown,
                   static_cast<unsigned long long>(inst.hex),
                   static_cast<unsigned>(inst.encoding), inst.opcode,
                   inst.dst[0].code,
                   inst.src[0].code, static_cast<unsigned>(inst.src[0].field),
                   inst.src[1].code, static_cast<unsigned>(inst.src[1].field),
                   inst.src[2].code, static_cast<unsigned>(inst.src[2].field),
                   inst.src[3].code, static_cast<unsigned>(inst.src[3].field),
                   inst.smrdOffset, inst.smrdImm ? 1 : 0, inst.smrdCount,
                   inst.hasLiteral ? inst.literalDword : 0);
        }
        ++dbgLogged;
    }
    return ok;
}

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

void EmitVsShaderRegisters(uint32_t* buffer, uint32_t capacity,
                           uint64_t payload, uint32_t modifier) {
    constexpr uint32_t kRealWords = 15;
    if (buffer == nullptr || capacity < kRealWords ||
        !ReadableRange(payload, 7 * sizeof(uint32_t))) return;
    VsStageRegs vs{};
    if (!DecodeVsStageRegs(reinterpret_cast<const uint32_t*>(payload), &vs)) return;
    constexpr uint32_t kModifierMask = 0x030003c0u;
    if (modifier != 0 && (modifier & ~kModifierMask) == 0) {
        vs.rsrc1 = (vs.rsrc1 & ~kModifierMask) | modifier;
    }
    auto* dst = buffer;
    RegisterPacket(dst, 0x76, 0x48, {vs.pgm_lo, vs.pgm_hi, vs.rsrc1, vs.rsrc2});
    RegisterPacket(dst, 0x69, 0x207, {vs.vs_out_ctl});
    RegisterPacket(dst, 0x69, 0x1b1, {vs.vsout_config});
    RegisterPacket(dst, 0x69, 0x1c3, {vs.pos_format});
    PadRegisterSpan(dst, buffer + capacity);
    RegStateOnSetVs(vs);
    DumpShaderProgram("VS", VsProgramAddr(vs), vs.rsrc1, vs.rsrc2);
}

void EmitPsShaderRegisters(uint32_t* buffer, uint32_t capacity, uint64_t payload) {
    constexpr uint32_t kRealWords = 26;
    if (buffer == nullptr || capacity < kRealWords ||
        !ReadableRange(payload, 12 * sizeof(uint32_t))) return;
    PsStageRegs ps{};
    if (!DecodePsStageRegs(reinterpret_cast<const uint32_t*>(payload), &ps)) return;
    auto* dst = buffer;
    RegisterPacket(dst, 0x76, 0x08, {ps.pgm_lo, ps.pgm_hi, ps.rsrc1, ps.rsrc2});
    RegisterPacket(dst, 0x69, 0x1c4, {ps.z_format, ps.col_format});
    RegisterPacket(dst, 0x69, 0x1b3, {ps.ps_in_ena, ps.ps_in_addr});
    RegisterPacket(dst, 0x69, 0x1b6, {ps.ps_in_control});
    RegisterPacket(dst, 0x69, 0x1b8, {ps.baryc_cntl});
    RegisterPacket(dst, 0x69, 0x203, {ps.reserved0});  // DB_SHADER_CONTROL
    RegisterPacket(dst, 0x69, 0x08f, {ps.reserved1});  // CB_SHADER_MASK
    PadRegisterSpan(dst, buffer + capacity);
    RegStateOnSetPs(ps);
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
