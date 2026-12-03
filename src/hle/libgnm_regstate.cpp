#include "libgnm_regstate.h"

#include <cstdio>
#include <string>

#include "libgnm_shblob.h"

namespace fl::hle {
namespace {

struct Slot {
    VsStageRegs vs{};
    PsStageRegs ps{};
    EsStageRegs es{};
    HsStageRegs hs{};
    LsStageRegs ls{};
    CsStageRegs cs{};
    bool vsSet = false;
    bool psSet = false;
    bool esSet = false;
    bool hsSet = false;
    bool lsSet = false;
    bool csSet = false;
};

Slot g_state;

} // namespace

void RegStateReset() { g_state = Slot{}; }

void RegStateOnSetVs(const VsStageRegs& regs) {
    g_state.vs = regs;
    g_state.vsSet = true;
}

void RegStateOnSetPs(const PsStageRegs& regs) {
    g_state.ps = regs;
    g_state.psSet = true;
}

void RegStateOnSetEs(const EsStageRegs& regs) {
    g_state.es = regs;
    g_state.esSet = true;
}

void RegStateOnSetHs(const HsStageRegs& regs) {
    g_state.hs = regs;
    g_state.hsSet = true;
}

void RegStateOnSetLs(const LsStageRegs& regs) {
    g_state.ls = regs;
    g_state.lsSet = true;
}

void RegStateOnSetCs(const CsStageRegs& regs) {
    g_state.cs = regs;
    g_state.csSet = true;
}

bool RegStateCurrentVs(VsStageRegs* out) {
    if (out == nullptr || !g_state.vsSet) return false;
    *out = g_state.vs;
    return true;
}

bool RegStateCurrentPs(PsStageRegs* out) {
    if (out == nullptr || !g_state.psSet) return false;
    *out = g_state.ps;
    return true;
}

bool RegStateCurrentEs(EsStageRegs* out) {
    if (out == nullptr || !g_state.esSet) return false;
    *out = g_state.es;
    return true;
}

bool RegStateCurrentHs(HsStageRegs* out) {
    if (out == nullptr || !g_state.hsSet) return false;
    *out = g_state.hs;
    return true;
}

bool RegStateCurrentLs(LsStageRegs* out) {
    if (out == nullptr || !g_state.lsSet) return false;
    *out = g_state.ls;
    return true;
}

bool RegStateCurrentCs(CsStageRegs* out) {
    if (out == nullptr || !g_state.csSet) return false;
    *out = g_state.cs;
    return true;
}

std::string DescribeRegState() {
    VsStageRegs vs{};
    PsStageRegs ps{};
    EsStageRegs es{};
    HsStageRegs hs{};
    LsStageRegs ls{};
    CsStageRegs cs{};
    const bool hasVs = RegStateCurrentVs(&vs);
    const bool hasPs = RegStateCurrentPs(&ps);
    const bool hasEs = RegStateCurrentEs(&es);
    const bool hasHs = RegStateCurrentHs(&hs);
    const bool hasLs = RegStateCurrentLs(&ls);
    const bool hasCs = RegStateCurrentCs(&cs);
    auto fmt = [](bool set, uint64_t addr) -> std::string {
        if (!set) return "unset";
        char buf[32];
        std::snprintf(buf, sizeof buf, "0x%llx",
                      static_cast<unsigned long long>(addr));
        return buf;
    };
    std::string s;
    s += "VS=" + fmt(hasVs, hasVs ? VsProgramAddr(vs) : 0);
    s += " PS=" + fmt(hasPs, hasPs ? PsProgramAddr(ps) : 0);
    s += " ES=" + fmt(hasEs, hasEs ? EsProgramAddr(es) : 0);
    s += " HS=" + fmt(hasHs, hasHs ? HsProgramAddr(hs) : 0);
    s += " LS=" + fmt(hasLs, hasLs ? LsProgramAddr(ls) : 0);
    s += " CS=" + fmt(hasCs, hasCs ? CsProgramAddr(cs) : 0);
    return s;
}

} // namespace fl::hle