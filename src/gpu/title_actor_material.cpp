#include "gpu/title_scene_material.h"
#include "shaders/gcn_spirv.h"

namespace fl::gpu {

TitleActorMaterial IdentifyTitleActorMaterial(uint64_t vs, uint64_t ps, uint32_t indexCount) {
    if (vs == 0x158c15800ull && ps == 0x158c1e200ull && indexCount == 37191)
        return TitleActorMaterial::Delsin;
    if (vs == 0x15b1f1f00ull && ps == 0x15b202200ull && indexCount == 43422)
        return TitleActorMaterial::Fetch;
    if (vs == 0x158bfcd00ull && ps == 0x158c0be00ull && indexCount == 71364)
        return TitleActorMaterial::DelsinBody;
    if (vs == 0x15b1cc000ull && ps == 0x15b1f1500ull && (indexCount == 3357 || indexCount == 10092))
        return TitleActorMaterial::FetchBody;
    if (vs == 0x158bff700ull && ps == 0x158c0a300ull && (indexCount == 3435 || indexCount == 11979))
        return TitleActorMaterial::DelsinCube;
    if (vs == 0x158c00300ull && ps == 0x158c0b500ull && indexCount == 13809)
        return TitleActorMaterial::DelsinCubeCloth;
    if (vs == 0x15b1c5a00ull && ps == 0x15b1e2c00ull && indexCount == 24912)
        return TitleActorMaterial::FetchCloth;
    if (vs == 0x158bf2d00ull && ps == 0x158c0e400ull && indexCount == 12672)
        return TitleActorMaterial::DelsinDetail;
    if (vs == 0x15b1c3800ull && ps == 0x15b1f2400ull && indexCount == 13440)
        return TitleActorMaterial::FetchDetail;
    if (vs == 0x15b1c7c00ull && ps == 0x15b1dfa00ull && indexCount == 6921)
        return TitleActorMaterial::FetchCube;
    if (vs == 0x15b1daf00ull && ps == 0x15b1df100ull &&
        (indexCount == 2592 || indexCount == 4536 || indexCount == 6990 || indexCount == 1728))
        return TitleActorMaterial::FetchCubeCloth;
    return TitleActorMaterial::None;
}

uint32_t TitleMeshRasterFacing(uint64_t vs, uint64_t ps, uint32_t indexCount, uint32_t rasterMode) {
    constexpr uint64_t kCloudPs = 0x15c68b700ull;
    if (ps == kCloudPs || IdentifyTitleActorMaterial(vs, ps, indexCount) != TitleActorMaterial::None)
        return rasterMode & 7u;
    return 0;
}

std::span<const uint32_t, 8> TitleActorBodyInputs(TitleActorMaterial actor) {
    static constexpr uint32_t delsin[] = {0, 1, 2, 4, 5, 6, 7, 8};
    static constexpr uint32_t fetch[] = {0, 1, 3, 4, 5, 6, 7, 7};
    static constexpr uint32_t direct[] = {0, 1, 2, 3, 4, 5, 6, 7};
    if (IsTitleActorCube(actor) || IsTitleActorDetail(actor)) return direct;
    return actor == TitleActorMaterial::FetchBody ? std::span(fetch) : std::span(delsin);
}

void BindTitleActorMaterial(TitleActorMaterial actor, shaders::GcnSpirvIntr& iface) {
    constexpr auto table = kSceneScalarStart;
    static constexpr shaders::PsResourceBinding images[] = {{0, 0}};
    static constexpr shaders::PsResourceBinding samplers[] = {{8, kSceneSamplerStart}};
    // Both programs read the same table layout. Delsin loads its two V#
    // descriptors into the opposite SGPR groups from the Fetch shader.
    static constexpr shaders::PsResourceBinding delsin[] = {
        {12, table, 0, false, 3}, {12, table, 0, false, 4}, {12, table + 1}, {16, table + 2},
    };
    static constexpr shaders::PsResourceBinding fetch[] = {
        {12, table, 0, false, 3}, {12, table, 0, false, 4}, {12, table + 2}, {16, table + 1},
    };
    static constexpr shaders::PsResourceBinding delsinImages[] = {
        {32, 1}, {24, 4}, {.sgpr = 16, .binding = 5, .oneDimensional = true}, {0, 0}, {0, 2, 1},
        {.sgpr = 16, .binding = 5, .epoch = 6, .oneDimensional = true}, {24, 4, 1}, {32, 1, 1}, {24, 3, 2},
    };
    static constexpr shaders::PsResourceBinding fetchImages[] = {
        {24, 4}, {24, 5, 1}, {16, 3}, {16, 1, 1}, {24, 2, 2}, {0, 0},
    };
    static constexpr shaders::PsResourceBinding delsinSamplers[] = {{8, kSceneSamplerStart}, {40, kSceneSamplerStart + 1}};
    static constexpr shaders::PsResourceBinding fetchSamplers[] = {{8, kSceneSamplerStart}, {32, kSceneSamplerStart + 1}};
    static constexpr shaders::PsResourceBinding delsinBody[] = {{12, table}, {40, table + 1}, {44, table + 2}, {48, table + 2}};
    static constexpr shaders::PsResourceBinding fetchBody[] = {
        {12, table}, {16, table + 1}, {12, table + 1, 0, false, 210},
        {12, table + 1, 0, false, 211}, {12, table + 1, 0, false, 212}, {12, table + 1, 0, false, 213},
    };
    static constexpr shaders::PsResourceBinding cubeImages[] = {
        {32, 5}, {24, 4}, {16, 6}, {16, 1, 4}, {.sgpr = 0, .binding = 0, .cubeFaces = true},
        {32, 2, 2}, {32, 7, 4}, {0, 8, 1}, {40, 3},
    };
    static constexpr shaders::PsResourceBinding clothImages[] = {
        {16, 5}, {32, 4}, {24, 6}, {16, 1, 3}, {16, 3, 4}, {.sgpr = 0, .binding = 0, .cubeFaces = true},
        {0, 2, 1}, {36, 7}, {0, 8, 2},
    };
    constexpr auto sampler = kSceneSamplerStart;
    static constexpr shaders::PsResourceBinding cubeSamplers[] = {
        {8, sampler}, {44, sampler + 1, 0, false, 27}, {44, sampler + 2, 0, false, 291}, {60, sampler + 1},
    };
    static constexpr shaders::PsResourceBinding clothSamplers[] = {
        {8, sampler}, {44, sampler + 1, 0, false, 27}, {44, sampler + 2, 0, false, 299}, {24, sampler + 1},
    };
    static constexpr shaders::PsResourceBinding cubeScalars[] = {
        {12, table}, {16, table + 1}, {32, table + 2}, {40, table + 3}, {48, table + 3},
    };
    static constexpr shaders::PsResourceBinding fetchClothImages[] = {{0, 0}, {16, 1}, {16, 1, 4}};
    static constexpr shaders::PsResourceBinding fetchClothSamplers[] = {{8, sampler}, {24, sampler + 1}};
    static constexpr shaders::PsResourceBinding fetchClothScalars[] = {{12, table}, {32, table + 1}, {24, table + 2}, {0, table + 2}};
    static constexpr shaders::PsResourceBinding delsinDetailImages[] = {
        {0, 0}, {.sgpr = 36, .binding = 1, .oneDimensional = true},
        {.sgpr = 16, .binding = 2, .oneDimensional = true}, {24, 3},
    };
    static constexpr shaders::PsResourceBinding fetchDetailImages[] = {
        {.sgpr = 0, .binding = 0, .oneDimensional = true}, {16, 1},
        {.sgpr = 16, .binding = 2, .epoch = 4, .oneDimensional = true},
        {.sgpr = 24, .binding = 3, .oneDimensional = true},
    };
    static constexpr shaders::PsResourceBinding delsinDetailScalars[] = {
        {12, table}, {16, table + 1}, {28, table + 2}, {12, table + 2, 0, false, 362},
    };
    static constexpr shaders::PsResourceBinding fetchDetailScalars[] = {{12, table}, {24, table + 1}, {32, table + 1}};
    static constexpr shaders::PsResourceBinding fetchCubeImages[] = {
        {16, 5}, {24, 4}, {16, 1, 4}, {.sgpr = 0, .binding = 0, .cubeFaces = true},
        {0, 6, 1}, {0, 2, 2}, {40, 7}, {40, 3, 1},
    };
    static constexpr shaders::PsResourceBinding fetchCubeClothImages[] = {
        {32, 5}, {16, 4}, {24, 1}, {.sgpr = 0, .binding = 0, .cubeFaces = true},
        {.sgpr = 0, .binding = 3, .epoch = 1, .oneDimensional = true},
        {0, 2, 4}, {0, 6, 5}, {0, 7, 6},
    };
    static constexpr shaders::PsResourceBinding fetchCubeSamplers[] = {
        {8, sampler}, {32, sampler + 1, 0, false, 21}, {32, sampler + 2, 0, false, 287}, {60, sampler + 1},
    };
    static constexpr shaders::PsResourceBinding fetchCubeClothSamplers[] = {
        {8, sampler}, {24, sampler + 1}, {20, sampler + 2}, {40, sampler + 1},
    };
    static constexpr shaders::PsResourceBinding fetchCubeScalars[] = {
        {12, table}, {16, table + 1}, {40, table + 2}, {36, table + 3}, {56, table + 3},
    };
    static constexpr shaders::PsResourceBinding fetchCubeClothScalars[] = {
        {12, table}, {16, table + 3}, {40, table + 3}, {20, table + 1},
        {20, table + 2, 0, false, 318}, {20, table + 2, 0, false, 321},
    };
    if (actor == TitleActorMaterial::FetchCube || actor == TitleActorMaterial::FetchCubeCloth) {
        const bool isCloth = actor == TitleActorMaterial::FetchCubeCloth;
        iface.images = isCloth ? std::span(fetchCubeClothImages) : std::span(fetchCubeImages);
        iface.samplers = isCloth ? std::span(fetchCubeClothSamplers) : std::span(fetchCubeSamplers);
        iface.scalarBuffers = isCloth ? std::span<const shaders::PsResourceBinding>(fetchCubeClothScalars) :
            std::span(fetchCubeScalars);
        return;
    }
    if (IsTitleActorDetail(actor)) {
        const bool isFetch = actor == TitleActorMaterial::FetchDetail;
        iface.images = isFetch ? std::span(fetchDetailImages) : std::span(delsinDetailImages);
        iface.samplers = samplers;
        iface.scalarBuffers = isFetch ? std::span<const shaders::PsResourceBinding>(fetchDetailScalars) : delsinDetailScalars;
        return;
    }
    if (actor == TitleActorMaterial::FetchCloth) {
        iface.images = fetchClothImages;
        iface.samplers = fetchClothSamplers;
        iface.scalarBuffers = fetchClothScalars;
        return;
    }
    const bool cloth = actor == TitleActorMaterial::DelsinCubeCloth;
    if (IsTitleActorCube(actor)) {
        iface.images = cloth ? std::span(clothImages) : std::span(cubeImages);
        iface.samplers = cloth ? std::span(clothSamplers) : std::span(cubeSamplers);
        iface.scalarBuffers = cubeScalars;
        return;
    }
    if (actor == TitleActorMaterial::DelsinBody) {
        iface.images = delsinImages;
        iface.samplers = delsinSamplers;
        iface.scalarBuffers = delsinBody;
        return;
    }
    if (actor == TitleActorMaterial::FetchBody) {
        iface.images = fetchImages;
        iface.samplers = fetchSamplers;
        iface.scalarBuffers = fetchBody;
        return;
    }
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = actor == TitleActorMaterial::Fetch ? std::span(fetch) : std::span(delsin);
}

std::optional<SceneMaterial> DecodeTitleActorBodyMaterial(std::span<const uint32_t, 16> ud,
                                                         std::span<const uint32_t> table,
                                                         TitleActorMaterial actor) {
    const bool fetch = actor == TitleActorMaterial::FetchBody;
    const bool fetchCloth = actor == TitleActorMaterial::FetchCloth;
    const bool cube = IsTitleActorCube(actor);
    const bool fetchCube = actor == TitleActorMaterial::FetchCube || actor == TitleActorMaterial::FetchCubeCloth;
    const bool detail = IsTitleActorDetail(actor);
    const bool fetchDetail = actor == TitleActorMaterial::FetchDetail;
    const auto address = ud[12] | (uint64_t{ud[13]} << 32);
    if (address < 0x1000000 || table.size() != TitleActorBodyTableWords(actor)) return std::nullopt;
    SceneMaterial material;
    const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
    if (!entry || !entry->baseAddress || (cube ? (!IsTitleActorHdrCube(*entry) || ud[5] != 0xa000) :
        (entry->type != (fetchDetail ? 8u : 9u) || entry->depth != 1 || entry->tileMode != 13)))
        return std::nullopt;
    material.images.push_back(*entry);
    const unsigned samplerOffset = cube ? (fetchCube ? 56u : 64u) : detail ? 24u : fetchCloth ? 8u : 40u;
    for (unsigned offset = 0; offset < samplerOffset; offset += 8) {
        const auto image = DecodeGnmImageDescriptor(std::span<const uint32_t, 8>(table.data() + offset, 8));
        const bool oneDimensional = image && image->type == 8 && image->height == 1 &&
            (detail || (!fetch && !cube && offset == 32) ||
             (actor == TitleActorMaterial::FetchCubeCloth && offset == 16));
        if (!image || (image->type != 9 && !oneDimensional) || image->depth != 1 ||
            image->tileMode != 13 || !image->baseAddress)
            return std::nullopt;
        material.images.push_back(*image);
    }
    material.samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    const unsigned scalarOffset = cube ? samplerOffset + 8 : detail ? samplerOffset : samplerOffset + 4;
    for (unsigned offset = samplerOffset; offset < scalarOffset; offset += 4)
        material.samplers.push_back({table[offset], table[offset + 1], table[offset + 2], table[offset + 3]});
    material.scalars.push_back({address, table.size_bytes()});
    constexpr unsigned cubeRecords[] = {15, 7, 16};
    for (unsigned offset = scalarOffset; offset < table.size(); offset += 4) {
        const auto scalar = DecodeGnmBufferDescriptor(std::span<const uint32_t, 4>(table.data() + offset, 4));
        const unsigned records = cube ? cubeRecords[(offset - scalarOffset) / 4] : fetch ? 16 : fetchDetail ? 13 :
            offset == scalarOffset ? 15 : detail ? 2 : 21;
        if (!scalar || !scalar->baseAddress || scalar->stride != 16 || scalar->records != records)
            return std::nullopt;
        material.scalars.push_back({scalar->baseAddress, static_cast<size_t>(scalar->ByteSize())});
    }
    return material;
}

std::optional<SceneMaterial> DecodeTitleActorMaterial(std::span<const uint32_t, 16> ud,
                                                     std::span<const uint32_t, 8> table) {
    const auto entry = DecodeGnmImageDescriptor(ud.first<8>());
    const auto shortBuffer = DecodeGnmBufferDescriptor(table.first<4>());
    const auto longBuffer = DecodeGnmBufferDescriptor(table.last<4>());
    const auto address = ud[12] | (uint64_t{ud[13]} << 32);
    if (!entry || !entry->baseAddress || entry->type != 9 || entry->depth != 1 ||
        entry->tileMode != 13 || entry->dataFormat != 35 || entry->numberFormat != 0 ||
        !shortBuffer || !longBuffer || !shortBuffer->baseAddress || !longBuffer->baseAddress ||
        shortBuffer->stride != 16 || shortBuffer->records != 4 ||
        longBuffer->stride != 16 || longBuffer->records != 11 || address < 0x1000000) return std::nullopt;
    SceneMaterial material;
    material.images = {*entry};
    material.samplers.push_back({ud[8], ud[9], ud[10], ud[11]});
    material.scalars = {{address, table.size_bytes()}, {shortBuffer->baseAddress, 64}, {longBuffer->baseAddress, 176}};
    return material;
}

}  // namespace fl::gpu
