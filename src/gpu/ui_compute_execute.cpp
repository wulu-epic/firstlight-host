#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "base/log.h"
#include "gpu/gnm_image_descriptor.h"
#include "gpu/ui_compute_guest.h"

namespace fl::gpu {
namespace {

constexpr std::array<uint64_t, 3> kPrograms{0x1799e6200ull, 0x1799e5900ull, 0x16da86900ull};
struct Replay {
    size_t next = 0;
    unsigned packetLogs = 0;
    std::array<std::optional<uint32_t>, 0x10000 / 4> gds{};
    std::array<ComputeDispatchPlan, 2> pending;
    uint64_t copyDestination = 0;
    uint64_t lastAttemptedArgs = 0;
};
thread_local Replay replay;

}  // namespace

static char UiComputeMode() {
    static const char* mode = std::getenv("FL_G12_RUN_COMPUTE");
    return mode ? mode[0] : '\0';
}

bool UiComputeExecutionEnabled() { return UiComputeMode() == '1' || UiComputeMode() == '2'; }
bool UiComputeContinuousReplay() { return UiComputeMode() == '2'; }

static bool ExecuteProgram(const ComputeDispatchPlan& plan, bool logResult = true) {
    const auto code = GuestShader(plan.programAddress);
    if (code.empty()) return false;
    GuestComputeMemory memory;
    const auto result = fl::shaders::ExecuteGcnCompute(code, plan, memory, replay.gds);
    if (logResult) {
        FL_LOG("[g12-compute-exec] cs=%llx ok=%d stores=%zu error=%s d=%u op=%u enc=%u raw=%016llx rejected=%llx",
               static_cast<unsigned long long>(plan.programAddress), result.failure == nullptr,
               result.writes, result.failure ? result.failure : "none", result.dword,
               result.instruction.opcode, static_cast<unsigned>(result.instruction.encoding),
               static_cast<unsigned long long>(result.instruction.hex),
               static_cast<unsigned long long>(memory.rejectedAddress));
        // E30 diagnostic: dump the failing shader's full code once, so the
        // unsupported-op census decodes from the real guest bytes.
        if (static_cast<bool>(std::getenv("FL_DUMP_COMPUTE_CODE")) && result.failure) {
            static const uint64_t onceAddress = plan.programAddress;
            static bool dumped = false;
            if (!dumped && plan.programAddress == onceAddress) {
                dumped = true;
                const auto path = std::filesystem::path("F:/firstlight-title-validation/logs") /
                    ("g12_585_code_" + std::to_string(plan.programAddress >> 8) + ".bin");
                std::ofstream file(path, std::ios::binary);
                file.write(reinterpret_cast<const char*>(code.data()),
                           static_cast<std::streamsize>(code.size() * sizeof(uint32_t)));
                FL_LOG("[g12-compute-exec] code dump=%s dwords=%zu", path.string().c_str(), code.size());
            }
        }
    }
    if (!result.failure && plan.programAddress == kPrograms[2]) {
        const auto vertices = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(plan.userData.data() + 4, 4));
        const auto indirect = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(plan.userData.data() + 8, 4));
        uint32_t vertex[8]{};
        uint32_t args[4]{};
        if (vertices && indirect && vertices->ByteSize() >= sizeof(vertex) && indirect->ByteSize() >= sizeof(args) &&
            memory.Read(vertices->baseAddress, vertex) && memory.Read(indirect->baseAddress, args)) {
            FL_LOG("[g12-compute-quad-output] vertices=%llx head=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x "
                   "indirect=%llx args=%u,%u,%u,%u",
                   static_cast<unsigned long long>(vertices->baseAddress), vertex[0], vertex[1], vertex[2], vertex[3],
                   vertex[4], vertex[5], vertex[6], vertex[7],
                   static_cast<unsigned long long>(indirect->baseAddress), args[0], args[1], args[2], args[3]);
        }
    }
    return !result.failure;
}

bool RunTitleSkinDispatch(const ComputeDispatchPlan& plan) {
    static const char* const enabled = std::getenv("FL_G12_TITLE_ACTORS");
    if (!enabled || enabled[0] != '1' || !IsTitleSkinDispatch(plan)) return false;
    static thread_local unsigned logged[2]{};
    auto& sampleCount = logged[plan.groups[0] >= 64];
    const bool logResult = sampleCount < 12;
    if (logResult) ++sampleCount;
    ExecuteProgram(plan, logResult);
    return true;
}

static bool CopyGdsCount(uint64_t address) {
    constexpr uint32_t source = 0x408;
    const auto value = replay.gds[source / 4];
    if (!value) return false;
    const shaders::ComputeWrite write{address, *value};
    GuestComputeMemory memory;
    if (!memory.Commit(std::span(&write, 1))) return false;
    FL_LOG("[g12-compute-gds-copy] source=%x destination=%llx value=%u", source,
           static_cast<unsigned long long>(address), *value);
    return true;
}

