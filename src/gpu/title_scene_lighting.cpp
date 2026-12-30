// Keep input snapshots and staged output images in the same dispatch-local
// bridge so publication and rollback share one lifetime.
#include "gpu/compute_dispatch.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

#include "base/log.h"
#include "gpu/ui_compute_guest.h"
#include "gpu/vulkan_draw.h"
#include "hle/libgnm_queue.h"

namespace fl::gpu {
namespace {

class TitleLightingMemory final : public shaders::ComputeMemory {
public:
    explicit TitleLightingMemory(VulkanDrawRenderer& renderer) : renderer_(renderer) {}

    bool Read(uint64_t address, std::span<uint32_t> words) override { return guest_.Read(address, words); }
    bool Commit(std::span<const shaders::ComputeWrite> writes) override {
        writes_.assign(writes.begin(), writes.end());
        return true;
    }

    bool ReadImageTexel(std::span<const uint32_t, 8> words, shaders::ImageTexelCoord coord,
                        std::span<uint32_t, 4> out) override {
        const auto image = DecodeGnmImageDescriptor(words);
        if (!image || image->baseLevel != 0 || coord.lod != 0 ||
            image->width != 1920 || image->height != 1080) return false;
        const auto format = ProduceVkFormat(image->dataFormat, image->numberFormat);
        const bool rgba16 = format == VK_FORMAT_R16G16B16A16_UNORM || format == VK_FORMAT_R16G16B16A16_SFLOAT;
        const bool r8 = format == VK_FORMAT_R8_UNORM || format == VK_FORMAT_R8_UINT;
        if (format != VK_FORMAT_R32_SFLOAT && format != VK_FORMAT_B8G8R8A8_UNORM &&
            !rgba16 && !r8) return false;
        const auto page = image->baseAddress >> 8;
        const bool smallMaskArray = page == 0x1882400 && image->type == 13 && r8 &&
            image->depth == 4 && (words[5] & 0x1fffu) == 0;
        if (!smallMaskArray && (image->type != 9 || image->depth != 1)) return false;
        if (coord.x >= image->width || coord.y >= image->height || coord.layer >= image->depth) {
            std::ranges::fill(out, 0);
            return true;
        }
        const auto key = std::pair{image->baseAddress, format};
        auto found = images_.find(key);
        if (found == images_.end()) {
            const size_t pixelCount = size_t{image->width} * image->height * image->depth;
            std::vector<uint32_t> pixels(r8 ? pixelCount / 4 : pixelCount * (rgba16 ? 2 : 1));
            if (image->depth == 1 && renderer_.HasChainTarget(page)) {
                if (!renderer_.ChainReadback(page, pixels.data(), pixels.size() * sizeof(uint32_t),
                                             image->width, image->height, true)) return false;
            } else if (smallMaskArray) {
                const size_t layerBytes = size_t{image->width} * image->height;
                const size_t backingBytes = size_t{image->pitch} * 1088 * image->depth;
                if (image->tileMode != 14 || image->pitch != 2048 ||
                    !hle::ReadableRange(image->baseAddress, backingBytes) ||
                    !std::ranges::all_of(std::span(reinterpret_cast<const uint8_t*>(image->baseAddress),
                                                   backingBytes), [](uint8_t value) { return value == 0; })) return false;
                auto* bytes = reinterpret_cast<uint8_t*>(pixels.data());
                for (uint32_t layer = 0; layer < image->depth; ++layer) {
                    const auto target = TitleLayerPage(static_cast<uint32_t>(page), layer);
                    if (renderer_.HasChainTarget(target) &&
                        !renderer_.ChainReadback(target, bytes + layer * layerBytes, layerBytes,
                                                 image->width, image->height, true)) return false;
                }
            } else {
                if (!r8 || image->pitch != 2048) return false;
                auto dest = std::span(reinterpret_cast<uint8_t*>(pixels.data()), pixelCount);
                if (page == 0xebb000 && image->tileMode == 0) {
                    const auto bytes = size_t{image->pitch} * image->height;
                    if (!hle::ReadableRange(image->baseAddress, bytes) ||
                        !CopyLinearSceneRows(dest, {reinterpret_cast<const uint8_t*>(image->baseAddress), bytes},
                                             image->width, image->height, image->pitch)) return false;
                } else if (image->tileMode == 14) {
                    const auto bytes = size_t{image->pitch} * 1088 * image->depth;
                    if (!hle::ReadableRange(image->baseAddress, bytes) ||
                        !std::ranges::all_of(std::span(reinterpret_cast<const uint8_t*>(image->baseAddress), bytes),
                                             [](uint8_t byte) { return byte == 0; })) return false;
                } else {
                    return false;
                }
            }
            FL_LOG("[title-lighting-image] page=%llx format=%d pixels=%zu",
                   static_cast<unsigned long long>(page), static_cast<int>(format), pixelCount);
            found = images_.emplace(key, Surface{std::move(pixels)}).first;
        }
        const auto index = (size_t{coord.layer} * image->height + coord.y) * image->width + coord.x;
        const auto f = [](float value) { return std::bit_cast<uint32_t>(value); };
        std::array<uint32_t, 4> rgba{0, 0, 0, f(1.f)};
        const auto& pixels = found->second.pixels;
        if (r8) {
            const auto byte = (pixels[index / 4] >> (index % 4 * 8)) & 255;
            rgba[0] = format == VK_FORMAT_R8_UINT ? byte : f(float(byte) / 255.f);
        } else if (format == VK_FORMAT_R32_SFLOAT) {
            rgba[0] = pixels[index];
        } else if (format == VK_FORMAT_B8G8R8A8_UNORM) {
            const auto packed = pixels[index];
            for (unsigned i = 0; i < 4; ++i) rgba[i] = f(float((packed >> (i * 8)) & 255) / 255.f);
        } else {
            for (unsigned i = 0; i < 4; ++i) {
                const auto raw = (pixels[index * 2 + i / 2] >> (i % 2 * 16)) & 65535;
                rgba[i] = format == VK_FORMAT_R16G16B16A16_SFLOAT ? shaders::ExpandFloat16(raw) : f(float(raw) / 65535.f);
            }
        }
        for (unsigned c = 0; c < 4; ++c) {
            const auto select = image->destinationSelect[c];
            out[c] = select >= 4 ? rgba[select - 4] : select == 1 ?
                     (format == VK_FORMAT_R8_UINT ? 1u : f(1.f)) : 0;
        }
        return true;
    }

