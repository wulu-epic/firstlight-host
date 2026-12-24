#include "gpu/compute_packet_trace.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/nonzero_scan.h"
#include "gpu/pm4_decode.h"
#include "hle/libgnm_queue.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {
namespace {

void TraceScalarTableLoads(uint64_t address, uint64_t table) {
    constexpr uint32_t kCodeWords = 2048;
    if (table < 0x1000000 || !fl::hle::ReadableRange(address, kCodeWords * sizeof(uint32_t)))
        return;
    const auto* code = reinterpret_cast<const uint32_t*>(address);
    const uint32_t tail = fl::shaders::BinaryInfoOffset(code, kCodeWords);
    if (tail == fl::shaders::kBinaryInfoNotFound) return;
    const uint32_t end = fl::shaders::WalkInstructionsToEndpgm(code, tail, true);
    std::array<bool, 256> seen{};
    for (uint32_t d = 0; d < end;) {
        const auto inst = fl::shaders::DecodeInstruction(code + d, end - d);
        if (inst.lengthDwords == 0 || inst.lengthDwords > end - d) break;
        if (inst.encoding == fl::shaders::InstEncoding::SMRD && inst.opcode <= 3 &&
            inst.smrdImm && inst.src[0].code == 12 && inst.smrdOffset < seen.size() &&
            !seen[inst.smrdOffset]) {
            seen[inst.smrdOffset] = true;
            const uint64_t ptr = table + uint64_t{inst.smrdOffset} * sizeof(uint32_t);
            uint32_t words[8]{};
            const size_t bytes = inst.smrdCount * sizeof(uint32_t);
            if (bytes <= sizeof(words) && fl::hle::ReadableRange(ptr, bytes)) {
                std::memcpy(words, reinterpret_cast<const void*>(ptr), bytes);
                FL_LOG("[g12-ui-compute-load] cs=%llx d=%u table=%llx off=%x dst=s%u count=%u "
                       "words=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
                       static_cast<unsigned long long>(address), d, static_cast<unsigned long long>(table),
                       inst.smrdOffset, inst.dst[0].code, inst.smrdCount,
                       words[0], words[1], words[2], words[3], words[4], words[5], words[6], words[7]);
            }
        }
        d += inst.lengthDwords;
    }
}

void TraceUiQuadBufferInputs(const ComputeDispatchPlan& plan) {
    if (plan.programAddress != 0x16da86900ull) return;
    for (size_t slot : {0u, 4u, 8u}) {
        const auto buffer = DecodeGnmBufferDescriptor(
            std::span<const uint32_t, 4>(plan.userData.data() + slot, 4));
        if (!buffer || buffer->ByteSize() == 0 || buffer->ByteSize() > 8 * 1024 * 1024 ||
            !fl::hle::ReadableRange(buffer->baseAddress, static_cast<size_t>(buffer->ByteSize()))) continue;
        size_t first = 0;
        const void* data = reinterpret_cast<const void*>(buffer->baseAddress);
        const bool nonzero = FirstNonZero(data, static_cast<size_t>(buffer->ByteSize()), &first);
        uint32_t head[4]{};
        std::memcpy(head, data, (std::min)(static_cast<size_t>(buffer->ByteSize()), sizeof(head)));
        FL_LOG("[g12-ui-quad-buffer] s%zu addr=%llx stride=%u records=%u nonzero=%d first=%zu "
               "head=%08x,%08x,%08x,%08x",
               slot, static_cast<unsigned long long>(buffer->baseAddress), buffer->stride,
               buffer->records, nonzero, first, head[0], head[1], head[2], head[3]);
    }
}

}  // namespace

void ComputePacketTrace::Packet(const Pm4Packet& packet, bool queueKick) {
    const auto plan = state_.Packet(packet);
    if (!plan) return;
    const auto& [address, groups, localSize, resources, userData, initiator] = *plan;
    if (queueKick) {
        if (!address) return;
        static thread_local std::array<uint64_t, 24> programs{};
        bool first = false;
        for (auto& seen : programs) {
            if (seen == address) return;
            if (seen == 0) { seen = address; first = true; break; }
        }
        if (!first) return;
    } else {
        if (groups[2] != 1 || (groups[0] != 120 && groups[0] != 15)) return;
        static std::atomic<unsigned> samples{0};
        if (samples.fetch_add(1) >= 8) return;
    }
    FL_LOG("[g12-ui-compute] lane=%s cs=%llx groups=%ux%ux%u local=%x,%x,%x rsrc=%08x/%08x init=%x",
           queueKick ? "kick" : "flip", static_cast<unsigned long long>(address), groups[0], groups[1],
           groups[2], localSize[0], localSize[1], localSize[2], resources[0], resources[1], initiator);
    for (size_t i = 0; i < userData.size(); i += 4)
        FL_LOG("[g12-ui-compute-ud] +%zu %08x %08x %08x %08x", i,
               userData[i], userData[i + 1], userData[i + 2], userData[i + 3]);
    if (!address) return;
    if (queueKick) TraceUiQuadBufferInputs(*plan);
    const uint64_t table = userData[12] | (uint64_t{userData[13]} << 32);
    TraceScalarTableLoads(address, table);
    fl::hle::DumpShaderProgram("CS", address, resources[0], resources[1], false, true);
}

void TraceUiComputeQueue(const uint32_t* words, size_t count) {
    static const bool enabled = std::getenv("FL_DIAG_GPU_QUEUE") != nullptr;
    if (!enabled || !words || count == 0 || count > 0x40000) return;
    class TraceSink final : public ICommandSink {
    public:
        void Packet(const Pm4Packet& packet) override {
            compute.Packet(packet, true);
            if (packet.type == 3 && packet.opcode != 0x10) {
                for (uint32_t i = 0; i < packet.count; ++i) {
                    const uint32_t value = packet.dwords[i];
                    if (value != 0x17a1f00 && value != 0x7a1f0000 &&
                        value != 0xf0089c00 && value != 0xee289c00) continue;
                    static std::atomic<unsigned> hits{0};
                    if (hits.fetch_add(1) < 32)
                        FL_LOG("[g12-ui-kick-ref] op=%02x word=%u value=%08x count=%u",
                               packet.opcode, i, value, packet.count);
                }
            }
            if (nested_ || packet.opcode != 0x3f || packet.count < 3) return;
            const uint64_t ib = packet.dwords[0] | (uint64_t{packet.dwords[1] & 0xffu} << 32);
            const uint32_t size = packet.dwords[2] & 0xffffu;
            if (!size || !fl::hle::ReadableRange(ib, size * sizeof(uint32_t))) return;
            nested_ = true;
            Pm4DecodeBuffer(reinterpret_cast<const uint32_t*>(ib), size, *this);
            nested_ = false;
        }

    private:
        ComputePacketTrace compute;
        bool nested_ = false;
    } sink;
    Pm4DecodeBuffer(words, count, sink);
}

}  // namespace fl::gpu
