#pragma once

#include "gpu/gnm_image_descriptor.h"

#include <array>
#include <optional>
#include <span>
#include <vector>

namespace fl::shaders { struct GcnSpirvIntr; }

namespace fl::gpu {

inline constexpr unsigned kSceneImageBindings = 12;
inline constexpr unsigned kSceneSamplerStart = kSceneImageBindings;
inline constexpr unsigned kSceneSamplerBindings = 5;
inline constexpr unsigned kSceneScalarStart = kSceneSamplerStart + kSceneSamplerBindings;
inline constexpr unsigned kSceneScalarBindings = 5;
inline constexpr unsigned kSceneDepthBinding = kSceneScalarStart + kSceneScalarBindings;

inline constexpr unsigned kTitleActorVertexLimit = 16384;

enum class TitleActorMaterial {
    None, Delsin, Fetch, DelsinBody, FetchBody, DelsinCube, DelsinCubeCloth, FetchCloth, DelsinDetail, FetchDetail,
    FetchCube, FetchCubeCloth,
    Count,
};
TitleActorMaterial IdentifyTitleActorMaterial(uint64_t vs, uint64_t ps, uint32_t indexCount);
uint32_t TitleMeshRasterFacing(uint64_t vs, uint64_t ps, uint32_t indexCount, uint32_t rasterMode);
void BindTitleActorMaterial(TitleActorMaterial actor, shaders::GcnSpirvIntr& iface);
std::span<const uint32_t, 8> TitleActorBodyInputs(TitleActorMaterial actor);
constexpr bool IsTitleActorBody(TitleActorMaterial actor) {
    return actor >= TitleActorMaterial::DelsinBody;
}
constexpr bool IsTitleActorCube(TitleActorMaterial actor) {
    return actor == TitleActorMaterial::DelsinCube || actor == TitleActorMaterial::DelsinCubeCloth ||
        actor == TitleActorMaterial::FetchCube || actor == TitleActorMaterial::FetchCubeCloth;
}
constexpr bool IsTitleActorDetail(TitleActorMaterial actor) {
    return actor == TitleActorMaterial::DelsinDetail || actor == TitleActorMaterial::FetchDetail;
}
constexpr size_t TitleActorBodyTableWords(TitleActorMaterial actor) {
    if (actor == TitleActorMaterial::FetchCloth) return 20;
    if (IsTitleActorDetail(actor)) return actor == TitleActorMaterial::FetchDetail ? 28u : 32u;
    if (actor == TitleActorMaterial::FetchCube || actor == TitleActorMaterial::FetchCubeCloth) return 76;
    return IsTitleActorCube(actor) ? 84u : actor == TitleActorMaterial::FetchBody ? 48u : 52u;
}
constexpr bool IsTitleActorHdrCube(const GnmImageDescriptor& image) {
    return image.type == 11 && image.tileMode == 8 && image.width == 8 && image.height == 8 &&
        image.depth == 1 && image.pitch == 8 && image.dataFormat == 12 && image.numberFormat == 7 &&
        image.baseLevel == 0 && image.lastLevel == 0;
}

constexpr bool IsTitleActorByteCube(const GnmImageDescriptor& image) {
    return image.type == 11 && image.tileMode == 8 && image.width == 1 && image.height == 1 &&
        image.depth == 1 && image.pitch == 64 && image.dataFormat == 10 && image.numberFormat == 0 &&
        image.baseLevel == 0 && image.lastLevel == 0;
}

struct SceneScalarSource {
    uint64_t address = 0;
    size_t bytes = 0;
};

struct SceneMaterial {
    std::vector<GnmImageDescriptor> images;
    std::vector<std::array<uint32_t, 4>> samplers;
    std::vector<SceneScalarSource> scalars;
    SceneScalarSource vertexScalar;
    bool fullscreen = false;
    uint32_t screenDepthPage = 0;
};

struct SceneMip {
    uint32_t width;
    uint32_t height;
    size_t sourceOffset;
    size_t sourceBytes;
    size_t linearBytes;
};

std::vector<SceneMip> SceneBcMips(const GnmImageDescriptor& image);
bool DetileSceneBcMip(const SceneMip& mip, uint32_t blockBytes,
                      std::span<const uint8_t> source, std::span<uint8_t> dest);
bool CopyLinearSceneRows(std::span<uint8_t> dest, std::span<const uint8_t> source,
                         uint32_t width, uint32_t height, uint32_t pitch);
enum class TitleIndexedMaterial { Projected, Baked, Detail, MultiTexture };
std::optional<SceneMaterial> DecodeIndexedTitleMaterial(
    std::span<const uint32_t, 16> ud, std::span<const uint32_t> table, TitleIndexedMaterial kind);
std::optional<SceneMaterial> DecodeTitleActorMaterial(std::span<const uint32_t, 16> ud,
                                                     std::span<const uint32_t, 8> table);
std::optional<SceneMaterial> DecodeTitleActorBodyMaterial(std::span<const uint32_t, 16> ud,
                                                         std::span<const uint32_t> table,
                                                         TitleActorMaterial actor);
std::optional<SceneMaterial> DecodeTitleIndexedLayer(std::span<const uint32_t, 16> ud,
                                                     std::span<const uint32_t, 24> table);
std::optional<SceneMaterial> DecodeLargeSceneMaterial(std::span<const uint32_t, 16> userData,
                                                     std::span<const uint32_t, 96> table);
std::optional<SceneMaterial> DecodeTitleCompositor(std::span<const uint32_t, 16> userData,
                                                  std::span<const uint32_t, 112> table);

// G12-543: the half-res display writer binds its texture INLINE in the
// PS user data (ud0..7) when the s12:s13 table's texture slot is still
// zero (the game's driver only populated the sampler + scalar words of
// the table). Returns the first 8 user-data words when they decode to
// a valid 2D image descriptor, so the caller can substitute them for
// the empty table slot instead of deferring the pass forever.
bool InlineMaterialTexture(std::span<const uint32_t, 16> userData,
                           std::span<uint32_t, 8> textureWordsOut);

}  // namespace fl::gpu
