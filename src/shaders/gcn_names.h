// G4: opcode-name tables for the shadPS4 numbering (ADR-001 ground
// truth). See gcn_names.cpp for the coverage notes.
#pragma once

#include <cstdint>

#include "shaders/gcn_decode.h"

namespace fl::shaders {

// The shadPS4 opcode name for an (encoding, opcode) pair, or nullptr
// when the pair is outside the known set.
const char* OpcodeName(InstEncoding encoding, uint32_t opcode);

}  // namespace fl::shaders
