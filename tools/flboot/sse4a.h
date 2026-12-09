// SSE4a emulation core (Gate C, G7-54): the PS4's AMD Jaguar CPU has
// SSE4a (CPUID Fn8000_0001 ECX bit 6); the host's Intel CPU does not,
// so the guest's 66 0F 78/79 and F2 0F 78/79 register forms raise #UD
// (Windows 0xC000001D). The crash filter decodes and emulates them on
// the exception CONTEXT and resumes.
#pragma once

#include <cstdint>

#ifdef _WIN32
struct _CONTEXT;
#define CONTEXT _CONTEXT
struct _EXCEPTION_POINTERS;
#define EXCEPTION_POINTERS _EXCEPTION_POINTERS
#endif

namespace fl::bootdiag {

enum class Sse4aKind : uint8_t {
  kNone = 0,
  kExtrqImm,    // 66 0F 78 /0 ib ib: dst, len, idx
  kExtrqReg,    // 66 0F 79 /r: dst, src (len/idx from src b0/b1)
  kInsertqImm,  // F2 0F 78 /r ib ib: dst, src, len, idx
  kInsertqReg,  // F2 0F 79 /r: dst, src (len/idx from src b8/b9)
};

struct Sse4aOp {
  Sse4aKind kind = Sse4aKind::kNone;
  uint8_t dst = 0;  // XMM index 0..15
  uint8_t src = 0;  // XMM index 0..15
  uint8_t len = 0;  // imm forms
  uint8_t idx = 0;  // imm forms
};

// Decode the instruction at `code` (rip). Fills op and length on success;
// returns false when the bytes are not an SSE4a bit-field form.
bool DecodeSse4a(const uint8_t* code, Sse4aOp* op, uint32_t* length);

// Apply the op to the CONTEXT's Xmm registers and advance Rip by length.
#ifdef _WIN32
void ApplySse4a(CONTEXT* ctx, const Sse4aOp& op, uint32_t length);

// Full path for the crash filter: decode at the faulting Rip, emulate,
// advance. Returns false when the bytes are not SSE4a (caller keeps
// reporting the real fault). Fault-free reads via safe_read semantics.
bool TryEmulateSse4a(EXCEPTION_POINTERS* ex);

// The site log prints guest VAs; InstallCrashFilter supplies the bias.
void SetSse4aLoadBias(uint64_t bias);
#endif

}  // namespace fl::bootdiag
