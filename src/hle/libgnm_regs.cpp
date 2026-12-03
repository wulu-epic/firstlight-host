#include "hle/libgnm_regs.h"

namespace fl::hle {
namespace {

constexpr int kMaxRegs = 64;

struct Reg {
    uint32_t key;
    uint32_t value;
    bool used;
};
Reg g_regs[kMaxRegs];

Reg* Find(uint32_t key) {
    for (int i = 0; i < kMaxRegs; ++i) {
        if (g_regs[i].used && g_regs[i].key == key) return &g_regs[i];
    }
    return nullptr;
}

}  // namespace

void GnmRegWrite(uint32_t reg, uint32_t value) {
    Reg* r = Find(reg);
    if (r != nullptr) {
        r->value = value;
        return;
    }
    for (int i = 0; i < kMaxRegs; ++i) {
        if (!g_regs[i].used) {
            g_regs[i] = {reg, value, true};
            return;
        }
    }
    // Table full: the last slot becomes LRU-hostile but stays honest.
    g_regs[kMaxRegs - 1] = {reg, value, true};
}

bool GnmRegRead(uint32_t reg, uint32_t* outValue) {
    const Reg* r = Find(reg);
    if (r == nullptr) return false;
    if (outValue != nullptr) *outValue = r->value;
    return true;
}

bool GnmRegWaitSatisfied(uint32_t reg, uint32_t ref, uint32_t mask) {
    uint32_t v = 0;
    if (!GnmRegRead(reg, &v)) return false;  // nothing invented
    return (v & mask) == ref;
}

void GnmRegsReset() {
    for (int i = 0; i < kMaxRegs; ++i) g_regs[i].used = false;
}

}  // namespace fl::hle