    bool WriteImageTexel(std::span<const uint32_t, 8> words, uint32_t x, uint32_t y,
                         uint32_t mask, std::span<const uint32_t, 4> data) override {
        const auto image = DecodeGnmImageDescriptor(words);
        if (!image || image->type != 9 || image->width != 1920 || image->height != 1080 || image->baseLevel != 0 ||
            ProduceVkFormat(image->dataFormat, image->numberFormat) != VK_FORMAT_R16G16B16A16_SFLOAT) return false;
        if (x >= image->width || y >= image->height) return true;
        const auto page = image->baseAddress >> 8;
        if (page != 0x17c9d00 && page != 0x17d9c00) return false;
        auto [entry, added] = images_.try_emplace(std::pair{image->baseAddress, VK_FORMAT_R16G16B16A16_SFLOAT});
        auto& surface = entry->second;
        if (added) {
            surface.pixels.resize(size_t{image->width} * image->height * 2);
            if (page == 0x17c9d00 && renderer_.HasChainTarget(page) &&
                !renderer_.ChainReadback(page, surface.pixels.data(), surface.pixels.size() * sizeof(uint32_t),
                                         image->width, image->height, true)) return false;
        }
        const auto index = (size_t{y} * image->width + x) * 2;
        const auto beforeRg = surface.pixels[index] & 0x7fff7fffu;
        const auto beforeB = surface.pixels[index + 1] & 0x7fffu;
        for (unsigned component = 0; component < data.size(); ++component) {
            if ((mask & (1u << component)) == 0) continue;
            const auto shift = 16 * (component % 2);
            auto& packed = surface.pixels[index + component / 2];
            packed = (packed & ~(0xffffu << shift)) | (uint32_t{shaders::RoundFloat16(data[component])} << shift);
        }
        ++surface.stores;
        const auto afterRg = surface.pixels[index] & 0x7fff7fffu;
        const auto afterB = surface.pixels[index + 1] & 0x7fffu;
        surface.colorStores += (afterRg | afterB) != 0;
        surface.changedColor += beforeRg != afterRg || beforeB != afterB;
        return true;
    }

