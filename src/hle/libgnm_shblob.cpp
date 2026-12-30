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
#include <mutex>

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

bool AtlasProgramTraceEnabled(uint64_t addr) {
    constexpr uint64_t kPrograms[] = {
        0x16dab7100ull, 0x16da8ab00ull, 0x16da8de00ull,
        0x16da99300ull, 0x16da9a000ull, 0x16da92800ull,
        // G12-329: the #41 upstream writer pair and the #42 skipped
        // fullscreen-triangle pair (the display-source chain). The
        // 17d9c00 writer identity shifts per boot (G12-328 saw
        // 16da91000, G12-329 saw 16da88700) - both are traced.
        0x16da91000ull, 0x16da9b000ull, 0x16da98f00ull,
        0x16da88700ull, 0x16da98a00ull,
        // G12-331: the LDR chain root (17a1f00 -> 17c9d00).
        0x16da8c000ull, 0x16da9a300ull,
        0x16daa0000ull,
        0x16da8e800ull,
        0x16da8e400ull,
        0x16da85100ull,
        // The first shader pair after the newly admitted HDR triangle.
        0x16da95700ull, 0x16daac500ull,
        0x16da97c00ull, 0x16da8ae00ull,
    };
    bool target = false;
    for (const uint64_t program : kPrograms) target |= program == addr;
    if (!target) return false;
#ifdef _WIN32
    char* value = nullptr;
    size_t size = 0;
    (void)_dupenv_s(&value, &size, "FL_G12_ATLAS_ROUTE");
    const bool enabled = value != nullptr && value[0] != '\0';
    std::free(value);
    return enabled;
#else
    const char* value = std::getenv("FL_G12_ATLAS_ROUTE");
    return value != nullptr && value[0] != '\0';
#endif
}

// The stage-register program pointer addresses the code, not necessarily the
// outer GnmShaderFileHeader. In atlas-trace mode only, search the readable
// prefix for the documented "Shdr" header and report its target mode byte.
void LogShaderContainerPrefix(const char* stage, uint64_t addr) {
    constexpr uint64_t kPrefixBytes = 64 * 1024;
    constexpr uint32_t kHeaderMagic = 0x72646853u; // "Shdr"
    if (addr < kPrefixBytes ||
        !ReadableRange(addr - kPrefixBytes, static_cast<size_t>(kPrefixBytes))) {
        FL_LOG("[g12-shdr-meta] scan %s @%llx prefix=unreadable", stage,
               static_cast<unsigned long long>(addr));
        return;
    }

    const auto* words = reinterpret_cast<const uint32_t*>(addr - kPrefixBytes);
    const auto* bytes = reinterpret_cast<const uint8_t*>(words);
    constexpr uint32_t kWordCount = static_cast<uint32_t>(kPrefixBytes / 4);
    uint32_t candidates = 0;
    for (uint32_t i = 0; i + 3 < kWordCount; ++i) {
        if (words[i] != kHeaderMagic) continue;
        const uint8_t* header = bytes + i * 4;
        const uint8_t headerDwords = header[9];
        if (headerDwords < 4 || headerDwords > 64) continue;
        const uint64_t headerAddr = addr - kPrefixBytes +
                                    static_cast<uint64_t>(i) * 4;
        FL_LOG("[g12-shdr-meta] candidate %s @%llx header=%llx type=%u "
               "header-dwords=%u aux=%02x targetgpumodes=%02x",
               stage, static_cast<unsigned long long>(addr),
               static_cast<unsigned long long>(headerAddr), header[8],
               headerDwords, header[10], header[11]);
        ++candidates;
    }
    FL_LOG("[g12-shdr-meta] scan %s @%llx prefix=65536 candidates=%u",
           stage, static_cast<unsigned long long>(addr), candidates);
}

} // namespace

