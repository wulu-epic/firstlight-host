// G4: the shader cache implementation. See shader_cache.h.

#include "shaders/shader_cache.h"

#include "shaders/gcn_spirv.h"

namespace fl::shaders {
namespace {
constexpr uint64_t kFnvOffset = 0xcbf29ce484222325ull;
constexpr uint64_t kFnvPrime = 0x100000001b3ull;

uint64_t Mix(uint64_t h, uint32_t v) {
    h ^= static_cast<uint64_t>(v);
    h *= kFnvPrime;
    return h;
}

uint64_t MixInst(uint64_t h, const GcnInst& inst) {
    // Everything a later emission decision can read: the encoding,
    // the opcode, and the operand fields (the values stay out - a
    // constant-only change is not a layout change).
    h = Mix(h, static_cast<uint32_t>(inst.encoding));
    h = Mix(h, inst.opcode);
    for (uint32_t k = 0; k < 4; ++k) {
        h = Mix(h, static_cast<uint32_t>(inst.src[k].field));
        h = Mix(h, inst.src[k].code);
    }
    for (uint32_t k = 0; k < 2; ++k) {
        h = Mix(h, static_cast<uint32_t>(inst.dst[k].field));
        h = Mix(h, inst.dst[k].code);
    }
    h = Mix(h, inst.vintrpAttr);
    h = Mix(h, inst.expTarget);
    h = Mix(h, inst.mtbufDfmt);
    h = Mix(h, inst.mtbufNfmt);
    return h;
}
}  // namespace

uint64_t ShaderHash(const uint32_t* words, size_t count) {
    uint64_t h = kFnvOffset;
    for (size_t i = 0; i < count; ++i) {
        h = Mix(h, words[i]);
    }
    return h;
}

uint64_t LayoutHash(const GcnInst* isa, uint32_t count) {
    uint64_t h = kFnvOffset;
    for (uint32_t i = 0; i < count; ++i) {
        h = MixInst(h, isa[i]);
    }
    return h;
}

ShaderCache::ShaderCache(size_t capacity) : capacity_(capacity) {}

bool ShaderCache::Lookup(const ShaderKey& key, std::vector<uint32_t>* out) {
    for (auto& e : entries_) {
        if (e.first == key) {
            ++hits_;
            // FIFO on insert; a hit refreshes nothing (bounded scan).
            *out = e.second;
            return true;
        }
    }
    ++misses_;
    return false;
}

void ShaderCache::Insert(const ShaderKey& key,
                         const std::vector<uint32_t>& module) {
    for (auto& e : entries_) {
        if (e.first == key) {
            e.second = module;  // refresh
            return;
        }
    }
    if (entries_.size() >= capacity_) {
        entries_.erase(entries_.begin());  // FIFO
    }
    entries_.push_back({key, module});
}

bool TranslateCached(const GcnInst* isa, uint32_t count, bool isPs,
                     std::vector<uint32_t>* out, ShaderCache* cache) {
    static ShaderCache processCache;
    if (cache == nullptr) cache = &processCache;
    if (isa == nullptr || out == nullptr || count == 0 || count >= 64) {
        return false;
    }
    // The program hash covers the DECODED stream: hex words + the
    // lengths (the decoder's literal consumption makes the dword
    // stream and the inst list differ; the inst list is the truth).
    std::vector<uint32_t> prog;
    prog.reserve(count * 8);
    for (uint32_t i = 0; i < count; ++i) {
        prog.push_back(static_cast<uint32_t>(isa[i].hex & 0xFFFFFFFFu));
        prog.push_back(isa[i].lengthDwords);
    }
    ShaderKey key{ShaderHash(prog.data(), prog.size()),
                  LayoutHash(isa, count)};
    if (cache->Lookup(key, out)) {
        return true;
    }
    const bool translated =
        isPs ? TranslatePsToSpirv(isa, count, GcnSpirvIntr{}, out)
             : TranslateVsToSpirv(isa, count, VsSpirvIntr{}, out);
    if (translated) {
        cache->Insert(key, *out);
    }
    return translated;
}

}  // namespace fl::shaders
