// Per-thread TLS blocks (Variant II layout) + the spawn-time TLS entry
// wrapper. The eboot's threads read fs:[0] (TCB self-pointer) and TLS data
// at negative offsets from the thread pointer, so EVERY guest thread needs
// its own block established before the first guest instruction — the main
// thread gets one at bring-up (loader/bootstrap), workers get one here.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "base/sysv.h"

namespace fl::loader {

struct ThreadTls {
    void* tcb = nullptr;    // thread-pointer value for this block
    void* block = nullptr;  // allocation base (FreeThreadTls)
};

// Builds a Variant II TLS block in host memory:
//   [template filesz][zero-fill to memSize][pad to align][Tcb]
// Layout MUST match BuildTlsBlock (parity pinned by tests/tls_template_test).
bool BuildThreadTls(std::span<const uint8_t> templateBytes, uint64_t memSize,
                    uint64_t align, ThreadTls* out, std::string* err);
void FreeThreadTls(ThreadTls* t);

// Process-wide TLS template, set once at bring-up from the eboot's PT_TLS.
void SetTlsTemplate(std::vector<uint8_t> templateBytes, uint64_t memSize,
                    uint64_t align);
bool HasTlsTemplate();
// The process-wide template snapshot for threads that build their own
// block outside MakeTlsEntry (the fios2 completion worker, G12-143).
void GetTlsTemplate(std::vector<uint8_t>* outBytes, uint64_t* outMemSize,
                    uint64_t* outAlign);

using SpawnedEntry = void* (FL_SYSV_ABI*)(void*);

// Wraps a guest entry so the spawned thread builds its own TLS block and
// establishes the thread pointer before the first guest instruction, and
// frees the block after the entry returns. Without a template (or without
// thread-pointer support) this is a passthrough.
void MakeTlsEntry(SpawnedEntry fn, void* arg, SpawnedEntry* outFn, void** outArg);

}  // namespace fl::loader
