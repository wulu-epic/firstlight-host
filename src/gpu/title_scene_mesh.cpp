// Keep the title meshes' material interfaces and export replay together
// so the CPU vertex outputs and Vulkan attachments use the same layout.
#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <set>
#include <cstdlib>
#include <utility>

#include "base/fl_timer.h"
#include "base/log.h"
#include "gpu/title_mesh_indices.h"
#include "gpu/vertex_memo.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_shblob.h"

namespace fl::gpu {
std::optional<SceneMaterial> DecodeTitleBackdropMaterial(const DrawPlan&, GuestComputeMemory&);
void TraceTitleBackdropSample(VulkanDrawRenderer&, DrawPlan, const UiQuadDraw&, shaders::GcnSpirvIntr);
namespace {

constexpr uint64_t kWorldVs = 0x15c665400;
constexpr uint64_t kWorldPs = 0x15c673e00;

// The world-mesh replay's memo site (vertex_memo.h).
constexpr uint64_t kVtxMemoWorldMesh = 1;

// The replay's identity: every plan word the replay or the material
// decode consumes that is not covered by the recorded read set.
std::vector<uint32_t> WorldMeshMemoIdentity(const DrawPlan& plan) {
    std::vector<uint32_t> identity;
    identity.reserve(40);
    for (const uint32_t word : plan.userDataVs) identity.push_back(word);
    for (const uint32_t word : plan.userDataPs) identity.push_back(word);
    identity.push_back(static_cast<uint32_t>(plan.indexAddress));
    identity.push_back(static_cast<uint32_t>(plan.indexAddress >> 32));
    identity.push_back(plan.vertexCount);
    identity.push_back(plan.maxIndexCount);
    identity.push_back(static_cast<uint32_t>(plan.vsProgramAddress));
    identity.push_back(static_cast<uint32_t>(plan.vsProgramAddress >> 32));
    identity.push_back(static_cast<uint32_t>(plan.psProgramAddress));
    identity.push_back(static_cast<uint32_t>(plan.psProgramAddress >> 32));
    return identity;
}

bool IsTitleBackdropMesh(const DrawPlan& plan) {
    return plan.vsProgramAddress == 0x160792900ull && plan.psProgramAddress == 0x15ffbdc00ull &&
        plan.vertexCount == 12;
}

bool IsLayeredTitleMesh(const DrawPlan& plan) {
    return (plan.vsProgramAddress == 0x15c667200ull && plan.psProgramAddress == 0x15c672100ull &&
            plan.vertexCount == 1101) ||
           (plan.vsProgramAddress == 0x15c668100ull && plan.psProgramAddress == 0x15c671100ull &&
            plan.vertexCount == 684);
}

bool IsProjectedTitleMesh(const DrawPlan& plan) {
    return plan.vsProgramAddress == 0x15c67fb00ull && plan.psProgramAddress == 0x15c674500ull &&
        (plan.vertexCount == 462 || plan.vertexCount == 396 || plan.vertexCount == 66);
}

bool IsBakedTitleMesh(const DrawPlan& plan) {
    return plan.vsProgramAddress == 0x160094d00ull && plan.psProgramAddress == 0x15ff7f200ull &&
        plan.vertexCount == 246;
}

bool IsTitleDetailMesh(const DrawPlan& plan) {
    return plan.vsProgramAddress == 0x15c669000ull && plan.psProgramAddress == 0x15c677b00ull &&
        plan.vertexCount == 480;
}

bool IsTitleMultiTextureMesh(const DrawPlan& plan) {
    return plan.vsProgramAddress == 0x15c664500ull && plan.psProgramAddress == 0x15c672900ull &&
        plan.vertexCount == 96;
}

bool IsTitleIndexedLayerMesh(const DrawPlan& plan) {
    return plan.vsProgramAddress == 0x15c680500ull && plan.psProgramAddress == 0x15c678500ull &&
        (plan.vertexCount == 240 || plan.vertexCount == 264);
}

std::optional<SceneMaterial> DecodeTitleIndexedLayer(const DrawPlan& plan, GuestComputeMemory& memory) {
    const auto ud = std::span(plan.userDataPs);
    const uint64_t address = ud[12] | (uint64_t{ud[13]} << 32);
    std::array<uint32_t, 24> table{};
    if (!memory.Read(address, table)) return std::nullopt;
    const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
    const auto layer0 = DecodeGnmImageDescriptor(std::span(table).first<8>());
    const auto layer1 = DecodeGnmImageDescriptor(std::span(table).subspan<8, 8>());
    const auto constants = DecodeGnmBufferDescriptor(std::span(table).last<4>());
    if (!entry || !layer0 || !layer1 || !constants ||
        constants->stride != 16 || constants->records != 13) return std::nullopt;
    SceneMaterial material;
    material.images = {*entry, *layer0, *layer1};
    material.samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    material.scalars.push_back({address, sizeof table});
    material.scalars.push_back({constants->baseAddress, static_cast<size_t>(constants->ByteSize())});
    return material;
}

std::optional<SceneMaterial> DecodeLayeredTitleMaterial(const DrawPlan& plan,
                                                       GuestComputeMemory& memory) {
    const auto ud = std::span(plan.userDataPs);
    const uint64_t address = ud[12] | (uint64_t{ud[13]} << 32);
    std::array<uint32_t, 64> table{};
    if (!memory.Read(address, table)) return std::nullopt;
    const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
    if (!entry) return std::nullopt;
    SceneMaterial material;
    material.images.push_back(*entry);
    for (const unsigned offset : {48u, 16u, 32u, 0u, 24u, 40u, 8u}) {
        const auto image = DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(table.data() + offset, 8));
        if (!image) return std::nullopt;
        material.images.push_back(*image);
    }
    material.samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    material.scalars.push_back({address, sizeof table});
    constexpr size_t minimumBytes[] = {444, 208};
    for (unsigned i = 0; i < 2; ++i) {
        const auto offset = 60 - 4 * i;
        const auto scalar = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(table.data() + offset, 4));
        if (!scalar || scalar->ByteSize() < minimumBytes[i] || scalar->ByteSize() > 1024) return std::nullopt;
        material.scalars.push_back({scalar->baseAddress, static_cast<size_t>(scalar->ByteSize())});
    }
    return material;
}

