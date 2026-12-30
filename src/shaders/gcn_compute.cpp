#include "shaders/gcn_compute_internal.h"

#include <algorithm>

namespace fl::shaders::compute {

bool Transaction::Read(uint64_t address, std::span<uint32_t> words) {
    if (address % 4 || !memory.Read(address, words)) return false;
    for (auto& word : words) {
        if (auto it = pending.find(address); it != pending.end()) word = it->second;
        address += 4;
    }
    return true;
}

bool Transaction::Store(uint64_t address, uint32_t value) {
    if (address % 4 || pending.size() >= 262144) return false;
    pending[address] = value;
    return true;
}

std::optional<uint32_t> Transaction::AppendGds(uint32_t byteOffset, uint32_t count) {
    const uint32_t index = byteOffset / 4;
    if (byteOffset % 4 || index >= gds.size() || !gds[index]) return {};
    auto entry = pendingGds.try_emplace(index, *gds[index]).first;
    const uint32_t previous = entry->second;
    entry->second += count;
    return previous;
}

uint32_t Wave::Source(unsigned code, unsigned lane, uint32_t literal) {
    if (code <= 127) return s[code];
    if (code <= 192) return code - 128;
    if (code <= 208) return uint32_t(192 - code);
    constexpr float constants[] = {0.5f, -0.5f, 1.0f, -1.0f, 2.0f, -2.0f, 4.0f, -4.0f, 0.159154943091895f};
    if (code >= 240 && code <= 248) return Bits(constants[code - 240]);
    switch (code) {
    case 251: return Pair(106) == 0;
    case 252: return Exec() == 0;
    case 253: return scc;
    case 255: return literal;
    default:
        if (code >= 256 && code < 512) return v[code - 256][lane];
        good = false;
        return 0;
    }
}

uint64_t Wave::SourcePair(unsigned code, uint32_t literal) {
    if (code < 127) return Pair(code);
    const uint32_t low = Source(code, 0, literal);
    return code >= 193 && code <= 208 ? uint64_t(int64_t(int32_t(low))) : low;
}

bool Wave::Scalar(const GcnInst& i) {
    const uint32_t word = uint32_t(i.hex);
    const unsigned a = word & 255u;
    const unsigned b = (word >> 8) & 255u;
    const unsigned dst = (word >> 16) & 127u;
    const auto r = [&](unsigned sel) { return Source(sel, 0, i.literalDword); };
    const auto pair = [&](unsigned sel) { return SourcePair(sel, i.literalDword); };
    if (i.encoding == InstEncoding::SOP1) {
        switch (i.opcode) {
        case 3: s[dst] = r(a); return good;
        case 4:
            if (dst >= 127) return false;
            Pair(dst, pair(a)); return good;
        case 7: s[dst] = ~r(a); scc = s[dst] != 0; return good;
        case 8:
            if (dst >= 127) return false;
            Pair(dst, ~pair(a)); scc = Pair(dst) != 0; return good;
        case 36: {
            if (dst >= 126) return false;
            const uint64_t old = Exec();
            const uint64_t next = old & pair(a);
            Pair(dst, old);
            Pair(126, next);
            scc = next != 0;
            return good;
        }
        default: return false;
        }
    }
    if (i.encoding == InstEncoding::SOPK) {
        const uint32_t immediate = static_cast<uint32_t>(i.sopkSimm);
        if (i.opcode == 15) {
            const uint32_t old = s[dst];
            s[dst] = old + immediate;
            scc = ((~(old ^ immediate) & (old ^ s[dst])) >> 31) != 0;
        } else if (i.opcode == 16) {
            s[dst] *= immediate;
        } else {
            return false;
        }
        return true;
    }
    if (i.encoding == InstEncoding::SOPC) {
        const uint32_t x = r(a);
        const uint32_t y = r(b);
        switch (i.opcode) {
        case 0: case 6: scc = x == y; break;
        case 1: case 7: scc = x != y; break;
        case 2: scc = int32_t(x) > int32_t(y); break;
        case 3: scc = int32_t(x) >= int32_t(y); break;
        case 4: scc = int32_t(x) < int32_t(y); break;
        case 5: scc = int32_t(x) <= int32_t(y); break;
        case 8: scc = x > y; break;
        case 9: scc = x >= y; break;
        case 10: scc = x < y; break;
        case 11: scc = x <= y; break;
        default: return false;
        }
        return good;
    }
    if (i.encoding != InstEncoding::SOP2) return false;
    if (i.opcode == 10) { s[dst] = r(scc ? a : b); return good; }
    if (i.opcode == 15 || i.opcode == 17 || i.opcode == 21 || i.opcode == 25 || i.opcode == 27) {
        if (dst >= 127) return false;
        const auto x = pair(a);
        const auto y = pair(b);
        const auto result = i.opcode == 15 ? x & y : i.opcode == 17 ? x | y :
                            i.opcode == 21 ? x & ~y : i.opcode == 25 ? ~(x & y) : ~(x | y);
        Pair(dst, result);
        scc = result != 0;
        return good;
    }
    const uint32_t x = r(a);
    const uint32_t y = r(b);
    uint32_t z;
    switch (i.opcode) {
    case 0: z = x + y; scc = z < x; break;
    case 2: z = x + y; scc = ((~(x ^ y) & (x ^ z)) >> 31) != 0; break;
    case 3: z = x - y; scc = (((x ^ y) & (x ^ z)) >> 31) != 0; break;
    case 30: z = x << (y & 31); scc = z != 0; break;
    case 32: z = x >> (y & 31); scc = z != 0; break;
    case 34: z = uint32_t(int32_t(x) >> (y & 31)); scc = z != 0; break;
    case 38: z = x * y; break;
    default: return false;
    }
    s[dst] = z;
    return good;
}

}  // namespace fl::shaders::compute