    bool SampleImageTexel(std::span<const uint32_t, 8> words, std::span<const uint32_t, 4> sampler,
                          shaders::ImageSampleCoord coord, std::span<uint32_t, 4> out) override {
        const auto image = DecodeGnmImageDescriptor(words);
        if (!image || image->baseLevel != 0 || image->lastLevel != 0 || (sampler[0] & 0x3fu) != 0x12 ||
            !std::isfinite(coord.u) || !std::isfinite(coord.v) || !std::isfinite(coord.layer)) return false;
        const bool cube = image->type == 11;
        const auto filter = (sampler[2] >> 20) & 3;
        if (filter > 1) return false;
        auto it = sampled_.find(image->baseAddress);
        if (it == sampled_.end()) {
            auto decoded = ReadLightingSample(*image, words);
            if (decoded.empty()) {
                FL_LOG("[title-lighting-image] sample unavailable page=%llx type=%u tile=%u extent=%ux%u fmt=%u/%u",
                       static_cast<unsigned long long>(image->baseAddress >> 8), image->type, image->tileMode,
                       image->width, image->height, image->dataFormat, image->numberFormat);
                return false;
            }
            it = sampled_.emplace(image->baseAddress, std::move(decoded)).first;
        }
        if (cube && (coord.layer < 0 || coord.layer >= 6)) return false;
        const size_t layer = cube ? static_cast<size_t>(coord.layer) : 0;
        const auto axis = [&](float coordinate, uint32_t size) {
            return std::clamp(coordinate - (cube ? 1.f : 0.f), 0.f, 1.f) * size - (filter ? .5f : 0.f);
        };
        const float x = axis(coord.u, image->width), y = axis(coord.v, image->height);
        const int column = static_cast<int>(std::floor(x)), row = static_cast<int>(std::floor(y));
        const float tx = x - column, ty = y - row;
        const auto texel = [&](int u, int v) -> const std::array<float, 4>& {
            u = std::clamp(u, 0, static_cast<int>(image->width) - 1);
            v = std::clamp(v, 0, static_cast<int>(image->height) - 1);
            return it->second[(layer * image->height + v) * image->width + u];
        };
        const auto& a = texel(column, row);
        const auto& b = texel(column + 1, row);
        const auto& c = texel(column, row + 1);
        const auto& d = texel(column + 1, row + 1);
        for (unsigned channel = 0; channel < out.size(); ++channel) {
            const unsigned select = image->destinationSelect[channel];
            float value = select == 1 ? 1.f : 0.f;
            if (select >= 4) {
                const unsigned i = select - 4;
                value = filter ? std::lerp(std::lerp(a[i], b[i], tx), std::lerp(c[i], d[i], tx), ty) : a[i];
            }
            out[channel] = std::bit_cast<uint32_t>(value);
        }
        return true;
    }

