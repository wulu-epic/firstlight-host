// G4: the shader cache implementation. See shader_cache.h.

#include "shaders/shader_cache.h"

#include <cstdio>

#ifdef WIN32_LEAN_AND_MEAN
#undef WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "base/log.h"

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
                     std::vector<uint32_t>* out, ShaderCache* cache,
                     const VsSpirvIntr* vsIface,
                     const GcnSpirvIntr* psIface) {
    static ShaderCache processCache;
    if (cache == nullptr) cache = &processCache;
    if (isa == nullptr || out == nullptr || count == 0) return false;

    // The decoded stream carries full instructions and any separately
    // consumed literal. An identical layout can still export a different
    // color or use a different constant.
    uint64_t programHash = kFnvOffset;
    for (uint32_t i = 0; i < count; ++i) {
        const auto& inst = isa[i];
        programHash = Mix(programHash, static_cast<uint32_t>(inst.hex));
        programHash = Mix(programHash, static_cast<uint32_t>(inst.hex >> 32));
        programHash = Mix(programHash, inst.lengthDwords);
        if (inst.hasLiteral) programHash = Mix(programHash, inst.literalDword);
    }
    // The interface is part of the key: the caller-chosen bindings
    // decorate the emitted module, so an interface shape change must
    // not serve a stale module (E116).
    uint64_t ifaceHash = Mix(kFnvOffset, isPs ? 1 : 0);
    if (!isPs && vsIface != nullptr) {
        ifaceHash = Mix(Mix(Mix(Mix(ifaceHash, vsIface->texBufSet),
                                 vsIface->texBufBinding),
                             vsIface->param0Location),
                        vsIface->vgprCount);
        // G12-349r: the scalar mapping is part of the interface too -
        // a stale entry from a different scalarSgpr/binding serves a
        // module that reads the wrong texel buffer.
        ifaceHash = Mix(Mix(ifaceHash, vsIface->scalarSgpr),
                        vsIface->scalarBinding);
        if (vsIface->param1Location != 0xFFFFFFFFu) {
            ifaceHash = Mix(ifaceHash, vsIface->param1Location);
        }
        ifaceHash = Mix(ifaceHash, vsIface->extraParamMask);
    } else if (isPs && psIface != nullptr) {
        ifaceHash = Mix(Mix(Mix(ifaceHash, psIface->samplerSet),
                             psIface->samplerBinding),
                        psIface->vgprCount);
        ifaceHash = Mix(ifaceHash, psIface->outputLocation);
        ifaceHash = Mix(ifaceHash, psIface->colorExportTarget);
        if (psIface->unorm16Export) ifaceHash = Mix(ifaceHash, 1);
        if (psIface->dx10Clamp) ifaceHash = Mix(ifaceHash, 0xd10);
        if (psIface->positionDepthAsColor) ifaceHash = Mix(ifaceHash, 0x44505448u);
        if (psIface->stencilReplaceByte != UINT32_MAX)
            ifaceHash = Mix(Mix(ifaceHash, 0x53544e43u), psIface->stencilReplaceByte);
        if (psIface->stencilTest.binding != UINT32_MAX) {
            const auto& test = psIface->stencilTest;
            ifaceHash = Mix(Mix(ifaceHash, 0x53544e54u), test.binding);
            ifaceHash = Mix(ifaceHash, test.reference | (uint32_t{test.mask} << 8) | (uint32_t{test.notEqual} << 16));
        }
        if (psIface->fragCoordXRegister != UINT32_MAX)
            ifaceHash = Mix(ifaceHash, psIface->fragCoordXRegister);
        ifaceHash = Mix(ifaceHash, psIface->zeroDepthEqual ? 1u : 0u);
        if (psIface->depthCompareWidth) {
            ifaceHash = Mix(ifaceHash, psIface->depthCompareWidth);
            ifaceHash = Mix(ifaceHash, psIface->depthCompareHeight);
            ifaceHash = Mix(ifaceHash, psIface->depthCompareImageSgpr);
            ifaceHash = Mix(ifaceHash, psIface->depthCompareSamplerSgpr);
            ifaceHash = Mix(ifaceHash, psIface->depthCompareGreaterEqual ? 1u : 0u);
        }
        ifaceHash = Mix(Mix(Mix(ifaceHash, psIface->typedBufferSgpr),
                            psIface->typedBufferBinding), psIface->typedBufferRecords);
        ifaceHash = Mix(ifaceHash, psIface->flatInputMask);
        ifaceHash = Mix(ifaceHash, psIface->inspectDword);
        if (psIface->inspectDword != UINT32_MAX) {
            for (const uint32_t reg : psIface->inspectRegisters) ifaceHash = Mix(ifaceHash, reg);
            ifaceHash = Mix(ifaceHash, psIface->inspectExec ? 1u : 0u);
            ifaceHash = Mix(ifaceHash, psIface->inspectAlphaRegister);
        }
        const auto& raw = psIface->rawBuffer;
        ifaceHash = Mix(Mix(Mix(Mix(ifaceHash, raw.binding), raw.strideDwords), raw.records), raw.sgprMask);
        if (raw.linearOffsets) ifaceHash = Mix(ifaceHash, 1);
        ifaceHash = Mix(ifaceHash, static_cast<uint32_t>(psIface->images.size()));
        for (const auto& image : psIface->images) {
            ifaceHash = Mix(Mix(ifaceHash, image.sgpr), image.binding);
            ifaceHash = Mix(ifaceHash, image.epoch);
            ifaceHash = Mix(ifaceHash, image.unsignedImage ? 1u : 0u);
            ifaceHash = Mix(ifaceHash, image.oneDimensional ? 1u : 0u);
            ifaceHash = Mix(ifaceHash, image.volumeImage ? 1u : 0u);
            if (image.cubeFaces) ifaceHash = Mix(ifaceHash, 1u);
            if (image.singleTexelCubeFaces) ifaceHash = Mix(ifaceHash, 2u);
        }
        ifaceHash = Mix(ifaceHash, static_cast<uint32_t>(psIface->samplers.size()));
        for (const auto& sampler : psIface->samplers) {
            ifaceHash = Mix(Mix(ifaceHash, sampler.sgpr), sampler.binding);
            ifaceHash = Mix(ifaceHash, sampler.instructionDword);
        }
        ifaceHash = Mix(ifaceHash, static_cast<uint32_t>(psIface->scalarBuffers.size()));
        for (const auto& buffer : psIface->scalarBuffers) {
            ifaceHash = Mix(Mix(ifaceHash, buffer.sgpr), buffer.binding);
            ifaceHash = Mix(ifaceHash, buffer.instructionDword);
        }
    }
    ShaderKey key{programHash, LayoutHash(isa, count) ^ ifaceHash};
    if (cache->Lookup(key, out)) {
        return true;
    }
    GcnSpirvIntr pi{};
    if (isPs && psIface != nullptr) pi = *psIface;
    VsSpirvIntr vi{};
    if (!isPs && vsIface != nullptr) vi = *vsIface;
    const bool translated =
        isPs ? TranslatePsToSpirv(isa, count, pi, out)
             : TranslateVsToSpirv(isa, count, vi, out);
    if (translated) {
        cache->Insert(key, *out);
        // TEMPORARY E87 probe (revert after the live diagnosis): dump
        // every first-time translation for the external validators.
        {
            char dir[256] = {};
            const DWORD dlen = GetEnvironmentVariableA(
                "FL_G5_DUMPDIR", dir, sizeof dir);
            if (dlen > 0 && dlen < sizeof dir && dir[0]) {
                char path[512];
                snprintf(path, sizeof path, "%s/%s_%016llx.spv", dir,
                         isPs ? "ps" : "vs",
                         (unsigned long long)key.program);
                FILE* f = fopen(path, "wb");
                FL_LOG("[g5-dump] %s words=%zu -> %s", isPs ? "ps" : "vs",
                       out->size(), path);
                if (f) {
                    fwrite(out->data(), 4, out->size(), f);
                    fclose(f);
                } else {
                    FL_LOG("[g5-dump] fopen FAILED err=%lu", GetLastError());
                }
            }
            // Env unset = silent (zero-cost when the diagnostic is off).
        }
    }
    return translated;
}

}  // namespace fl::shaders
