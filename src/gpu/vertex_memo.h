// Frame-to-frame memoization of the CPU vertex-shader replay
// (ExecuteGcnVertex + PackIndexedExports) for the title scene meshes.
//
// The replay is the measured dominant sustained cost (~116 ms/flip in
// the G12 menu baseline): the interpreter re-runs the same shaders on
// the same inputs every flip. The outputs are a pure function of
// (a) the shader code bytes, (b) the caller's identity words, and
// (c) every guest byte the interpreter reads through
// GuestComputeMemory::Read - the vertex path performs no commits and
// no image-texel ops (both are rejected as unsupported before a
// memoized site is reached). A reuse verdict therefore re-verifies
// (a)+(b) by exact byte compare and (c) by re-reading each recorded
// range and comparing; any mismatch forces a full re-run that
// re-records the set. No shader-address-to-content assumption is
// made (the session-28d law: a confident reuse inherits the trust of
// its inputs).
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "shaders/gcn_compute.h"

namespace fl::gpu {

struct SceneMaterial;

// One interpreter read captured during a memoized replay: the flat
// guest address and the bytes exactly as read.
struct GuestReadRecord {
    uint64_t address = 0;
    std::vector<uint32_t> data;
};

// One verification unit: a coalesced byte span plus the identity word
// position its address was classified into at store time. wordIndex
// UINT32_MAX = the span lives at a fixed address (verified there);
// otherwise the span is re-read at CURRENT identity[wordIndex] +
// (address - STORED identity[wordIndex]) - the engine double-buffers
// its per-frame descriptor tables, so the same content arrives at a
// different address every flip (measured: table content 0/96 words
// differ while the address alternates).
struct MemoVerifyUnit {
    uint32_t wordIndex = UINT32_MAX;
    uint64_t address = 0;
    std::vector<uint32_t> data;
};

// The reusable outcome of one CPU vertex-shader replay.
struct VertexMemoResult {
    std::vector<std::array<uint32_t, 4>> texels;
    std::vector<uint32_t> vertexModule;
    std::vector<uint32_t> pixelModule;
    std::shared_ptr<const SceneMaterial> material;
};

struct VertexMemoEntry {
    std::vector<uint32_t> codeWords;      // exact compare
    std::vector<uint32_t> identityWords;  // non-address words exact; address words remap
    std::vector<MemoVerifyUnit> verifyUnits;
    VertexMemoResult result;
    uint64_t lastUse = 0;
};

// Returns a reusable entry, or nullptr. Reuse requires an exact
// (code, identity) match AND every recorded read re-verified
// byte-for-byte through |verify| (any ComputeMemory; tests use fakes).
// On nullptr the caller re-runs the replay with
// GuestComputeMemory::readRecord set and stores the outcome.
VertexMemoEntry* LookupVertexMemo(uint64_t site,
                                  std::span<const uint32_t> code,
                                  std::span<const uint32_t> identity,
                                  shaders::ComputeMemory& verify);

void StoreVertexMemo(uint64_t site,
                     std::span<const uint32_t> code,
                     std::span<const uint32_t> identity,
                     std::vector<GuestReadRecord> reads,
                     VertexMemoResult result);

}  // namespace fl::gpu
