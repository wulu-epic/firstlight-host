#include "libgnm_regstate.h"

#include <cstring>

#include "libgnm_shblob.h"

namespace fl::hle {
namespace {

struct Slot {
    VsStageRegs vs{};
    PsStageRegs ps{};
    bool vsSet = false;
    bool psSet = false;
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

} // namespace fl::hle