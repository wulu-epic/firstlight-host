#pragma once

#include <array>
#include <bit>
#include <map>
#include "shaders/gcn_compute.h"

namespace fl::shaders::compute {

struct Transaction {
    ComputeMemory& memory;
    std::map<uint64_t, uint32_t> pending;
    std::span<std::optional<uint32_t>> gds;
    std::map<uint32_t, uint32_t> pendingGds;
    std::span<uint32_t> lds;
    bool Read(uint64_t address, std::span<uint32_t> words);
    bool Store(uint64_t address, uint32_t value);
    std::optional<uint32_t> AppendGds(uint32_t byteOffset, uint32_t count);
};

struct Wave {
    std::array<uint32_t, 128> s{};
    std::array<std::array<uint32_t, 64>, 256> v{};
    bool scc = false;
    bool good = true;

    uint64_t Pair(unsigned code) const { return s[code] | (uint64_t{s[code + 1]} << 32); }
    void Pair(unsigned code, uint64_t x) { s[code] = uint32_t(x); s[code + 1] = uint32_t(x >> 32); }
    uint64_t Exec() const { return Pair(126); }
    uint32_t Source(unsigned code, unsigned lane, uint32_t literal);
    uint64_t SourcePair(unsigned code, uint32_t literal);
    bool Scalar(const GcnInst& i);
    bool Vector(const GcnInst& i);
    bool MemoryOp(const GcnInst& i, Transaction& memory);
    bool LocalDataOp(const GcnInst& i, std::span<uint32_t> lds);
};

constexpr uint32_t Bits(float x) { return std::bit_cast<uint32_t>(x); }
constexpr float Float(uint32_t x) { return std::bit_cast<float>(x); }

}  // namespace fl::shaders::compute
