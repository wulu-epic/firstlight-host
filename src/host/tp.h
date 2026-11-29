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
// False when the host lacks the capability.
bool SetThreadPointer(void* tcb);

// Current FS base, or nullptr when unreadable on this host.
void* GetThreadPointer();

}  // namespace fl::host