bool RenderWorldExport(VulkanDrawRenderer& renderer, DrawPlan target, unsigned exportIndex,
                       const UiQuadDraw& vertices, bool load, bool depth = false) {
    constexpr shaders::PsResourceBinding images[] = {
        {0, 0, 0}, {24, 1, 0}, {16, 2, 0}, {0, 3, 1}, {16, 4, 1}, {0, 5, 3},
        {16, 6, 2}, {24, 7, 1}, {32, 8, 0}, {0, 9, 5}, {28, 10, 0}, {16, 11, 6},
    };
    constexpr shaders::PsResourceBinding samplers[] = {{8, kSceneSamplerStart}};
    constexpr auto data = kSceneScalarStart + 1;
    constexpr shaders::PsResourceBinding scalars[] = {
        {12, kSceneScalarStart}, {36, data}, {40, data}, {24, data}, {0, data},
    };
    constexpr shaders::PsResourceBinding layeredImages[] = {
        {0, 0, 0}, {24, 1, 0}, {16, 2, 0}, {0, 3, 1},
        {0, 4, 3}, {28, 5, 0}, {16, 6, 2}, {0, 7, 5},
    };
    constexpr shaders::PsResourceBinding layeredScalars[] = {
        {12, kSceneScalarStart}, {36, data}, {24, data}, {16, data}, {0, data}, {20, data + 1},
    };
    constexpr shaders::PsResourceBinding projectedImages[] = {
        {0, 0}, {0, 1, 2}, {48, 2}, {.sgpr = 0, .binding = 3, .epoch = 5, .oneDimensional = true},
        {40, 4}, {56, 5},
    };
    constexpr shaders::PsResourceBinding projectedSamplers[] = {
        {8, kSceneSamplerStart}, {36, kSceneSamplerStart + 1}, {28, kSceneSamplerStart + 2},
    };
    constexpr shaders::PsResourceBinding projectedScalars[] = {
        {12, kSceneScalarStart}, {16, data}, {24, data}, {64, data + 1},
    };
    constexpr shaders::PsResourceBinding bakedImages[] = {
        {0, 0}, {16, 1}, {16, 2, 1}, {.sgpr = 24, .binding = 3, .oneDimensional = true},
    };
    constexpr shaders::PsResourceBinding bakedScalars[] = {{12, kSceneScalarStart}, {24, data}, {44, data}};
    constexpr shaders::PsResourceBinding detailImages[] = {
        {0, 0}, {.sgpr = 16, .binding = 1, .oneDimensional = true}, {0, 2, 2}, {0, 3, 4},
    };
    constexpr shaders::PsResourceBinding detailScalars[] = {
        {12, kSceneScalarStart}, {28, data}, {20, data}, {16, data}, {0, data},
    };
    constexpr shaders::PsResourceBinding multiImages[] = {
        {0, 0}, {16, 9}, {16, 3, 1}, {0, 5, 1}, {0, 7, 2}, {16, 1, 2},
        {24, 4}, {0, 6, 4}, {16, 8, 3}, {0, 2, 6}, {0, 10, 10},
    };
    constexpr shaders::PsResourceBinding multiScalars[] = {
        {12, kSceneScalarStart}, {28, data}, {32, data}, {16, data}, {12, data + 1, 0, false, 276},
    };
    constexpr shaders::PsResourceBinding indexedLayerImages[] = {{0, 0}, {16, 1}, {16, 2, 1}};
    constexpr shaders::PsResourceBinding indexedLayerScalars[] = {
        {12, kSceneScalarStart}, {24, data}, {12, data, 0, false, 145},
        {12, data, 0, false, 193}, {12, data, 0, false, 194},
    };
    const bool backdrop = IsTitleBackdropMesh(target);
    const bool layered = IsLayeredTitleMesh(target);
    const bool projected = IsProjectedTitleMesh(target);
    const bool baked = IsBakedTitleMesh(target);
    const bool detail = IsTitleDetailMesh(target);
    const bool multi = IsTitleMultiTextureMesh(target);
    const bool indexedLayer = IsTitleIndexedLayerMesh(target);
    shaders::GcnSpirvIntr iface{};
    iface.samplerSet = 1;
    iface.images = layered ? std::span<const shaders::PsResourceBinding>(layeredImages) : images;
    iface.samplers = samplers;
    iface.scalarBuffers = layered ? std::span<const shaders::PsResourceBinding>(layeredScalars) : scalars;
    if (projected) {
        iface.images = projectedImages;
        iface.samplers = projectedSamplers;
        iface.scalarBuffers = projectedScalars;
        iface.flatInputMask = 0x38;
        iface.rawBuffer = {kSceneScalarStart + 3, 28, 1, 1u << 4};
    } else if (baked) {
        iface.images = bakedImages;
        iface.scalarBuffers = bakedScalars;
        iface.flatInputMask = 1u << 3;
        iface.rawBuffer = {kSceneScalarStart + 2, 28, 1, 1u << 10};
    } else if (detail) {
        iface.images = detailImages;
        iface.scalarBuffers = detailScalars;
    } else if (multi) {
        iface.images = multiImages;
        iface.scalarBuffers = multiScalars;
    } else if (indexedLayer) {
        iface.images = indexedLayerImages;
        iface.scalarBuffers = indexedLayerScalars;
        iface.flatInputMask = 1u << 3;
        iface.rawBuffer = {data, 4, 13, 1u << 6, true};
    }
    if (backdrop) {
        static constexpr shaders::PsResourceBinding backdropImages[] = {{0, 0}};
        static constexpr shaders::PsResourceBinding backdropScalars[] = {
            {12, kSceneScalarStart}, {0, data}, {8, data + 1},
        };
        iface.images = backdropImages;
        iface.scalarBuffers = backdropScalars;
        iface.flatInputMask = 1u << 6;
    }
    iface.colorExportTarget = exportIndex;
    iface.unorm16Export = exportIndex == 1;
    iface.positionDepthAsColor = depth;
    if (!depth && vertices.sceneMaterial->screenDepthPage) iface.reversedDepthBinding = kSceneDepthBinding;
    iface.vgprCount = ((target.psRsrc1 & 63u) + 1u) * 4u;
    if (backdrop && exportIndex == 1) TraceTitleBackdropSample(renderer, target, vertices, iface);
    UiQuadDraw draw = vertices;
    if (!hle::TranslateProgram(target.psProgramAddress, true, &draw.pixelModule, nullptr, &iface)) {
        static bool logged[8]{};
        if (!std::exchange(logged[backdrop ? 7 : indexedLayer ? 6 : multi ? 5 : detail ? 4 : baked ? 3 : projected ? 2 : layered], true))
            FL_LOG("[title-world-mesh] ps=%llx export=%u pixel translation failed",
                   static_cast<unsigned long long>(target.psProgramAddress), exportIndex);
        return false;
    }
    target.colorExportTarget = exportIndex;
    ChainRoute route{};
    route.cls = ChainPassClass::kSceneGeometry;
    route.targetPage = target.mrtBasePage;
    route.loadPreviousColor = load;
    route.accumulateDepth = depth;
    if (!renderer.RenderChainPass(target, route, std::move(draw))) return false;
    static bool measured[10][7]{};
    const unsigned mesh = backdrop ? 9u : indexedLayer ? (target.vertexCount == 240 ? 7u : 8u) :
        multi ? 6 : detail ? 5 : baked ? 4 : projected ? 3 :
        layered ? (target.vertexCount == 1101 ? 1u : 2u) : 0u;
    if (!std::exchange(measured[mesh][depth ? 6 : exportIndex], true)) {
        const auto width = target.color0.width;
        const auto height = target.color0.height;
        if (depth) {
            std::vector<float> depths(size_t{width} * height);
            if (renderer.ChainReadback(target.mrtBasePage, depths.data(), depths.size() * sizeof(float),
                                       width, height, true)) {
                FL_LOG("[title-world-depth] indices=%u page=%x nonzero=%zu/%zu", target.vertexCount,
                       target.mrtBasePage, std::ranges::count_if(depths, [](float z) { return z > 0; }),
                       depths.size());
            }
            return true;
        }
        const unsigned bytesPerPixel = exportIndex == 1 || exportIndex == 4 || exportIndex == 5 ? 8 : 4;
        std::vector<uint8_t> values(size_t{width} * height * bytesPerPixel);
        if (renderer.ChainReadback(target.mrtBasePage, values.data(), values.size(), width, height)) {
            size_t nonzero = 0;
            for (size_t offset = 0; offset < values.size(); offset += bytesPerPixel) {
                const auto rgb = std::span(values).subspan(offset, bytesPerPixel * 3 / 4);
                nonzero += std::ranges::any_of(rgb, [](uint8_t value) { return value != 0; });
            }
            FL_LOG("[title-world-mesh] indices=%u export=%u page=%x rgb=%zu/%zu",
                   target.vertexCount, exportIndex, target.mrtBasePage, nonzero, values.size() / bytesPerPixel);
        }
    }
    return true;
}

}  // namespace