void DumpShaderProgram(const char* stage, uint64_t addr, uint32_t rsrc1,
                       uint32_t rsrc2, bool bypassCap, bool translationFailure) {
    // Bounded + deduped per stage: the emitters re-fire every frame
    // with the same programs (plain arrays; the render thread is the
    // only emitter in practice, races are a duplicate dump at worst).
    static unsigned dumpedVs = 0;
    static unsigned dumpedPs = 0;
    static uint64_t seenVs[4] = {};
    static uint64_t seenPs[4] = {};
    static uint64_t tracedVs[32] = {};
    static uint64_t tracedPs[32] = {};
    static uint64_t tracedCs[32] = {};
    static std::mutex dumpHistoryMutex;
    const bool isPs = stage[0] == 'P';
    const bool isCs = stage[0] == 'C';
    {
        std::lock_guard lock(dumpHistoryMutex);
        if (bypassCap || translationFailure) {
            if (!translationFailure && !AtlasProgramTraceEnabled(addr)) return;
            uint64_t* traced = isCs ? tracedCs : isPs ? tracedPs : tracedVs;
            bool added = false;
            for (int k = 0; k < 32; ++k) {
                if (traced[k] == addr) return;
                if (traced[k] == 0) {
                    traced[k] = addr;
                    added = true;
                    break;
                }
            }
            if (!added) return;
        } else {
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
        }
    }
    if (!fl::hle::ReadableRange(addr, 8192)) {
        FL_LOG("[g4-prog] %s @%llx unreadable", stage,
               static_cast<unsigned long long>(addr));
        return;
    }
    if (bypassCap) LogShaderContainerPrefix(stage, addr);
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
    for (int q = tailAt; q < tailAt + 24 && q + 7 < 2048; q += 8) {
        FL_LOG(
            "[g4-prog]   h%02d.. %08x %08x %08x %08x %08x %08x %08x %08x",
            q, w[q], w[q + 1], w[q + 2], w[q + 3], w[q + 4], w[q + 5],
            w[q + 6], w[q + 7]);
    }
    // The full instruction stream (bounded by the header position).
    for (int q = 0; q < tailAt && q + 7 < 2048; q += 8) {
        FL_LOG(
            "[g4-prog]   d%03d.. %08x %08x %08x %08x %08x %08x %08x %08x",
            q, w[q], w[q + 1], w[q + 2], w[q + 3], w[q + 4], w[q + 5],
            w[q + 6], w[q + 7]);
    }
    // Decoded instruction walk (uses the operand-level decoder; stops
    // at s_endpgm or the code boundary; literal dwords are consumed).
    const uint32_t endpgmAt = fl::shaders::WalkInstructionsToEndpgm(
        w, tailAt);
    fl::shaders::GcnInst isa[256];
    uint32_t isaCount = 0;
    for (uint32_t d = 0; d < endpgmAt && isaCount < 256;) {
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
    if (!isCs && !translationFailure && isaCount > 0 && isaCount < 256) {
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
    // Value-carrying rejection stages (skill 7.4): one log per distinct
    // (address, reason) so the G12-59x mask-writer class names its
    // failure without flooding the log.
    const auto reject = [addr](const char* reason, uint32_t detail = 0) {
        struct Entry { uint64_t addr; const char* reason; uint32_t detail; };
        static Entry once[8]{};
        static size_t count = 0;
        for (size_t i = 0; i < count; ++i)
            if (once[i].addr == addr && once[i].reason == reason &&
                once[i].detail == detail) return;
        if (count < 8) once[count++] = {addr, reason, detail};
        FL_LOG("[shader-translate] rejected addr=%llx reason=%s detail=%x",
               static_cast<unsigned long long>(addr), reason, detail);
    };
    if (out == nullptr) {
        reject("null-out");
        return false;
    }
    if (!fl::hle::ReadableRange(addr, 8192)) {
        reject("range");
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
        reject("no-tail", w[0]);
        return false;
    }
    const uint32_t endpgmAt =
        fl::shaders::WalkInstructionsToEndpgm(w, tailAt, isPs);
    std::vector<fl::shaders::GcnInst> isa;
    isa.reserve(endpgmAt);
    for (uint32_t d = 0; d < endpgmAt;) {
        const auto inst = fl::shaders::DecodeInstruction(w + d, endpgmAt - d);
        if (inst.lengthDwords > endpgmAt - d) {
            reject("decode", w[d]);
            return false;
        }
        isa.push_back(inst);
        d += inst.lengthDwords;
    }
    const bool ok = fl::shaders::TranslateCached(
        isa.data(), static_cast<uint32_t>(isa.size()), isPs, out, nullptr,
        vsIface, psIface);
    if (!ok) reject("translate", isa.empty() ? 0 : static_cast<uint32_t>(isa.back().hex));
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
    const uint64_t addr = VsProgramAddr(vs);
    if (AtlasProgramTraceEnabled(addr)) {
        DumpShaderProgram("VS", addr, vs.rsrc1, vs.rsrc2, true);
    } else {
        DumpShaderProgram("VS", addr, vs.rsrc1, vs.rsrc2);
    }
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
    const uint64_t addr = PsProgramAddr(ps);
    if (AtlasProgramTraceEnabled(addr)) {
        DumpShaderProgram("PS", addr, ps.rsrc1, ps.rsrc2, true);
    }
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

bool EmitCsShaderRegisters(uint32_t* buffer, uint32_t capacity,
                           uint64_t payload, uint32_t modifier) {
    constexpr uint32_t kMinWords = 25;
    constexpr uint32_t kModifierMask = 0x3c0;
    if (!buffer || capacity < kMinWords || (modifier & ~kModifierMask) ||
        !ReadableRange(payload, 7 * sizeof(uint32_t))) return false;
    CsStageRegs regs{};
    if (!DecodeCsStageRegs(reinterpret_cast<const uint32_t*>(payload), &regs) || regs.pgm_hi)
        return false;
    if (modifier) regs.rsrc1 = (regs.rsrc1 & ~kModifierMask) | modifier;
    auto* dst = buffer;
    RegisterPacket(dst, 0x76, 0x20c, {regs.pgm_lo, regs.pgm_hi});
    RegisterPacket(dst, 0x76, 0x212, {regs.rsrc1, regs.rsrc2});
    RegisterPacket(dst, 0x76, 0x207, {regs.num_thread_x, regs.num_thread_y, regs.num_thread_z});
    PadRegisterSpan(dst, buffer + kMinWords);
    RegStateOnSetCs(regs);
    return true;
}

} // namespace fl::hle
