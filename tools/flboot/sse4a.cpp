// SSE4a emulation (Gate C, G7-54): the guest runs AMD-Jaguar-compiled
// code natively; EXTRQ/INSERTQ are undefined on the Intel host CPU and
// #UD as 0xC000001D. See sse4a.h. Semantics per the AMD manual
// (AMD24592) with the Zen-observed undefined-shape choices recorded in
// PROGRESS.md: the upper destination quadword clears, len==0 means 64,
// and a field running past bit 63 shifts plainly (bits beyond 63 drop).

#include "sse4a.h"

#include <windows.h>

#include <cstdio>
#include <cstdint>

#include "safe_read.h"

namespace fl::bootdiag {
namespace {
// Guest vaddr = runtime address - bias (main.cpp kLoadBias), set by
// InstallCrashFilter; the site log prints guest VAs.
uint64_t s_loadBias = 0;
}

void SetSse4aLoadBias(uint64_t bias) { s_loadBias = bias; }
namespace {

// reg/rm XMM index from modrm + REX.R/REX.B extensions.
uint8_t RegIdx(uint8_t modrm, uint8_t rex) {
  return static_cast<uint8_t>(
      (((modrm >> 3) & 7) | ((rex & 4) ? 8 : 0)));
}
uint8_t RmIdx(uint8_t modrm, uint8_t rex) {
  return static_cast<uint8_t>(((modrm & 7) | ((rex & 1) ? 8 : 0)));
}

uint64_t MaskFor(uint32_t len) {
  // len==0 encodes 64 (the full quadword), per the AMD manual.
  if (len == 0 || len >= 64) return ~0ull;
  return (1ull << len) - 1;
}

}  // namespace

bool DecodeSse4a(const uint8_t* code, Sse4aOp* op, uint32_t* length) {
  if (code == nullptr || op == nullptr || length == nullptr) return false;
  // Shape: [66|F2] [optional REX 40-4F] 0F 78|79 [modrm] [ib ib].
  // Without the 66/F2, 0F 78/79 are vmread/vmwrite (privileged, not ours).
  const uint8_t p0 = code[0];
  uint8_t rex = 0;
  size_t at = 0;
  if (p0 != 0x66 && p0 != 0xF2) return false;
  at = 1;
  if (code[at] >= 0x40 && code[at] <= 0x4F) {
    rex = code[at];
    at += 1;
  }
  if (code[at] != 0x0F) return false;
  const uint8_t opc = code[at + 1];
  if (opc != 0x78 && opc != 0x79) return false;
  const uint8_t modrm = code[at + 2];
  const bool mod3 = (modrm & 0xC0) == 0xC0;
  if (!mod3) return false;  // memory-operand forms are undefined
  at += 3;
  if (p0 == 0x66 && opc == 0x78) {
    // EXTRQ imm: /0 only (reg field must be 0).
    if ((modrm & 0x38) != 0) return false;
    op->kind = Sse4aKind::kExtrqImm;
    op->dst = RmIdx(modrm, rex);
    op->len = code[at];
    op->idx = code[at + 1];
    at += 2;
  } else if (p0 == 0x66 && opc == 0x79) {
    op->kind = Sse4aKind::kExtrqReg;
    op->dst = RegIdx(modrm, rex);
    op->src = RmIdx(modrm, rex);
  } else if (p0 == 0xF2 && opc == 0x78) {
    // INSERTQ imm: /r (any reg field) + dst/src + two immediates.
    op->kind = Sse4aKind::kInsertqImm;
    op->dst = RegIdx(modrm, rex);
    op->src = RmIdx(modrm, rex);
    op->len = code[at];
    op->idx = code[at + 1];
    at += 2;
  } else {  // F2 0F 79: INSERTQ reg
    op->kind = Sse4aKind::kInsertqReg;
    op->dst = RegIdx(modrm, rex);
    op->src = RmIdx(modrm, rex);
  }
  *length = static_cast<uint32_t>(at);
  return true;
}

void ApplySse4a(CONTEXT* ctx, const Sse4aOp& op, uint32_t length) {
  M128A* xmm = &ctx->Xmm0;  // Xmm0..Xmm15 are contiguous in CONTEXT
  const uint64_t dstQ0 = xmm[op.dst].Low;
  const uint64_t srcQ0 = op.kind == Sse4aKind::kExtrqImm
                             ? dstQ0
                             : xmm[op.src].Low;
  uint32_t len = 0, idx = 0;
  switch (op.kind) {
    case Sse4aKind::kExtrqImm:
      len = op.len & 0x3F;
      idx = op.idx & 0x3F;
      break;
    case Sse4aKind::kExtrqReg:
      len = static_cast<uint32_t>(xmm[op.src].Low & 0x3F);
      idx = static_cast<uint32_t>((xmm[op.src].Low >> 8) & 0x3F);
      break;
    case Sse4aKind::kInsertqImm:
      len = op.len & 0x3F;
      idx = op.idx & 0x3F;
      break;
    case Sse4aKind::kInsertqReg:
      // The register form's len/idx live in the source's BYTES 8/9
      // (the upper quadword: M128A.High's bytes 0/1).
      len = static_cast<uint32_t>(static_cast<uint64_t>(xmm[op.src].High) & 0x3F);
      idx = static_cast<uint32_t>((static_cast<uint64_t>(xmm[op.src].High) >> 8) & 0x3F);
      break;
    case Sse4aKind::kNone:
      return;
  }
  const uint64_t mask = MaskFor(len);
  if (op.kind == Sse4aKind::kExtrqImm || op.kind == Sse4aKind::kExtrqReg) {
    xmm[op.dst].Low = (dstQ0 >> idx) & mask;
  } else {
    const uint64_t srcBits = srcQ0 & mask;
    xmm[op.dst].Low =
        (dstQ0 & ~(mask << idx)) | ((srcBits << idx) & ~0ull);
  }
  // The upper destination quadword is undefined per the manual; the
  // Zen-observed shape (and the game's bit-packing usage) clears it.
  xmm[op.dst].High = 0;
  ctx->Rip += length;
}

bool TryEmulateSse4a(EXCEPTION_POINTERS* ex) {
  if (ex == nullptr) return false;
  CONTEXT* c = ex->ContextRecord;
  uint8_t code[8] = {};
  uint64_t rip = c->Rip;
  // Fault-free read (skill rule: the diagnostic must not fault while
  // reading the crashed state); 8 bytes covers the widest form.
  uint64_t word = 0;
  if (!SafeReadU64(rip, &word)) return false;
  for (int i = 0; i < 8; ++i) code[i] = static_cast<uint8_t>(word >> (8 * i));
  Sse4aOp op;
  uint32_t length = 0;
  if (!DecodeSse4a(code, &op, &length)) return false;
  // One-line log per new site, capped: the audio kernel runs this in a
  // hot loop; a per-execution log would drown the run log.
  static uint64_t loggedRips[16] = {};
  static uint32_t loggedCount = 0;
  static uint64_t totalEmulated = 0;
  bool seen = false;
  for (uint32_t i = 0; i < loggedCount; ++i) {
    if (loggedRips[i] == rip) seen = true;
  }
  if (!seen && loggedCount < 16) {
    loggedRips[loggedCount++] = rip;
    std::fprintf(stderr,
                 "[sse4a] emulating %s at g=0x%llx dst=xmm%u "
                 "(total emulations will accumulate)\n",
                 op.kind == Sse4aKind::kExtrqImm ? "extrq-imm"
                     : op.kind == Sse4aKind::kExtrqReg ? "extrq"
                     : op.kind == Sse4aKind::kInsertqImm ? "insertq-imm"
                     : "insertq",
                 static_cast<unsigned long long>(rip - s_loadBias),
                 op.dst);
    std::fflush(stderr);
  }
  ApplySse4a(c, op, length);
  totalEmulated += 1;
  return true;
}

}  // namespace fl::bootdiag
