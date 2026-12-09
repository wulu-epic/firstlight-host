// G7-50 (revert with investigation 9): a layering-clean hook so the HLE
// layer can ask the boot harness for a whole-process thread dump at the
// death-window precursors (the FILE-guard fprintf REJECT and the libc
// EH traps). The harness owns the dump machinery (bootdiag); the HLE
// layer only knows the function pointer.
#pragma once

namespace fl::hle {

using ThreadDumpFn = void (*)();
inline ThreadDumpFn g_threadDumpFn = nullptr;

inline void SetThreadDumpFn(ThreadDumpFn fn) { g_threadDumpFn = fn; }

}  // namespace fl::hle