    void TraceStores(const char* capture) const {
        for (const auto& [key, surface] : images_) {
            if (capture && (key.first == (0x17c9d00ull << 8) || key.first == (0x1799f00ull << 8) ||
                            key.first == (0x17a1f00ull << 8) || key.first == (0xebd700ull << 8) ||
                            key.first == (0xeb2000ull << 8))) {
                constexpr uint64_t hdrAddress = 0x17c9d00ull << 8;
                const auto name = key.first == hdrAddress ? "lighting_17c9d00.rgba16f" :
                    "lighting_input_" + std::to_string(key.first >> 8) + ".raw";
                std::ofstream file(std::filesystem::path(capture) / name, std::ios::binary);
                file.write(reinterpret_cast<const char*>(surface.pixels.data()),
                           surface.pixels.size() * sizeof(uint32_t));
            }
            if (!surface.stores) {
                // E30 diagnostic: content stats for read-only inputs (the
                // shadow mask and depth drive the lit output; a zero mask
                // means the CS emits ambient-only = the dim ledge).
                size_t nonzero = 0;
                double maxValue = 0;
                for (size_t i = 0; i < surface.pixels.size(); ++i) {
                    const uint32_t word = surface.pixels[i];
                    if (!word) continue;
                    for (unsigned lane = 0; lane < 32; lane += 16) {
                        const uint32_t half = (word >> lane) & 0xffffu;
                        if (!half) continue;
                        ++nonzero;
                        const float value = shaders::ExpandFloat16(half);
                        if (std::isfinite(value)) maxValue = (std::max)(maxValue, double(std::fabs(value)));
                    }
                }
                if (nonzero) {
                    FL_LOG("[title-lighting-image] read page=%llx pixels=%zu nonzero-halves=%zu max=%.4f",
                           static_cast<unsigned long long>(key.first >> 8), surface.pixels.size(), nonzero, maxValue);
                }
                continue;
            }
            size_t rgb = 0;
            for (size_t i = 0; i < surface.pixels.size(); i += 2) {
                const auto rg = surface.pixels[i] & 0x7fff7fffu;
                const auto b = surface.pixels[i + 1] & 0x7fffu;
                rgb += (rg | b) != 0;
            }
            FL_LOG("[title-lighting-image] staged page=%llx stores=%zu color-stores=%zu changed-color=%zu rgb=%zu",
                   static_cast<unsigned long long>(key.first >> 8), surface.stores,
                   surface.colorStores, surface.changedColor, rgb);
        }
    }

    bool Publish() {
        constexpr uint64_t hdrPage = 0x17c9d00;
        constexpr uint64_t hdrScratch = 0x2017c9d00ull;
        constexpr uint64_t alternateGuest = 0x17d9c00;
        constexpr uint64_t alternateHost = 0x3017d9c00ull;
        constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
        const auto upload = [&](uint64_t page, const Surface& surface) {
            const bool uploaded = renderer_.ChainUploadTarget(
                page, 1920, 1080, surface.pixels.data(), surface.pixels.size() * sizeof(uint32_t), format);
            if (!uploaded) FL_LOG("[title-lighting-image] upload failed page=%llx",
                                  static_cast<unsigned long long>(page));
            return uploaded;
        };
        const auto main = images_.find({hdrPage << 8, format});
        const auto alternate = images_.find({alternateGuest << 8, format});
        const bool haveMain = main != images_.end() && main->second.stores != 0;
        if (haveMain && !upload(hdrScratch, main->second)) return false;
        if (alternate != images_.end() && alternate->second.stores && !upload(alternateHost, alternate->second))
            return false;
        if (!guest_.Commit(writes_)) {
            FL_LOG("[title-lighting-image] guest write rejected address=%llx",
                   static_cast<unsigned long long>(guest_.rejectedAddress));
            return false;
        }
        if (haveMain && !renderer_.PublishSceneTargets(std::span(&hdrPage, 1), std::span(&hdrScratch, 1))) {
            FL_LOG("[title-lighting-image] main page swap failed");
            return false;
        }
        return haveMain;
    }

private:
    static std::vector<std::array<float, 4>> ReadLightingSample(const GnmImageDescriptor& image,
                                                                std::span<const uint32_t, 8> words) {
        const bool halfCube = image.type == 11 && image.tileMode == 8 && image.depth == 1 &&
            image.dataFormat == 12 && image.numberFormat == 7 && image.width == 8 && image.height == 8;
        const bool byteCube = image.type == 11 && image.tileMode == 8 && image.depth == 1 &&
            image.dataFormat == 10 && image.numberFormat == 0 && image.width == 1 && image.height == 1;
        const bool lookup = image.type == 9 && image.tileMode == 13 && image.depth == 1 &&
            image.dataFormat == 5 && image.numberFormat == 0 && image.width == 32 && image.height == 32;
        if ((!halfCube && !byteCube && !lookup) || (words[5] & 0x1fffu) != 0) return {};
        const unsigned layers = lookup ? 1 : 6;
        const unsigned pixelBytes = halfCube ? 8 : 4;
        // Linear-aligned faces require at least 64 pixels per slice. The
        // 8x8 half-float face uses pitch 8, and the 1x1 byte face uses pitch 64.
        const unsigned pitch = lookup ? 32 : halfCube ? 8 : 64;
        if (image.pitch > pitch) return {};
        const size_t bytes = size_t{layers} * pitch * image.height * pixelBytes;
        if (!hle::ReadableRange(image.baseAddress, bytes)) return {};
        const auto* source = reinterpret_cast<const uint8_t*>(image.baseAddress);
        std::vector<std::array<float, 4>> result(size_t{layers} * image.width * image.height);
        for (unsigned layer = 0; layer < layers; ++layer) {
            for (unsigned y = 0; y < image.height; ++y) {
                for (unsigned x = 0; x < image.width; ++x) {
                    const unsigned micro = (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) |
                        ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
                    const size_t offset = (lookup ? size_t{y / 8 * 4 + x / 8} * 64 + micro :
                        (size_t{layer} * image.height + y) * pitch + x) * pixelBytes;
                    auto& pixel = result[(layer * image.height + y) * image.width + x];
                    pixel[3] = 1.f;
                    for (unsigned c = 0; c < (lookup ? 2u : 4u); ++c) {
                        if (byteCube) {
                            pixel[c] = float(source[offset + c]) / 255.f;
                        } else {
                            uint16_t raw;
                            std::memcpy(&raw, source + offset + c * 2, sizeof raw);
                            pixel[c] = halfCube ? std::bit_cast<float>(shaders::ExpandFloat16(raw)) : float(raw) / 65535.f;
                        }
                    }
                }
            }
        }
        FL_LOG("[title-lighting-image] sampled page=%llx layers=%u extent=%ux%u",
               static_cast<unsigned long long>(image.baseAddress >> 8), layers, image.width, image.height);
        return result;
    }

