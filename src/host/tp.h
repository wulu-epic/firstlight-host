#pragma once
#include <cstdint>

namespace fl::host {

// Guest code reads its thread pointer from FS (Orbis/FreeBSD convention:
// TCB self-pointer at fs:[0x0], verified on the target eboot — the game
// contains `mov rax, fs:[0x0]` TCB self-reads). The host must set the FS
// base to the TCB before entering guest code.
//
// Capability: WRFSBASE needs a CPU with FSGSBASE AND an OS that enables
// it (Windows 11 22H2+ / Linux with hardware enablement). When the
// capability is absent, SetThreadPointer fails cleanly and callers must
// surface that as a host requirement — never silently skip guest TLS.

// True when this host can set the FS base for the current thread.
bool SupportsThreadPointer();

// Sets the current thread's FS base (thread pointer) to `tcb`.
// False when the host lacks the capability. The value is remembered per
// thread so EnsureThreadPointer can re-apply it after host waitable
// transitions clobber the register (the documented Windows class).
bool SetThreadPointer(void* tcb);

// Current FS base, or nullptr when unreadable on this host.
void* GetThreadPointer();

// Re-applies this thread's remembered guest TCB when the FS base no
// longer matches it. Call before entering guest code from a host
// callback path (e.g. Fios2 completion callbacks): host blocking
// primitives inside the stub may have destroyed the register. False
// when no TCB was ever set on this thread.
bool EnsureThreadPointer();

// Test hook: destroys the FS base WITHOUT clearing the remembered TCB,
// simulating the Windows async clobber deterministically.
void ClobberThreadPointerForTest();

}  // namespace fl::host
