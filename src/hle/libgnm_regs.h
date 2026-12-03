// Phase-3 register-file miniature (chapter 33): a fixed register
// store fed by the SET_x_REG burst packets the census decoded. WAIT
// lookups are EXACT-KEY and never fabricate cross-family answers -
// the SET_x_REG id space (0x10..0x318 observed) and the WAIT_REG_MEM
// address space (0x4be84030-style) do not share keys in any sample,
// and the window mapping is not yet researched (PROGRESS L20).
#pragma once

#include <cstdint>

namespace fl::hle {

void GnmRegWrite(uint32_t reg, uint32_t value);
bool GnmRegRead(uint32_t reg, uint32_t* outValue);
bool GnmRegWaitSatisfied(uint32_t reg, uint32_t ref, uint32_t mask);
void GnmRegsReset();

}  // namespace fl::hle