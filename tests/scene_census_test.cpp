// G12-528 TEMPORARY census harness (not a deliverable): maps the
// captured compositor PS/VS binaries at their guest addresses and runs
// the translator so its flow diagnostics enumerate the resource sites
// (images/samplers/scalars with sgpr groups and epochs). Prints the
// translated word count; the actual census lands on stderr as
// "flow: ..." rows. Remove once the compositor route ships.
#include "test_harness.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#include "../src/hle/libgnm_shblob.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

constexpr uint64_t kScenePs = 0x16dab0500ull;
constexpr uint64_t kSceneVs = 0x16da96f00ull;

std::vector<uint32_t> LoadCapture(const char* path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::vector<char> bytes(std::istreambuf_iterator<char>(in),
                            std::istreambuf_iterator<char>{});
    std::vector<uint32_t> words(bytes.size() / 4);
    std::memcpy(words.data(), bytes.data(), words.size() * 4);
    return words;
}

bool MapGuest(uint64_t addr, const std::vector<uint32_t>& words) {
#ifdef _WIN32
    const size_t bytes = words.size() * 4 + 8192;
    void* p = VirtualAlloc(reinterpret_cast<void*>(addr & ~0xFFFFull),
                           ((addr & 0xFFFF) + bytes + 0xFFFF) & ~0xFFFFull,
                           MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!p) return false;
    std::memcpy(reinterpret_cast<void*>(addr), words.data(),
                words.size() * 4);
    return true;
#else
    (void)addr;
    (void)words;
    return false;
#endif
}

}  // namespace