bool RenderLargeTitleMesh(VulkanDrawRenderer& renderer, const DrawPlan& plan,
                         std::array<bool, 5>& colorWritten, bool& loadDepth) {
    const bool world = plan.vsProgramAddress == kWorldVs && plan.psProgramAddress == kWorldPs &&
        plan.vertexCount == 30060;
    const bool hdrExport = plan.color5BasePage == 0x17c9d00 && plan.color5Info == 0x40f30 &&
        (plan.colorTargetMask & 0x700000u) == 0x700000u;
    const bool backdrop = IsTitleBackdropMesh(plan) && hdrExport;
    const bool projected = IsProjectedTitleMesh(plan);
    const bool baked = IsBakedTitleMesh(plan);
    const bool detail = IsTitleDetailMesh(plan);
    const bool multi = IsTitleMultiTextureMesh(plan);
    const bool indexedLayer = IsTitleIndexedLayerMesh(plan);
    const uint32_t inputCount = baked ? 4 : indexedLayer ? 6 : 8;
    const uint32_t inputMask = (1u << inputCount) - 1;
    if ((!world && !backdrop && !projected && !baked && !detail && !multi && !indexedLayer && !IsLayeredTitleMesh(plan)) ||
        plan.kind != DrawKind::Indexed || plan.indexType != 0 || plan.primitiveType != 4 ||
        plan.maxIndexCount < plan.vertexCount || plan.mrt1BasePage != 0x17a1f00 || plan.color1.info != 0x8830 ||
        plan.sceneColorPages[1] != 0x17b1e00 || plan.color3Info != 0x8828 ||
        (plan.colorTargetMask & 0xf0f0u) != 0xf0f0u || (plan.psInputControlMask & inputMask) != inputMask) return false;
    constexpr uint32_t projectedInputs[] = {0, 1, 2, 0x403, 0x404, 0x425, 0x406, 7};
    for (unsigned i = 0; i < inputCount; ++i)
        if (plan.psInputControl[i] !=
            (backdrop && i == 6 ? 0x406u : projected ? projectedInputs[i] : (baked || indexedLayer) && i == 3 ? 0x423u : i)) return false;
    // Vertex replay memoization (vertex_memo.h): the interpreter
    // re-runs the same shader on the same guest inputs every flip -
    // the measured dominant sustained cost (~116 ms/flip). The
    // identity covers the plan words above; the recorded read set
    // covers every guest byte the replay touches (the decode reads
    // are part of the run). The frame's ~25 distinct mesh draws each
    // reuse LAST frame's run of the same draw.
    GuestComputeMemory memory;
    const auto meshShader = [&] {
        fl::diag::ScopedPhase t(fl::diag::kPhaseMeshShader);
        auto code = GuestShader(plan.vsProgramAddress);
        return code;
    };
    const auto meshCode = meshShader();
    const auto memoIdentity = WorldMeshMemoIdentity(plan);
    auto* memo = meshCode.empty()
        ? nullptr
        : [&] {
            fl::diag::ScopedPhase t(fl::diag::kPhaseMeshLookup);
            return LookupVertexMemo(kVtxMemoWorldMesh, meshCode, memoIdentity, memory);
        }();
    UiQuadDraw draw;
    if (memo == nullptr) {
        // The full replay, recorded. Every early return here is a
        // rejected replay - nothing is stored and the caller fails
        // closed exactly as before.
        fl::diag::ScopedPhase replayTimer(fl::diag::kPhaseMeshReplay);
        std::vector<GuestReadRecord> records;
        memory.readRecord = &records;
        std::optional<SceneMaterial> decoded;
        if (world) {
            const uint64_t tableAddress = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
            std::array<uint32_t, 96> table{};
            if (!memory.Read(tableAddress, table)) return false;
            decoded = DecodeLargeSceneMaterial(plan.userDataPs, table);
        } else if (backdrop) {
            decoded = DecodeTitleBackdropMaterial(plan, memory);
        } else if (indexedLayer) {
            decoded = DecodeTitleIndexedLayer(plan, memory);
        } else if (projected || baked || detail || multi) {
            const auto ud = std::span(plan.userDataPs);
            const uint64_t address = ud[12] | (uint64_t{ud[13]} << 32);
            std::array<uint32_t, 88> table{};
            const auto words = std::span(table).first(multi ? 88 : 60);
            if (!memory.Read(address, words)) return false;
            const auto kind = multi ? TitleIndexedMaterial::MultiTexture : detail ? TitleIndexedMaterial::Detail :
                baked ? TitleIndexedMaterial::Baked : TitleIndexedMaterial::Projected;
            decoded = DecodeIndexedTitleMaterial(ud, words, kind);
        } else {
            decoded = DecodeLayeredTitleMaterial(plan, memory);
        }
        if (!decoded) {
            static bool logged[2]{};
            if (!std::exchange(logged[world], true))
                FL_LOG("[title-world-mesh] ps=%llx rejected material table",
                       static_cast<unsigned long long>(plan.psProgramAddress));
            return false;
        }
        const auto indices = ReadTitleIndices(plan, memory);
        if (indices.empty()) return false;
        const auto vertexCount = *std::ranges::max_element(indices) + 1;
        if (vertexCount > 8192) {
            static bool logged[2]{};
            if (!std::exchange(logged[world], true))
                FL_LOG("[title-world-mesh] ps=%llx rejected %u vertices",
                       static_cast<unsigned long long>(plan.psProgramAddress), vertexCount);
            return false;
        }
        const auto fetch = plan.userDataVs[0] | (uint64_t{plan.userDataVs[1]} << 32);
        const auto program = InlineUiVertexFetch(GuestShader(plan.vsProgramAddress), fetch, memory, true);
        if (program.empty()) return false;
        // TEMP drift probe: two consecutive frames of one mesh shape -
        // do the descriptor ADDRESSES drift while the table CONTENT
        // stays identical? (memo viability question)
        {
            static uint64_t lastVs = 0; static uint64_t lastTableAddr = 0;
            static std::array<uint32_t, 96> lastTable{};
            const uint64_t tableAddress = plan.userDataPs[12] | (uint64_t{plan.userDataPs[13]} << 32);
            if (world && plan.vsProgramAddress == lastVs && tableAddress != lastTableAddr) {
                std::array<uint32_t, 96> table{};
                if (memory.Read(tableAddress, table)) {
                    size_t diff = 0;
                    for (unsigned i = 0; i < 96; ++i) diff += table[i] != lastTable[i];
                    FL_LOG("[memo-drift] vs=%llx tableAddr %llx -> %llx contentDiff=%u/96",
                           static_cast<unsigned long long>(plan.vsProgramAddress),
                           static_cast<unsigned long long>(lastTableAddr),
                           static_cast<unsigned long long>(tableAddress), static_cast<unsigned>(diff));
                    lastTable = table;
                    lastTableAddr = tableAddress;
                }
            } else if (world && lastVs != plan.vsProgramAddress) {
                lastVs = plan.vsProgramAddress;
                lastTableAddr = tableAddress;
                std::array<uint32_t, 96> table{};
                if (memory.Read(tableAddress, table)) lastTable = table;
            }
        }
        std::vector<shaders::VertexExports> vertices(vertexCount);
        const auto result = shaders::ExecuteGcnVertex(program, plan.userDataVs, 0, vertices, memory);
        if (result.failure) {
            static bool logged[8]{};
            const unsigned mesh = indexedLayer ? 7 : multi ? 6 : detail ? 5 : baked ? 4 : projected ? 3 : world ? 0u :
                (plan.vertexCount == 1101 ? 1u : 2u);
            if (!std::exchange(logged[mesh], true))
                FL_LOG("[title-world-mesh] vs=%llx vertex rejected d=%u reason=%s",
                       static_cast<unsigned long long>(plan.vsProgramAddress), result.dword, result.failure);
            return false;
        }
        const uint32_t parameters = (baked || indexedLayer) ? 4 : projected ? 6 : (world || multi || backdrop) ? 8 : 7;
        draw.texels = shaders::PackIndexedExports(vertices, indices, (1u << (parameters + 1)) - 1, parameters);
        if (draw.texels.empty()) return false;
        shaders::QuadExportVertexModule(backdrop ? 1u << 6 : (baked || indexedLayer) ? 1u << 3 : projected ? 0x38u : 0,
                                       &draw.vertexModule, parameters);
        draw.sceneMaterial = std::make_shared<SceneMaterial>(std::move(*decoded));
        // Publish the run's outcome (the texels copy lands once per
        // input change; the reuse path moves them out and back).
        memory.readRecord = nullptr;
        // TEMP: dump the recorded read set once per mesh shape (the
        // remap design's evidence - which ranges must be re-based).
        {
            static std::set<uint64_t> loggedShapes;
            const auto shapeKey = plan.vsProgramAddress ^ (plan.vertexCount << 3);
            if (loggedShapes.insert(shapeKey).second && records.size() <= 4000) {
                for (const auto& r : records) {
                    FL_LOG("[memo-reads] vs=%llx vc=%u reads=%zu addr=%llx words=%zu head=%08x",
                           static_cast<unsigned long long>(plan.vsProgramAddress), plan.vertexCount,
                           records.size(), static_cast<unsigned long long>(r.address),
                           r.data.size(), r.data.empty() ? 0 : r.data[0]);
                }
            }
        }
        VertexMemoResult stored;
        stored.texels = draw.texels;
        stored.vertexModule = draw.vertexModule;
        stored.material = draw.sceneMaterial;
        StoreVertexMemo(kVtxMemoWorldMesh, meshCode, memoIdentity,
                        std::move(records), std::move(stored));
    } else {
        // Copy-out (not move-out): RenderWorldExport runs six times per
        // draw and can early-return on failure - a moved-out entry
        // would stay empty and poison every later frame's reuse. The
        // copy costs ~50us for the largest mesh; the replay it replaces
        // is ~8 ms.
        draw.texels = memo->result.texels;
        draw.vertexModule = memo->result.vertexModule;
        draw.sceneMaterial = memo->result.material;
    }
    const bool writesDepth = plan.depthReadPage == 0xeb2000 && plan.depthWritePage == 0xeb2000 &&
        plan.depthInfo == 0xa0000003u && plan.depthControl == 0x767 &&
        plan.depthRenderControl == 0 && plan.depthClear == 0;
    auto depthMaterial = draw.sceneMaterial;
    if (writesDepth && loadDepth) {
        auto material = std::make_shared<SceneMaterial>(*draw.sceneMaterial);
        material->screenDepthPage = plan.depthReadPage;
        draw.sceneMaterial = std::move(material);
    }
    auto target = plan;
    if (backdrop || (projected && hdrExport)) {
        target.mrtBasePage = plan.color5BasePage;
        target.color0.info = plan.color5Info;
        target.blendControl = plan.blendControl5;
        if (!RenderWorldExport(renderer, target, 5, draw, true) && backdrop) return false;
    }
    target.mrtBasePage = plan.mrt1BasePage;
    target.color0 = plan.color1;
    target.blendControl = plan.blendControl1;
    if (!RenderWorldExport(renderer, target, 1, draw, colorWritten[1])) return false;
    if (plan.sceneColorPages[0] == 0xebd700 && plan.color2Info == 0x8828 && (plan.colorTargetMask & 0xf00u)) {
        target.mrtBasePage = plan.sceneColorPages[0];
        target.color0.info = plan.color2Info;
        target.blendControl = plan.blendControl2;
        colorWritten[2] |= RenderWorldExport(renderer, target, 2, draw, colorWritten[2]);
    }
    target.mrtBasePage = plan.sceneColorPages[1];
    target.color0.info = plan.color3Info;
    target.blendControl = plan.blendControl3;
    colorWritten[3] |= RenderWorldExport(renderer, target, 3, draw, colorWritten[3]);
    if (plan.sceneColorPages[2] == 0x17b9e00 && plan.color4Info == 0x40f30 && (plan.colorTargetMask & 0xf0000u)) {
        target.mrtBasePage = plan.sceneColorPages[2];
        target.color0.info = plan.color4Info;
        target.blendControl = plan.blendControl4;
        colorWritten[4] |= RenderWorldExport(renderer, target, 4, draw, colorWritten[4]);
    }
    if (plan.mrtBasePage == 0x1799f00 && plan.color0.info == 0x8828 &&
        (plan.colorTargetMask & 0xfu) == 7) {
        RenderWorldExport(renderer, plan, 0, draw, true);
    }
    if (writesDepth) {
        draw.sceneMaterial = std::move(depthMaterial);
        target.mrtBasePage = plan.depthWritePage;
        target.color0.info = 0x710;
        target.colorTargetMask = 1;
        target.blendControl = 0x40000161;  // MAX for reversed depth.
        loadDepth |= RenderWorldExport(renderer, target, 0, draw, loadDepth, true);
    }
    return true;
}

}  // namespace fl::gpu
