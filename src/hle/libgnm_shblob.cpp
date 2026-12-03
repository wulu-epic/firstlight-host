#include "libgnm_shblob.h"

namespace fl::hle {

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
    const uint64_t joined = (static_cast<uint64_t>(regs.pgm_hi) << 32) |
                           static_cast<uint64_t>(regs.pgm_lo);
    return joined << 8;
}

} // namespace fl::hle