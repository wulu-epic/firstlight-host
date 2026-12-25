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

void TraceQueueDispatchShape(const ComputeDispatchPlan& plan) {
    if (!plan.programAddress || plan.groups[1] != 1 || plan.groups[2] != 1) return;
    struct Shape { uint64_t address; uint32_t groups; };
    static thread_local std::array<Shape, 32> seen{};
    for (auto& shape : seen) {
        if (shape.address == plan.programAddress && shape.groups == plan.groups[0]) return;
        if (shape.address != 0) continue;
        shape = {plan.programAddress, plan.groups[0]};
        FL_LOG("[g12-queue-shape] cs=%llx groups=%u local=%u rsrc=%08x/%08x ud=%08x,%08x,%08x,%08x",
               static_cast<unsigned long long>(plan.programAddress), plan.groups[0], plan.localSize[0],
               plan.resources[0], plan.resources[1], plan.userData[0], plan.userData[4],
               plan.userData[8], plan.userData[12]);
        return;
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

size_t ComputeQueueCursor::Update(const uint32_t* words, size_t count) {
    // The counter walker replaces consumed fence headers with NOPs. Track
    // the submitted extent independently of those in-place changes.
    const size_t start = base_ == words && count >= previousCount_ ? previousCount_ : 0;
    previousCount_ = count;
    base_ = words;
    return start;
}

void TraceUiComputeQueue(const uint32_t* words, size_t count, bool management) {
    static const bool enabled = std::getenv("FL_DIAG_GPU_QUEUE") != nullptr;
    const bool run = UiComputeExecutionEnabled();
    if ((!enabled && !run) || !words || count > 0x40000) return;
    static thread_local ComputeQueueCursor cursors[2];
    const size_t firstNew = UiComputeContinuousReplay() ? cursors[management].Update(words, count) : 0;
    if (count == 0 || (!enabled && firstNew == count)) return;
    class TraceSink final : public ICommandSink {
    public:
        TraceSink(bool trace, bool execute, const uint32_t* firstNew)
            : trace_(trace), execute_(execute), firstNew_(firstNew) {}
        void Packet(const Pm4Packet& packet) override {
            if (trace_) compute.Packet(packet, true);
            const bool fresh = nested_ ? nestedFresh_ : packet.dwords + packet.count > firstNew_;
            if (execute_) {
                if (fresh) RunUiComputeQueuePacket(packet);
                if (const auto plan = dispatch.Packet(packet); fresh && plan) {
                    if (trace_) TraceQueueDispatchShape(*plan);
                    RunUiComputeProgram(*plan);
                }
            }
            if (trace_ && packet.type == 3 && packet.opcode != 0x10) {
                const auto* p = packet.dwords;
                if (packet.opcode == 0x24 || packet.opcode == 0x25 || packet.opcode == 0x27 ||
                    packet.opcode == 0x2c || packet.opcode == 0x2d || packet.opcode == 0x30 ||
                    packet.opcode == 0x35 || packet.opcode == 0x38 || packet.opcode == 0x9c) {
                    static std::atomic<unsigned> queuedDraws{0};
                    if (queuedDraws.fetch_add(1) < 16)
                        FL_LOG("[g12-queued-draw-packet] op=%02x count=%u nested=%d first=%08x",
                               packet.opcode, packet.count, nested_, p[0]);
                }
                const bool gdsDma = packet.opcode == 0x50 && packet.count == 6 &&
                    (((p[0] >> 29) & 3u) == 1 || ((p[0] >> 20) & 3u) == 1);
                const bool gdsCopy = packet.opcode == 0x40 && packet.count == 5 &&
                    ((p[0] & 15u) == 3 || ((p[0] >> 8) & 15u) == 3);
                const bool gdsWrite = packet.opcode == 0x37 && packet.count >= 4 &&
                    ((p[0] >> 8) & 15u) == 3;
                if (gdsDma || gdsCopy || gdsWrite) {
                    static std::atomic<unsigned> gdsLogs{0};
                    if (gdsLogs.fetch_add(1) < 32)
                        FL_LOG("[g12-ui-gds] op=%02x count=%u words=%08x,%08x,%08x,%08x,%08x,%08x",
                               packet.opcode, packet.count, p[0], p[1], p[2], p[3],
                               packet.count > 4 ? p[4] : 0, packet.count > 5 ? p[5] : 0);
                }
                for (uint32_t i = 0; i < packet.count; ++i) {
                    const uint32_t value = packet.dwords[i];
                    if (value == 0x17a1f00 || value == 0x7a1f0000) {
                        static std::atomic<unsigned> entryHits{0};
                        if (entryHits.fetch_add(1) < 16)
                            FL_LOG("[g12-menu-entry-kick] op=%02x word=%u value=%08x count=%u first=%08x",
                                   packet.opcode, i, value, packet.count, p[0]);
                    }
                    if (value != 0x17a1f00 && value != 0x7a1f0000 &&
                        value != 0xf0089c00 && value != 0xee289c00 &&
                        value != 0xf0069b00 && value != 0xee269b00) continue;
                    static std::atomic<unsigned> hits{0};
                    if (hits.fetch_add(1) < 32) {
                        uint32_t payload[6]{};
                        std::copy_n(p, (std::min)(packet.count, 6u), payload);
                        FL_LOG("[g12-ui-kick-ref] op=%02x word=%u value=%08x count=%u "
                               "words=%08x,%08x,%08x,%08x,%08x,%08x",
                               packet.opcode, i, value, packet.count, payload[0], payload[1],
                               payload[2], payload[3], payload[4], payload[5]);
                    }
                }
            }
            if (nested_ || packet.opcode != 0x3f || packet.count < 3) return;
            const uint64_t ib = packet.dwords[0] | (uint64_t{packet.dwords[1] & 0xffu} << 32);
            const uint32_t size = packet.dwords[2] & 0xffffu;
            if (!size || !fl::hle::ReadableRange(ib, size * sizeof(uint32_t))) return;
            nested_ = true;
            nestedFresh_ = fresh;
            Pm4DecodeBuffer(reinterpret_cast<const uint32_t*>(ib), size, *this);
            nested_ = false;
        }

    private:
        ComputePacketTrace compute;
        ComputeRegisterState dispatch;
        bool trace_;
        bool execute_;
        const uint32_t* firstNew_;
        bool nested_ = false;
        bool nestedFresh_ = false;
    } sink(enabled, run, words + firstNew);
    Pm4DecodeBuffer(words, count, sink);
}

}  // namespace fl::gpu