namespace fl::shaders {

namespace {

bool CaptureExport(const GcnInst& i, const compute::Wave& wave, std::span<VertexExports> vertices) {
    const bool position = i.expTarget == 12;
    if (i.expCompressed || (!position && (i.expTarget < 32 || i.expTarget >= 32 + VertexExports{}.parameters.size())))
        return false;
    const uint32_t sources = uint32_t(i.hex >> 32);
    for (uint64_t active = wave.Exec(); active; active &= active - 1) {
        const unsigned lane = std::countr_zero(active);
        if (lane >= vertices.size()) return false;
        auto& vertex = vertices[lane];
        const unsigned output = position ? 0 : i.expTarget - 31;
        auto& dest = position ? vertex.position : vertex.parameters[output - 1];
        for (unsigned n = 0; n < 4; ++n) {
            if (i.expEn & (1u << n)) dest[n] = wave.v[(sources >> (n * 8)) & 255][lane];
        }
        vertex.written |= 1u << output;
    }
    return true;
}

struct DispatchGrid {
    std::array<uint32_t, 3> groups;
    std::array<uint32_t, 3> localSize;
    uint32_t groupIdMask;
    uint32_t localIdCount;
    uint32_t ldsWords = 0;
};

struct WaveCursor {
    compute::Wave registers;
    uint32_t dword = 0;
    unsigned budget = 200000;
};

ComputeResult RunWave(WaveCursor& cursor, std::span<const GcnInst> instructions,
                      std::span<VertexExports> output, compute::Transaction& transaction) {
    auto& wave = cursor.registers;
    auto& d = cursor.dword;
    while (d < instructions.size() && cursor.budget > 0) {
        --cursor.budget;
        const auto& i = instructions[d];
        if (i.lengthDwords == 0) return {"branch to non-instruction", d};
        if (i.encoding == InstEncoding::SOPP) {
            if (i.opcode == 1 || (i.opcode == 10 && output.empty())) return {nullptr, d, i};
            bool branch = false;
            switch (i.opcode) {
            case 0: case 12: break;
            case 2: branch = true; break;
            case 4: branch = !wave.scc; break;
            case 5: branch = wave.scc; break;
            case 6: branch = wave.Pair(106) == 0; break;
            case 7: branch = wave.Pair(106) != 0; break;
            case 8: branch = wave.Exec() == 0; break;
            case 9: branch = wave.Exec() != 0; break;
            default: return {"unsupported scalar control", d, i};
            }
            if (branch) {
                const int64_t target = int64_t(d) + 1 + int16_t(i.hex & 0xffff);
                if (target < 0 || target >= int64_t(instructions.size()))
                    return {"branch outside compute program", d, i};
                d = uint32_t(target);
                continue;
            }
        } else {
            bool ok;
            switch (i.encoding) {
            case InstEncoding::EXP: ok = !output.empty() && CaptureExport(i, wave, output); break;
            case InstEncoding::SMRD: case InstEncoding::MUBUF: case InstEncoding::MTBUF:
            case InstEncoding::DS: case InstEncoding::MIMG: ok = wave.MemoryOp(i, transaction); break;
            case InstEncoding::SOP1: case InstEncoding::SOP2: case InstEncoding::SOPC: case InstEncoding::SOPK:
                ok = wave.Scalar(i); break;
            default: ok = wave.Vector(i); break;
            }
            if (!ok) return {"unsupported instruction or invalid memory", d, i};
        }
        d += i.lengthDwords;
    }
    return {"compute dispatch did not terminate", d};
}

ComputeResult ExecuteWaves(std::span<const uint32_t> code, std::span<const uint32_t> userData,
                           const DispatchGrid& grid,
                           uint32_t firstVertex, std::span<VertexExports> vertices,
                           ComputeMemory& memory, std::span<std::optional<uint32_t>> gds) {
    if (code.empty() || code.size() > 2048) return {"invalid shader code range"};
    std::vector<GcnInst> instructions(code.size());
    for (uint32_t d = 0; d < code.size();) {
        const auto i = DecodeInstruction(code.data() + d, uint32_t(code.size()) - d);
        if (!i.lengthDwords || i.lengthDwords > code.size() - d)
            return {"truncated instruction", d, i};
        instructions[d] = i;
        d += i.lengthDwords;
    }
    std::vector<uint32_t> lds(grid.ldsWords);
    compute::Transaction transaction{memory, {}, gds, {}, lds};
    const uint32_t localThreads = grid.localSize[0] * grid.localSize[1] * grid.localSize[2];
    const uint32_t wavesPerGroup = (localThreads + 63) / 64;
    const uint32_t groupCount = grid.groups[0] * grid.groups[1] * grid.groups[2];
    std::vector<WaveCursor> waves(wavesPerGroup);
    for (uint32_t group = 0; group < groupCount; ++group) {
        std::ranges::fill(lds, 0);
        const auto output = vertices.empty() ? vertices :
            vertices.subspan(group * 64, (std::min)(size_t{64}, vertices.size() - group * 64));
        const uint32_t groupId[] = {group % grid.groups[0], (group / grid.groups[0]) % grid.groups[1],
                                    group / grid.groups[0] / grid.groups[1]};
        for (uint32_t waveIndex = 0; waveIndex < wavesPerGroup; ++waveIndex) {
            auto& cursor = waves[waveIndex];
            cursor = {};
            auto& wave = cursor.registers;
            const uint32_t firstLocal = waveIndex * 64;
            const uint32_t lanes = output.empty() ? (std::min)(64u, localThreads - firstLocal) : uint32_t(output.size());
            std::copy(userData.begin(), userData.end(), wave.s.begin());
            size_t sgpr = userData.size();
            for (unsigned dim = 0; dim < 3; ++dim) {
                if (grid.groupIdMask & (1u << dim)) wave.s[sgpr++] = groupId[dim];
            }
            wave.Pair(126, lanes == 64 ? ~0ull : (uint64_t{1} << lanes) - 1);
            for (uint32_t lane = 0; lane < lanes; ++lane) {
                const uint32_t local = firstLocal + lane;
                wave.v[0][lane] = output.empty() ? local % grid.localSize[0] : firstVertex + group * 64 + lane;
                if (grid.localIdCount >= 2) wave.v[1][lane] = (local / grid.localSize[0]) % grid.localSize[1];
                if (grid.localIdCount == 3) wave.v[2][lane] = local / grid.localSize[0] / grid.localSize[1];
            }
        }
        for (;;) {
            std::optional<uint32_t> barrier;
            unsigned ended = 0;
            for (auto& wave : waves) {
                const auto result = RunWave(wave, instructions, output, transaction);
                if (result.failure) return result;
                if (result.instruction.opcode == 1) ++ended;
                else if (barrier && *barrier != result.dword) return {"divergent workgroup barriers", result.dword};
                else barrier = result.dword;
            }
            if (!barrier) break;
            if (ended) return {"wave exited before workgroup barrier", *barrier};
            for (auto& wave : waves) ++wave.dword;
        }
    }
    if (!vertices.empty() && !transaction.pending.empty()) return {"unexpected vertex shader stores"};
    std::vector<ComputeWrite> writes;
    writes.reserve(transaction.pending.size());
    for (const auto& [address, value] : transaction.pending) writes.push_back({address, value});
    if (!memory.Commit(writes)) return {"compute output not writable"};
    for (const auto& [index, value] : transaction.pendingGds) gds[index] = value;
    return {nullptr, 0, {}, writes.size()};
}

}  // namespace

ComputeResult ExecuteGcnCompute(std::span<const uint32_t> code,
                                const gpu::ComputeDispatchPlan& plan, ComputeMemory& memory,
                                std::span<std::optional<uint32_t>> gds) {
    const uint32_t userCount = (plan.resources[1] >> 1) & 31;
    const uint32_t groupIdMask = (plan.resources[1] >> 7) & 7;
    const uint32_t localIdCount = ((plan.resources[1] >> 11) & 3) + 1;
    const auto invalid = [](uint32_t size) { return size == 0 || size > 65535; };
    if (userCount > 16 || localIdCount > 3 || (plan.resources[1] & 0x400) != 0 || plan.initiator != 1 ||
        std::ranges::any_of(plan.groups, invalid) || std::ranges::any_of(plan.localSize, invalid))
        return {"unsupported dispatch geometry"};
    const uint64_t groups = uint64_t{plan.groups[0]} * plan.groups[1] * plan.groups[2];
    const uint64_t threads = uint64_t{plan.localSize[0]} * plan.localSize[1] * plan.localSize[2];
    if (groups > 8192 || threads > 1024) return {"unsupported dispatch geometry"};
    const uint32_t ldsWords = ((plan.resources[1] >> 15) & 0x1ffu) * 128;
    if (ldsWords > 16384) return {"unsupported LDS size"};
    return ExecuteWaves(code, std::span(plan.userData).first(userCount),
                        {plan.groups, plan.localSize, groupIdMask, localIdCount, ldsWords}, 0, {}, memory, gds);
}

ComputeResult ExecuteGcnVertex(std::span<const uint32_t> code,
                               std::span<const uint32_t, 16> userData,
                               uint32_t firstVertex, std::span<VertexExports> vertices,
                               ComputeMemory& memory) {
    if (vertices.empty() || vertices.size() > 65536 || UINT32_MAX - firstVertex < vertices.size() - 1)
        return {"unsupported vertex range"};
    return ExecuteWaves(code, userData, {{uint32_t((vertices.size() + 63) / 64), 1, 1}, {64, 1, 1}, 0, 1},
                        firstVertex, vertices, memory, {});
}

static void AppendVertexTexels(std::vector<VertexTexel>& texels, const VertexExports& vertex,
                              unsigned parameterCount) {
    auto position = vertex.position;
    position[1] ^= 0x80000000; // guest and Vulkan positive-height viewport Y
    texels.push_back(position);
    texels.insert(texels.end(), vertex.parameters.begin(), vertex.parameters.begin() + parameterCount);
}

std::vector<VertexTexel> ExpandQuadExports(std::span<const VertexExports> vertices) {
    if (vertices.empty() || vertices.size() % 4 || vertices.size() > 65536 ||
        std::ranges::any_of(vertices, [](const auto& vertex) { return vertex.written != 0x3f; })) return {};
    constexpr std::array<unsigned, 6> corners{0, 1, 2, 0, 2, 3};
    std::vector<VertexTexel> texels;
    texels.reserve(vertices.size() / 4 * corners.size() * 6);
    for (size_t quad = 0; quad < vertices.size(); quad += 4) {
        for (const unsigned corner : corners) {
            AppendVertexTexels(texels, vertices[quad + corner], 5);
        }
    }
    return texels;
}

std::vector<VertexTexel> PackIndexedExports(std::span<const VertexExports> vertices,
                                          std::span<const uint32_t> indices, uint16_t requiredOutputs,
                                          unsigned parameterCount) {
    if (parameterCount > VertexExports{}.parameters.size()) return {};
    std::vector<VertexTexel> texels;
    texels.reserve(indices.size() * (parameterCount + 1));
    for (const uint32_t index : indices) {
        if (index >= vertices.size() || (vertices[index].written & requiredOutputs) != requiredOutputs) return {};
        AppendVertexTexels(texels, vertices[index], parameterCount);
    }
    return texels;
}

}  // namespace fl::shaders