    VulkanDrawRenderer& renderer_;
    GuestComputeMemory guest_;
    struct Surface {
        std::vector<uint32_t> pixels;
        size_t stores = 0;
        size_t colorStores = 0;
        size_t changedColor = 0;
    };
    std::map<std::pair<uint64_t, VkFormat>, Surface> images_;
    std::map<uint64_t, std::vector<std::array<float, 4>>> sampled_;
    std::vector<shaders::ComputeWrite> writes_;
};


}  // namespace

bool RunTitleLightingProgram(const ComputeDispatchPlan& plan, VulkanDrawRenderer& renderer) {
    static const bool probe = std::getenv("FL_DIAG_TITLE_LIGHTING_IMAGES") != nullptr;
    if (!probe) return false;
    static bool attempted = false;
    if (attempted || !renderer.HasChainTarget(0xeb2000)) return false;
    static const char* const capture = std::getenv("FL_G12_TITLE_LIGHTING_CAPTURE");
    if (capture) {
        std::error_code error;
        if (!std::filesystem::exists(std::filesystem::path(capture) / "arm", error)) return false;
    }
    attempted = true;
    if (capture && std::getenv("FL_DIAG_TITLE_BACKDROP_MESH")) {
        std::vector<uint32_t> pixels(1920 * 1080);
        const auto bytes = pixels.size() * sizeof(pixels.front());
        if (renderer.ChainReadback(0x17b1e00, pixels.data(), bytes, 1920, 1080)) {
            const auto path = std::filesystem::path(capture) / "lighting_gbuffer_c3.bgra";
            std::ofstream file(path, std::ios::binary);
            file.write(reinterpret_cast<const char*>(pixels.data()), bytes);
        }
    }
    TitleLightingMemory memory(renderer);
    const auto result = shaders::ExecuteGcnCompute(GuestShader(plan.programAddress), plan, memory);
    FL_LOG("[title-lighting-image] result=%s d=%u op=%u raw=%016llx writes=%zu",
           result.failure ? result.failure : "ok", result.dword, result.instruction.opcode,
           static_cast<unsigned long long>(result.instruction.hex), result.writes);
    memory.TraceStores(capture);
    if (result.failure) return false;
    const bool published = memory.Publish();
    FL_LOG("[title-lighting-image] HDR published=%d", published);
    return published;
}

}  // namespace fl::gpu
