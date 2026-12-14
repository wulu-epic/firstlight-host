#include "gpu/draw_executor.h"

#include "base/log.h"

#include <utility>

namespace fl::gpu {
namespace {

// E127 law (AMD PM4 opcode table / shadPS4 AmdGpu::PM4ItOpcode, and
// the gfx8 SPI register map): IT_SET_SH_REG = 0x76 with
// rel = abs - 0x2C00; IT_SET_CONTEXT_REG = 0x69 with rel = abs - 0xA000.
// The project's earlier map had the two opcodes swapped - every
// "SH"/"CTX" verdict measured before E127 is affected.
constexpr uint32_t kPsUserBase = 0x0C;  // SH rel: ud_PS_0..7 (T# = 0..3,
                                        // S# = 4..7), 16 slots total
constexpr uint32_t kVsUserBase = 0x4C;  // SH rel: ud_VS_0..7 (V# = 0..3)
constexpr uint32_t kPsProgramBase = 0x08;
constexpr uint32_t kVsProgramBase = 0x48;
constexpr uint32_t kOpSetBase = 0x11;
constexpr uint32_t kOpDrawIndirect = 0x24;
constexpr uint32_t kOpDrawIndex = 0x27;
constexpr uint32_t kOpIndexType = 0x2A;
constexpr uint32_t kOpDrawIndexAuto = 0x2D;
constexpr uint32_t kOpSetSh = 0x76;
constexpr uint32_t kOpSetContext = 0x69;
constexpr uint32_t kOpSetUconfig = 0x79;

void WriteProgramAddress(uint64_t& address, uint32_t part, uint32_t value) {
    // The 32-bit low and 8-bit high registers encode 256-byte pages.
    if (part == 0) {
        address = (address & 0xff0000000000ull) | (uint64_t{value} << 8);
    } else {
        address = (address & 0x00ffffffff00ull) | (uint64_t{value & 0xffu} << 40);
    }
}

uint64_t PacketAddress(uint32_t lo, uint32_t hi) {
    return (uint64_t{hi & 0xffffu} << 32) | lo;
}

}  // namespace

void FrameExecutor::Packet(const Pm4Packet& packet) {
    const bool extentFollows = std::exchange(expectColorExtent_, false);
    if (packet.dwords == nullptr || packet.count == 0) return;
    // GNM sends exact dimensions after a complete color target setup.
    // Pitch and slice encode padded storage rather than the draw extent.
    if (extentFollows && packet.header == 0xc0001000u && packet.count == 1) {
        state_.color0.width = packet.dwords[0] & 0xffffu;
        state_.color0.height = packet.dwords[0] >> 16;
        return;
    }
    if (packet.opcode == kOpSetUconfig) {
        const uint32_t first = packet.dwords[0] & 0xffffu;
        if (first <= 0x242 && 0x242 - first < packet.count - 1) {
            state_.primitiveType = packet.dwords[1 + 0x242 - first];
        }
        return;
    }
    if (packet.opcode == kOpSetSh || packet.opcode == kOpSetContext) {
        const uint32_t base = packet.dwords[0];
        if (packet.opcode == kOpSetContext) {
            const auto values = packet.count - 1;
            expectColorExtent_ =
                (base == 0x318 && (values == 11 || values == 13 || values == 14)) ||
                (base == 0x31f && values == 4);
        }
        for (uint32_t i = 1; i < packet.count; ++i) {
            const uint32_t rel = base + i - 1;
            const uint32_t v = packet.dwords[i];
            if (packet.opcode == kOpSetSh) {
                if (rel >= kPsUserBase && rel < kPsUserBase + 16) {
                    state_.userDataPs[rel - kPsUserBase] = v;
                    if (rel == kPsUserBase) {
                        // ud_PS_0 = the T# dword0 (the sampled image's
                        // base, 256B-page form) - the render target of
                        // the decode walk reads it back for the YUV
                        // binding (E-G5.4's law, now with its true
                        // carrier).
                        state_.sampledSurfacePage = v;
                    }
                } else if (rel >= kVsUserBase && rel < kVsUserBase + 16) {
                    state_.userDataVs[rel - kVsUserBase] = v;
                } else if (rel == kPsProgramBase || rel == kPsProgramBase + 1) {
                    WriteProgramAddress(state_.psProgramAddress, rel - kPsProgramBase, v);
                } else if (rel == kPsProgramBase + 2) {
                    state_.psRsrc1 = v;
                } else if (rel == kVsProgramBase || rel == kVsProgramBase + 1) {
                    WriteProgramAddress(state_.vsProgramAddress, rel - kVsProgramBase, v);
                } else if (rel == kVsProgramBase + 2) {
                    state_.vsRsrc1 = v;
                }
            } else {
                switch (rel) {
                case 0x1e0: state_.blendControl = v; break;
                case 0x318:
                    state_.mrtBasePage = v;
                    state_.color0.width = 0;
                    state_.color0.height = 0;
                    break;
                case 0x319: state_.color0.pitch = v; break;
                case 0x31a: state_.color0.slice = v; break;
                case 0x31b: state_.color0.view = v; break;
                case 0x31c: state_.color0.info = v; break;
                case 0x31d: state_.color0.attrib = v; break;
                default: break;
                }
            }
        }
        return;
    }
    if (packet.opcode == kOpIndexType) {
        state_.indexType = packet.dwords[0];
        return;
    }
    if (packet.opcode == kOpSetBase && packet.count == 3) {
        if ((packet.dwords[0] & 0xfu) == 1) {
            indirectBaseAddress_ = PacketAddress(packet.dwords[1], packet.dwords[2]);
        }
        return;
    }
    if (packet.opcode == kOpDrawIndex && packet.count == 5) {
        DrawPlan plan = state_;
        plan.kind = DrawKind::Indexed;
        plan.maxIndexCount = packet.dwords[0];
        plan.indexAddress = PacketAddress(packet.dwords[1], packet.dwords[2]);
        plan.vertexCount = packet.dwords[3];
        plan.drawInitiator = packet.dwords[4];
        plans_.push_back(plan);
        return;
    }
    if (packet.opcode == kOpDrawIndirect && packet.count == 4) {
        DrawPlan plan = state_;
        plan.kind = DrawKind::Indirect;
        if (indirectBaseAddress_ != 0) {
            plan.indirectArgumentsAddress = indirectBaseAddress_ + packet.dwords[0];
        }
        plan.indirectBaseVertexSgpr = packet.dwords[1] & 0xffffu;
        plan.indirectStartInstanceSgpr = packet.dwords[2] & 0xffffu;
        plan.drawInitiator = packet.dwords[3];
        plans_.push_back(plan);
        return;
    }
    if (packet.opcode == kOpDrawIndexAuto && packet.count == 2) {
        // Payload = {index_count, draw_initiator} (the PS4 emitter
        // law, E-G5.3). Snapshot the whole state per draw.
        DrawPlan plan = state_;
        plan.vertexCount = packet.dwords[0];
        plan.drawInitiator = packet.dwords[1];
        plans_.push_back(plan);
        FL_LOG("[g5-exec] draw #%zu count=%u init=%x yuv=%x mrt=%x "
               "cb=%x/%x/%x/%x/%x extent=%ux%u prim=%x blend=%x ps0=%x ps5=%x vs0=%x vs1=%x vs2=%x",
               plans_.size() - 1, plan.vertexCount, plan.drawInitiator,
               plan.sampledSurfacePage, plan.mrtBasePage,
               plan.color0.pitch, plan.color0.slice, plan.color0.view,
               plan.color0.info, plan.color0.attrib,
               plan.color0.width, plan.color0.height,
               plan.primitiveType, plan.blendControl,
               plan.userDataPs[0], plan.userDataPs[5],
               plan.userDataVs[0], plan.userDataVs[1],
               plan.userDataVs[2]);
        return;
    }
}

void FrameExecutor::Reset() {
    state_ = DrawPlan{};
    plans_.clear();
    indirectBaseAddress_ = 0;
    expectColorExtent_ = false;
}

bool IsTitleChainPass(const DrawPlan& plan) {
    if (plan.kind != DrawKind::Auto) return false;
    if (plan.vertexCount != 3 && plan.vertexCount != 4) return false;
    if (plan.color0.width != 1920 || plan.color0.height != 1080) {
        return false;
    }
    return plan.vsProgramAddress != 0 && plan.psProgramAddress != 0;
}

bool IsTitleAtlasPass(const DrawPlan& plan) {
    if (plan.kind != DrawKind::Auto) return false;
    if (plan.vertexCount != 4) return false;
    if (plan.primitiveType != 6) return false;  // the strip topology
    if (plan.color0.width == 0 || plan.color0.width > 1920 ||
        plan.color0.height == 0 || plan.color0.height > 1080) {
        return false;
    }
    return plan.vsProgramAddress != 0 && plan.psProgramAddress != 0;
}

// The upstream producer shape (G12-104: triangle-list draws at
// sub-display extents in the HDR chain). Routing still fails closed
// per program - this predicate only admits the shape to the router.
bool IsTitleProducerPass(const DrawPlan& plan) {
    if (plan.kind != DrawKind::Auto) return false;
    if (plan.vertexCount != 3 || plan.primitiveType != 4) return false;
    if (plan.color0.width == 0 || plan.color0.width > 1920 ||
        plan.color0.height == 0 || plan.color0.height > 1080) {
        return false;
    }
    return plan.vsProgramAddress != 0 && plan.psProgramAddress != 0;
}

}  // namespace fl::gpu
