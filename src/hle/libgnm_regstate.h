// The command processor's live register-state tracker (session 34,
// M3's "register state feeds real cmdproc semantics" bridge). Session
// 33 landed DECODERS (libgnm_shblob) that read the game's own
// VS/PS register-state blobs off the emitter payload but noted they
// were "pre-emptive M3 input, no behavioral change yet" - this module
// closes that gap: the game's state-emitter stubs now WRITE decoded
// shader register state here, and the future real command-processor +
// renderer read "the current VS/PS/ES/HS/LS/CS pipeline state" per
// draw call instead of re-decoding or (worse) discarding it. No
// fabricated default state: unset stages read as `false`, not a
// guessed zero page - consistent with the repo's no-silent-stubs rule
// (ADR-006).
#pragma once

#include <cstdint>
#include <string>

namespace fl::hle {

struct VsStageRegs;
struct PsStageRegs;
struct EsStageRegs;
struct HsStageRegs;
struct LsStageRegs;
struct CsStageRegs;

void RegStateReset();

void RegStateOnSetVs(const VsStageRegs& regs);
void RegStateOnSetPs(const PsStageRegs& regs);
void RegStateOnSetEs(const EsStageRegs& regs);
void RegStateOnSetHs(const HsStageRegs& regs);
void RegStateOnSetLs(const LsStageRegs& regs);
void RegStateOnSetCs(const CsStageRegs& regs);

// Returns false (leaving *out untouched) if the stage has not been
// set since the last RegStateReset.
bool RegStateCurrentVs(VsStageRegs* out);
bool RegStateCurrentPs(PsStageRegs* out);
bool RegStateCurrentEs(EsStageRegs* out);
bool RegStateCurrentHs(HsStageRegs* out);
bool RegStateCurrentLs(LsStageRegs* out);
bool RegStateCurrentCs(CsStageRegs* out);

// Renders the tracker's current state as one line in a stable fixed
// VS/PS/ES/HS/LS/CS order - grep/diff-friendly for boot-snapshot
// debugging. Unset stages read as "unset", never a fabricated 0x0
// address (ADR-006: no silent/fabricated defaults).
std::string DescribeRegState();

} // namespace fl::hle