TEST(scene_census_compositor_translates) {
    const char* dir = std::getenv("FL_SCENE_CAPTURE_DIR");
    if (!dir || !*dir) {
        std::printf("  SKIP: FL_SCENE_CAPTURE_DIR not set\n");
        return;
    }
    std::string psPath = std::string(dir) + "/g12_484_sh_16dab0500.bin";
    std::string vsPath = std::string(dir) + "/g12_484_sh_16da96f00.bin";
    const auto ps = LoadCapture(psPath.c_str());
    const auto vs = LoadCapture(vsPath.c_str());
    CHECK(ps.size() > 600);
    CHECK(vs.size() > 16);
    CHECK_TRUE(MapGuest(kScenePs, ps));
    CHECK_TRUE(MapGuest(kSceneVs, vs));

    // Pass 3: the compositor VS - its scalar V# rides s0 (G12-484),
    // unlike the UI family's s4. Verify it translates with scalarSgpr=0.
    {
        std::vector<uint32_t> vsOut;
        fl::shaders::VsSpirvIntr vi{};
        vi.texBufBinding = 2;
        vi.param0Location = 0;
        vi.scalarSgpr = 0;
        vi.scalarBinding = 16;
        const bool vsOk = fl::hle::TranslateProgram(kSceneVs, false, &vsOut,
                                                    &vi, nullptr);
        std::printf("  census: vs translate ok=%d words=%zu\n",
                    vsOk ? 1 : 0, vsOut.size());
        // Census the VS's own SMRD sites (scalar bases + widths).
        if (!vsOk) {
            const auto* wv = reinterpret_cast<const uint32_t*>(kSceneVs);
            std::printf("  census: VS full stream:\n");
            for (uint32_t d = 0; d < 1024;) {
                const auto inst = fl::shaders::DecodeInstruction(wv + d, 1024 - d);
                if (inst.lengthDwords == 0) break;
                std::printf("  census: VS d=%u enc=%u op=%u", d,
                            static_cast<unsigned>(inst.encoding), inst.opcode);
                for (uint32_t s = 0; s < inst.srcCount && s < 5; ++s)
                    std::printf(" src%u=f%u:%u", s,
                                static_cast<unsigned>(inst.src[s].field),
                                inst.src[s].code);
                if (inst.dstCount)
                    std::printf(" dst=f%u:%u",
                                static_cast<unsigned>(inst.dst[0].field),
                                inst.dst[0].code);
                std::printf("\n");
                d += inst.lengthDwords;
            }
        }
    }

    // Pass 2: the full site census - replicate the translator's epoch
    // walk and print every MIMG site (image group, epoch, sampler) and
    // every SMRD site (base, imm, dst, count) with its code dword.
    {
        const auto* w = reinterpret_cast<const uint32_t*>(kScenePs);
        std::vector<fl::shaders::GcnInst> isa;
        for (uint32_t d = 0; d < 526;) {
            const auto inst = fl::shaders::DecodeInstruction(w + d, 526 - d);
            isa.push_back(inst);
            d += inst.lengthDwords;
        }
        constexpr uint32_t kGroups = 32;
        std::vector<uint32_t> instDwords(isa.size() + 1);
        uint32_t d = 0;
        for (size_t i = 0; i <= isa.size(); ++i) {
            instDwords[i] = d;
            if (i < isa.size()) d += isa[i].lengthDwords ? isa[i].lengthDwords : 1u;
        }
        bool imageSeen[kGroups] = {};
        uint32_t imageVersions[kGroups] = {};
        for (size_t i = 0; i < isa.size(); ++i) {
            const auto& inst = isa[i];
            uint32_t first = 0, written = 0;
            if (inst.encoding == fl::shaders::InstEncoding::SMRD) {
                first = inst.dst[0].code;
                written = inst.smrdCount;
            } else if ((inst.encoding == fl::shaders::InstEncoding::SOP1 ||
                        inst.encoding == fl::shaders::InstEncoding::SOP2 ||
                        inst.encoding == fl::shaders::InstEncoding::SOPK) &&
                       inst.dstCount &&
                       inst.dst[0].field == fl::shaders::OperandField::ScalarGpr) {
                first = inst.dst[0].code;
                written = inst.encoding == fl::shaders::InstEncoding::SOP1 && inst.opcode == 3 ? 1 : 2;
            } else if (inst.encoding == fl::shaders::InstEncoding::VOP3 && inst.opcode == 197) {
                first = inst.dst[0].code;
                written = 2;
            }
            if (written != 0) {
                for (uint32_t group = 0; group < kGroups; ++group) {
                    const uint64_t start = group * 4u;
                    if (imageSeen[group] && first < start + 8 && start < first + written)
                        ++imageVersions[group];
                }
            }
            if (inst.encoding == fl::shaders::InstEncoding::MIMG) {
                const uint32_t group = inst.src[2].code;
                imageSeen[group] = true;
                std::printf(
                    "  census: MIMG i=%zu dword=%u op=%u img_sgpr=%u epoch=%u smp_sgpr=%u\n",
                    i, instDwords[i], inst.opcode, group * 4u,
                    imageVersions[group], inst.src[3].code * 4u);
            } else if (inst.encoding == fl::shaders::InstEncoding::SMRD) {
                std::printf(
                    "  census: SMRD i=%zu dword=%u op=%u base=%u imm=%u dst=%u n=%u\n",
                    i, instDwords[i], inst.opcode, inst.src[0].code,
                    inst.smrdImm, inst.dst[0].code, inst.smrdCount);
            }
        }
    }

    // Pass 1: a minimal dummy interface - non-empty spans force the
    // slotted resource path, and every unmatched site then reports
    // itself on stderr ("flow: missing image binding ... image= epoch=").
    std::vector<uint32_t> out;
    fl::shaders::GcnSpirvIntr iface{};
    static const fl::shaders::PsResourceBinding kDummyImages[] = {{0, 0}};
    static const fl::shaders::PsResourceBinding kDummySamplers[] = {{8, 1}};
    static const fl::shaders::PsResourceBinding kDummyScalars[] = {{12, 8}};
    iface.images = kDummyImages;
    iface.samplers = kDummySamplers;
    iface.scalarBuffers = kDummyScalars;
    const bool ok = fl::hle::TranslateProgram(kScenePs, true, &out, nullptr,
                                              &iface);
    std::printf("  census: translate ok=%d words=%zu\n", ok ? 1 : 0,
                out.size());
    if (!ok) {
        // Replicate the decode walk to name the failing dword.
        const auto* w = reinterpret_cast<const uint32_t*>(kScenePs);
        int tailAt = -1;
        for (int q = 4; q + 1 < 2048; ++q)
            if (w[q] == 0x5362724fu && w[q + 1] == 0x07726468u) {
                tailAt = q;
                break;
            }
        std::printf("  census: tailAt=%d\n", tailAt);
        if (tailAt >= 0) {
            const uint32_t endpgmAt = fl::shaders::WalkInstructionsToEndpgm(
                w, static_cast<uint32_t>(tailAt), true);
            std::printf("  census: endpgmAt=%u\n", endpgmAt);
            for (uint32_t d = 0; d < endpgmAt;) {
                const auto inst = fl::shaders::DecodeInstruction(
                    w + d, endpgmAt - d);
                if (inst.lengthDwords > endpgmAt - d ||
                    inst.lengthDwords == 0) {
                    std::printf("  census: decode fail at dword %u (len=%u)\n",
                                d, inst.lengthDwords);
                    break;
                }
                d += inst.lengthDwords;
            }
        }
    }
    // Pass 1 is diagnostic (fprintf(stderr)); do not assert its result.
}
