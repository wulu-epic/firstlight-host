// G4: the shader cache - the translated SPIR-V is memoized per
// (program hash, layout hash) so a shader the engine re-references
// never retranslates (the architecture doc's "on first sight
// (cached)" law). The key pairs the GCN program dword hash with the
// resource-layout hash: a same-program/different-layout pair must
// NOT share a module (the layout feeds the descriptor wiring in G5).

#pragma once

#include <cstdint>
#include <vector>

#include "shaders/gcn_inst.h"
#include "shaders/gcn_spirv.h"

namespace fl::shaders {

// FNV-1a over the dword stream (64-bit; stable across runs).
uint64_t ShaderHash(const uint32_t* words, size_t count);

// A layout hash: the ordered resource surface the program references
// (MTBUF/MIMG descriptor operands and formats, the EXP export
// targets, the VINTRP attribute indices). Same program with a
// different resource shape hashes differently.
uint64_t LayoutHash(const GcnInst* isa, uint32_t count);

struct ShaderKey {
    uint64_t program;
    uint64_t layout;
    bool operator==(const ShaderKey& o) const {
        return program == o.program && layout == o.layout;
    }
};

// A fixed-capacity FIFO cache (the movie pair is a handful of
// programs; the cap bounds the footprint). Hit/miss counters back
// the no-per-frame-recompile assertion.
class ShaderCache {
 public:
    explicit ShaderCache(size_t capacity = 64);

    // True (and fills |out|) on a hit; counts the hit or the miss.
    bool Lookup(const ShaderKey& key, std::vector<uint32_t>* out);
    void Insert(const ShaderKey& key, const std::vector<uint32_t>& module);

    size_t Size() const { return entries_.size(); }
    uint64_t Hits() const { return hits_; }
    uint64_t Misses() const { return misses_; }

 private:
    size_t capacity_;
    uint64_t hits_ = 0;
    uint64_t misses_ = 0;
    std::vector<std::pair<ShaderKey, std::vector<uint32_t>>> entries_;
};

// The one-call wrapper: hash + layout + cache lookup + translate.
// Returns false (with |out| untouched) when the program is outside
// the supported subset; a failed translate is not cached. The
// |cache| parameter injects a caller-owned cache for tests; the
// null default uses the process-wide instance.
// The caller's translation interface (the descriptor binding the VS
// texel buffer and the PS image/sampler declare) reaches the emitted
// module: a null pointer means the stage's default interface. An
// interface change IS part of the cache key - the bindings decorate
// the module, so two interface shapes of one program must never
// share an entry (investigation 9, E116).
bool TranslateCached(const GcnInst* isa, uint32_t count, bool isPs,
                     std::vector<uint32_t>* out,
                     ShaderCache* cache = nullptr,
                     const VsSpirvIntr* vsIface = nullptr,
                     const GcnSpirvIntr* psIface = nullptr);

}  // namespace fl::shaders