void RunUiComputeProgram(const ComputeDispatchPlan& plan) {
    // TEMP G12-543: prove this function runs at all.
    {
        static unsigned ruLogged = 0;
        if (ruLogged++ < 2000)
            FL_LOG("[compute-ru] cs=%llx groups=%u,%u,%u",
                   static_cast<unsigned long long>(plan.programAddress),
                   plan.groups[0], plan.groups[1], plan.groups[2]);
    }
    // The adaptive analyzer produces the display writer's scalar weights.
    if (plan.programAddress == 0x16dabc200ull) {
        if (UiComputeExecutionEnabled()) ExecuteProgram(plan);
        return;
    }
    const auto candidate = std::find(kPrograms.begin(), kPrograms.end(), plan.programAddress);
    const auto index = static_cast<size_t>(candidate - kPrograms.begin());
    const bool continuous = UiComputeContinuousReplay();
    const bool measuredGroups = plan.groups[0] == 11 || (continuous && index != 0 && plan.groups[0] == 26);
    if (candidate == kPrograms.end() || index != replay.next || !measuredGroups ||
        plan.groups[1] != 1 || plan.groups[2] != 1 ||
        plan.localSize != std::array<uint32_t, 3>{64, 1, 1}) return;
    ++replay.next;
    if (!continuous) {
        if (!ExecuteProgram(plan)) replay.next = kPrograms.size();
        return;
    }
    if (index < 2) {
        replay.pending[index] = plan;
        return;
    }

    // Collect the whole captured sequence before writing. The queue walker
    // can encounter the same IB through both fence paths during one frame.
    const auto indirect = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(plan.userData.data() + 8, 4));
    if (!replay.copyDestination || !indirect || indirect->ByteSize() != 16 ||
        plan.groups != replay.pending[1].groups || indirect->baseAddress == replay.lastAttemptedArgs) return;
    GuestComputeMemory memory;
    uint32_t current[4]{};
    if (!memory.Read(indirect->baseAddress, current) || current[0] != 0) return;
    const uint64_t table = plan.userData[12] | (uint64_t{plan.userData[13]} << 32);
    uint32_t descriptor[4]{};
    if (!memory.Read(table + 16, descriptor)) return;
    const auto count = DecodeGnmBufferDescriptor(descriptor);
    if (!count || count->baseAddress != replay.copyDestination || count->ByteSize() < 4) return;
    replay.lastAttemptedArgs = indirect->baseAddress;
    if (ExecuteProgram(replay.pending[0]) && ExecuteProgram(replay.pending[1]) && CopyGdsCount(replay.copyDestination))
        ExecuteProgram(plan);
}

void RunUiComputeQueuePacket(const Pm4Packet& packet) {
    if (packet.type != 3) return;
    const auto* p = packet.dwords;
    if (packet.opcode == 0x50 && packet.count == 6) {
        const uint32_t bytes = p[5] & 0x1fffff;
        const uint32_t destination = p[3];
        const uint32_t modes = p[0] & ((3u << 29) | (3u << 20));
        if (modes == ((2u << 29) | (1u << 20)) && p[4] == 0 && bytes &&
            (destination % 4) == 0 && (bytes % 4) == 0 &&
            uint64_t{destination} + bytes <= replay.gds.size() * 4) {
            std::fill_n(replay.gds.begin() + destination / 4, bytes / 4, p[1]);
            if (UiComputeContinuousReplay() && destination <= 0x408 && destination + bytes >= 0x40c) {
                replay.next = 0;
                replay.copyDestination = 0;
            }
        }
        // The measured four-byte GDS readback follows the second dispatch
        // in PM4. Publish the append counter before dispatching its reader.
        if (replay.next == 2 && modes == (1u << 29) && bytes == 4 && p[2] == 0 && p[1] == 0x408) {
            const uint64_t address = destination | (uint64_t{p[4]} << 32);
            if (UiComputeContinuousReplay()) replay.copyDestination = address;
            else if (!CopyGdsCount(address)) replay.next = kPrograms.size();
        }
    }
    if (replay.next >= kPrograms.size()) return;
    if (replay.next == 0 || replay.packetLogs >= 80 ||
        (packet.opcode != 0x3f && packet.opcode != 0x40 && packet.opcode != 0x46 &&
         packet.opcode != 0x47 && packet.opcode != 0x48 && packet.opcode != 0x49 &&
         packet.opcode != 0x50 && packet.opcode != 0x58 && packet.opcode != 0x37)) return;
    ++replay.packetLogs;
    uint32_t payload[8]{};
    std::copy_n(p, (std::min)(packet.count, 8u), payload);
    FL_LOG("[g12-compute-packet] stage=%zu op=%02x count=%u words=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
           replay.next, packet.opcode, packet.count, payload[0], payload[1], payload[2], payload[3],
           payload[4], payload[5], payload[6], payload[7]);
}

}  // namespace fl::gpu
