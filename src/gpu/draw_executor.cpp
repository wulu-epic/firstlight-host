#include "gpu/draw_executor.h"

#include "base/fl_timer.h"
#include "base/log.h"
#include "gpu/compute_dispatch.h"

#include <atomic>
#include <cstdlib>
#include <mutex>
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
constexpr uint32_t kOpWriteData = 0x37;
constexpr uint32_t kOpDmaData = 0x50;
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
    const bool extent1Follows = std::exchange(expectColor1Extent_, false);
    if (packet.dwords == nullptr || packet.count == 0) return;
    // Read-only discriminator for the missing #11 entry surface. Packet
    // payloads are not decoded here: a matching pair is only a candidate
    // address until the packet's own layout and selectors are established.
    static const bool traceTarget = std::getenv("FL_DIAG_GPU_TARGET") != nullptr;
    if (UiComputeExecutionEnabled()) {
        if (const auto plan = computeDispatch_.Packet(packet)) {
            if (plan->programAddress == kTitleLightingCs) {
                lightingDispatches_.push_back({plans_.size(), *plan});
            } else if (!RunTitleSkinDispatch(*plan) && traceTarget) {
                RunUiComputeProgram(*plan);
            }
        }
    }
    if (traceTarget) {
        computeTrace_.Packet(packet);
        if (packet.type == 3 && (packet.opcode == 0x25 || packet.opcode == 0x2c ||
                                packet.opcode == 0x30 || packet.opcode == 0x35 ||
                                packet.opcode == 0x38 || packet.opcode == 0x9c)) {
            static std::atomic<unsigned> seen{0};
            if (seen.fetch_add(1) < 16)
                FL_LOG("[g12-late-draw-packet] op=%02x count=%u target=%x vs=%llx ps=%llx first=%08x",
                       packet.opcode, packet.count, state_.mrtBasePage,
                       static_cast<unsigned long long>(state_.vsProgramAddress),
                       static_cast<unsigned long long>(state_.psProgramAddress), packet.dwords[0]);
        }
    }
    const auto traceTargetDraw = [&](const DrawPlan& plan) {
        if (!traceTarget) return;
        if (plan.mrt1BasePage == 0x17a1f00u) {
            static std::atomic<unsigned> secondary[2]{};
            const bool armed = (plan.colorTargetMask & 0xf0u) != 0;
            if (secondary[armed].fetch_add(1) < 24)
                FL_LOG("[g12-menu-entry-mrt1] armed=%d vs=%llx ps=%llx color0=%x color1=%x mask=%x "
                       "info=%x pitch=%x slice=%x extent=%ux%u kind=%u count=%u",
                       armed, static_cast<unsigned long long>(plan.vsProgramAddress),
                       static_cast<unsigned long long>(plan.psProgramAddress), plan.mrtBasePage, plan.mrt1BasePage,
                       plan.colorTargetMask, plan.color1.info, plan.color1.pitch, plan.color1.slice,
                       plan.color1.width, plan.color1.height, static_cast<unsigned>(plan.kind), plan.vertexCount);
        }
        unsigned slot = 0;
        if (plan.mrtBasePage == 0x17a1f00u) slot = 0;
        else if (plan.mrtBasePage == 0x00ebd700u) slot = 1;
        else if (plan.mrtBasePage == 0x17c9d00u) slot = 2;
        else if (plan.mrtBasePage == 0x17d9c00u) slot = 3;
        else if (plan.mrtBasePage == 0x1799f00u) slot = 4;
        else if (plan.mrtBasePage == 0x1855900u) slot = 5;
        else if (plan.mrtBasePage == 0x185ff80u) slot = 6;
        else if (plan.mrtBasePage == 0x00eb2000u) slot = 7;
        else if (plan.mrtBasePage == 0x1852100u) slot = 8;
        else if (plan.mrtBasePage == 0x1854500u) slot = 9;
        else if (plan.mrtBasePage == 0x1854f00u) slot = 10;
        else if (plan.mrtBasePage == 0x188b600u) slot = 11;
        else if (plan.mrtBasePage == 0x186fe80u) slot = 12;
        else if (plan.mrtBasePage == 0x17b1e00u) slot = 13;
        else return;
        static std::atomic<unsigned> draws[14]{};
        const unsigned n = draws[slot].fetch_add(1) + 1;
        static std::mutex seenMutex;
        static uint64_t seen[14][64]{};
        bool newShader = false;
        {
            std::lock_guard lock(seenMutex);
            if (plan.psProgramAddress != 0) {
                unsigned i = 0;
                while (i < 64 && seen[slot][i] != 0 && seen[slot][i] != plan.psProgramAddress) ++i;
                if (i < 64 && seen[slot][i] == 0) {
                    seen[slot][i] = plan.psProgramAddress;
                    newShader = true;
                }
            }
        }
        if (n > 32 && !newShader && ((n & (n - 1)) != 0 || n > 65536)) return;
        FL_LOG("[gpu-target-draw] n=%u page=%x kind=%u vs=%llx ps=%llx input=%x extent=%ux%u cbinfo=%x count=%u prim=%x blend=%x psud=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
               n, plan.mrtBasePage, static_cast<unsigned>(plan.kind),
               static_cast<unsigned long long>(plan.vsProgramAddress),
               static_cast<unsigned long long>(plan.psProgramAddress),
               plan.sampledSurfacePage, plan.color0.width, plan.color0.height, plan.color0.info,
               plan.vertexCount, plan.primitiveType, plan.blendControl,
               plan.userDataPs[0], plan.userDataPs[1], plan.userDataPs[2], plan.userDataPs[3],
               plan.userDataPs[4], plan.userDataPs[5], plan.userDataPs[6], plan.userDataPs[7],
               plan.userDataPs[8], plan.userDataPs[9], plan.userDataPs[10], plan.userDataPs[11],
               plan.userDataPs[12], plan.userDataPs[13], plan.userDataPs[14], plan.userDataPs[15]);
    };
    if (traceTarget && (packet.opcode == 0x50 || packet.opcode == 0x40 ||
                        packet.opcode == 0x15 || packet.opcode == 0x37)) {
        constexpr uint64_t lo = 0x17a1f0000ull, hi = lo + 0x1000000ull;
        bool match = false;
        for (uint32_t i = 0; i < packet.count; ++i) {
            const uint64_t candidate = i + 1 < packet.count
                ? PacketAddress(packet.dwords[i], packet.dwords[i + 1]) : 0;
            const uint64_t pageCandidate = uint64_t{packet.dwords[i]} << 8;
            match |= (candidate >= lo && candidate < hi) ||
                     (pageCandidate >= lo && pageCandidate < hi);
        }
        static std::atomic<unsigned> matches{0}, dispatches{0};
        if ((match && matches.fetch_add(1) < 32) ||
            (packet.opcode == 0x15 && dispatches.fetch_add(1) < 8)) {
            const auto word = [&](uint32_t i) { return i < packet.count ? packet.dwords[i] : 0u; };
            FL_LOG("[gpu-target] op=%02x count=%u candidate=%d words=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
                   packet.opcode, packet.count, match ? 1 : 0,
                   word(0), word(1), word(2), word(3), word(4), word(5), word(6), word(7));
        }
    }
    if (traceTarget && packet.opcode != kOpSetSh) {
        constexpr uint32_t page = 0x188b600u;
        constexpr uint64_t address = uint64_t{page} << 8;
        for (uint32_t i = packet.opcode == kOpSetContext ? 1u : 0u; i < packet.count; ++i) {
            if (packet.dwords[i] != page &&
                (i + 1 >= packet.count || PacketAddress(packet.dwords[i], packet.dwords[i + 1]) != address))
                continue;
            static std::atomic<unsigned> hits{0};
            if (hits.fetch_add(1) < 24) {
                FL_LOG("[g12-r16-packet] op=%02x rel=%x word=%u count=%u value=%08x next=%08x",
                       packet.opcode, packet.opcode == kOpSetContext ? packet.dwords[0] + i - 1 : 0,
                       i, packet.count, packet.dwords[i], i + 1 < packet.count ? packet.dwords[i + 1] : 0);
            }
            break;
        }
    }
    if (traceTarget) {
        constexpr uint32_t first = 0xf0089c00u;
        constexpr uint32_t second = 0xee289c00u;
        for (uint32_t i = 0; i < packet.count; ++i) {
            const uint32_t value = packet.dwords[i];
            if (value != first && value != second && value != (first >> 8) &&
                value != (second >> 8)) continue;
            static std::atomic<unsigned> hits{0};
            if (hits.fetch_add(1) < 72) {
                const auto word = [&](uint32_t j) { return j < packet.count ? packet.dwords[j] : 0u; };
                FL_LOG("[g12-quad-args-packet] op=%02x at=%u value=%08x count=%u "
                       "words=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
                       packet.opcode, i, value, packet.count, word(0), word(1), word(2), word(3),
                       word(4), word(5), word(6), word(7));
            }
            break;
        }
    }
    // GNM sends exact dimensions after a complete color target setup.
    // Pitch and slice encode padded storage rather than the draw extent.
    if (extentFollows && packet.header == 0xc0001000u && packet.count == 1) {
        state_.color0.width = packet.dwords[0] & 0xffffu;
        state_.color0.height = packet.dwords[0] >> 16;
        return;
    }
    if (extent1Follows && packet.header == 0xc0001000u && packet.count == 1) {
        state_.color1.width = packet.dwords[0] & 0xffffu;
        state_.color1.height = packet.dwords[0] >> 16;
        return;
    }
    if (packet.opcode == kOpWriteData) {
        // G12-201: the upload path - the game's texture/DMA writes
        // (the UI atlas 17eaf00 and friends) were silently dropped,
        // so every sampled page read all-zero. The packet: control
        // (dst select at bits [17:16], write-confirm at bit 31),
        // addr lo/hi, then the data dwords. All non-NOP selectors
        // land in guest memory (the TC/L2 paths commit there too in
        // this model).
        if (packet.count >= 4) {
            const uint32_t control = packet.dwords[0];
            const uint32_t sel = (control >> 16) & 0x3u;
            const uint32_t words = packet.count - 3;
            if (sel != 0 && words <= 8192) {
                const uint64_t dst = PacketAddress(packet.dwords[1],
                                                   packet.dwords[2]);
                if (dst != 0) {
                    std::memcpy(reinterpret_cast<void*>(dst),
                                packet.dwords + 3,
                                static_cast<size_t>(words) * 4);
                    static unsigned logged = 0;
                    if (logged++ < 8) {
                        FL_LOG("[g12-wdata] sel=%u dst=%llx words=%u "
                               "head=%08x",
                               sel, static_cast<unsigned long long>(dst),
                               words, packet.dwords[3]);
                    }
                }
            }
        }
        return;
    }
    if (packet.opcode == kOpDmaData) {
        // G12-201: DMA_DATA - the second upload path (the SDMA-class
        // moves). Shape traced first; the copy executes once the
        // layout is named.
        static unsigned logged = 0;
        // G12-350g: raise the cap - hunting the UI texture atlas's
        // DMA (the 8MB eb2000 upload) among the shader-blob moves.
        if (logged++ < 64) {
            FL_LOG("[g12-dma] cnt=%u d0=%08x d1=%08x d2=%08x d3=%08x "
                   "d4=%08x d5=%08x",
                   packet.count, packet.dwords[0],
                   packet.count > 1 ? packet.dwords[1] : 0,
                   packet.count > 2 ? packet.dwords[2] : 0,
                   packet.count > 3 ? packet.dwords[3] : 0,
                   packet.count > 4 ? packet.dwords[4] : 0,
                   packet.count > 5 ? packet.dwords[5] : 0);
        }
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
            expectColor1Extent_ = base == 0x327 &&
                (values == 11 || values == 13 || values == 14);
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
                if (traceTarget && v == 0x17a1f00 && rel >= 0x318 && rel <= 0x381 &&
                    (rel - 0x318) % 15 == 0) {
                    static std::atomic<unsigned> seen{0};
                    if (seen.fetch_add(1) < 12)
                        FL_LOG("[g12-menu-entry-color] slot=%u rel=%x vs=%llx ps=%llx",
                               (rel - 0x318) / 15, rel, static_cast<unsigned long long>(state_.vsProgramAddress),
                               static_cast<unsigned long long>(state_.psProgramAddress));
                }
                if (rel >= 0x191 && rel - 0x191 < std::size(state_.psInputControl)) {
                    const unsigned slot = rel - 0x191;
                    state_.psInputControl[slot] = v;
                    state_.psInputControlMask |= 1u << slot;
                }
                switch (rel) {
                case 0x000: state_.depthRenderControl = v; break;
                case 0x002: state_.depthView = v; break;
                case 0x00b: state_.depthClear = v; break;
                case 0x010: state_.depthInfo = v; break;
                case 0x012: state_.depthReadPage = v; break;
                case 0x013: state_.stencilReadPage = v; break;
                case 0x014: state_.depthWritePage = v; break;
                case 0x015: state_.stencilWritePage = v; break;
                case 0x08e: state_.colorTargetMask = v; break;
                case 0x10b: state_.stencilControl = v; break;
                case 0x10c: state_.stencilReferenceMask = v; break;
                case 0x204: state_.clipControl = v; break;
                case 0x205: state_.rasterModeControl = v; break;
                case 0x1b4: state_.psInputAddress = v; break;
                case 0x1e0: state_.blendControl = v; break;
                case 0x1e1: state_.blendControl1 = v; break;
                case 0x1e2: state_.blendControl2 = v; break;
                case 0x1e3: state_.blendControl3 = v; break;
                case 0x1e4: state_.blendControl4 = v; break;
                case 0x1e5: state_.blendControl5 = v; break;
                case 0x200: state_.depthControl = v; break;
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
                case 0x327:
                    state_.mrt1BasePage = v;
                    state_.color1.width = 0;
                    state_.color1.height = 0;
                    break;
                case 0x328: state_.color1.pitch = v; break;
                case 0x329: state_.color1.slice = v; break;
                case 0x32a: state_.color1.view = v; break;
                case 0x32b: state_.color1.info = v; break;
                case 0x32c: state_.color1.attrib = v; break;
                case 0x336: state_.sceneColorPages[0] = v; break;
                case 0x33a: state_.color2Info = v; break;
                case 0x345: state_.sceneColorPages[1] = v; break;
                case 0x349: state_.color3Info = v; break;
                case 0x354: state_.sceneColorPages[2] = v; break;
                case 0x358: state_.color4Info = v; break;
                case 0x363: state_.color5BasePage = v; break;
                case 0x367: state_.color5Info = v; break;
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
        fl::diag::ScopedPhase planPacket(fl::diag::kPhasePlanPacket);
        DrawPlan plan = state_;
        plan.kind = DrawKind::Indexed;
        plan.maxIndexCount = packet.dwords[0];
        plan.indexAddress = PacketAddress(packet.dwords[1], packet.dwords[2]);
        plan.vertexCount = packet.dwords[3];
        plan.drawInitiator = packet.dwords[4];
        traceTargetDraw(plan);
        plans_.push_back(plan);
        return;
    }
    if (packet.opcode == kOpDrawIndirect && packet.count == 4) {
        fl::diag::ScopedPhase planPacket(fl::diag::kPhasePlanPacket);
        DrawPlan plan = state_;
        plan.kind = DrawKind::Indirect;
        if (indirectBaseAddress_ != 0) {
            plan.indirectArgumentsAddress = indirectBaseAddress_ + packet.dwords[0];
        }
        plan.indirectBaseVertexSgpr = packet.dwords[1] & 0xffffu;
        plan.indirectStartInstanceSgpr = packet.dwords[2] & 0xffffu;
        plan.drawInitiator = packet.dwords[3];
        traceTargetDraw(plan);
        plans_.push_back(plan);
        return;
    }
    if (packet.opcode == kOpDrawIndexAuto && packet.count == 2) {
        fl::diag::ScopedPhase planPacket(fl::diag::kPhasePlanPacket);
        // Payload = {index_count, draw_initiator} (the PS4 emitter
        // law, E-G5.3). Snapshot the whole state per draw.
        DrawPlan plan = state_;
        plan.vertexCount = packet.dwords[0];
        plan.drawInitiator = packet.dwords[1];
        traceTargetDraw(plan);
        plans_.push_back(plan);
        if (traceTarget && plan.mrt1BasePage == 0x188b600u &&
            (plan.colorTargetMask & 0xf0u) != 0) {
            static std::atomic<unsigned> secondaryDraws{0};
            if (secondaryDraws.fetch_add(1) < 12) {
                FL_LOG("[g12-r16-color1] ps=%llx mrt=%x info=%x extent=%ux%u mask=%x blend=%x",
                       static_cast<unsigned long long>(plan.psProgramAddress), plan.mrt1BasePage,
                       plan.color1.info, plan.color1.width, plan.color1.height,
                       plan.colorTargetMask, plan.blendControl1);
            }
        }
        static unsigned drawExecLogs;
        if (LogSample(drawExecLogs, 32, 512)) {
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
        }
        return;
    }
}

void FrameExecutor::Reset() {
    lightingDispatches_.clear();
    state_ = DrawPlan{};
    plans_.clear();
    indirectBaseAddress_ = 0;
    expectColorExtent_ = false;
    expectColor1Extent_ = false;
    computeTrace_ = {};
    computeDispatch_ = {};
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
