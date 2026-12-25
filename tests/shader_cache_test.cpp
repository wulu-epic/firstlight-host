// G4 slice 8: the shader cache tests. Zero game data - the movie
// fixtures are the same synthetic dword streams the gcn_spirv tests
// pin, so every assertion runs offline and deterministically.

#include "shaders/shader_cache.h"

#include <cstring>

#include <cstdio>

#include <windows.h>

#include "shaders/gcn_spirv.h"
#include "shaders/spirv_writer.h"
#include "test_harness.h"

namespace {
// The synthetic movie-PS fixture (mirrors tests in gcn_spirv_test):
// interp, sample, gamma log/mul/exp, madak, cndmask, pack, EXP MRT0.
const uint32_t kPsCode[] = {
    0xC8080000u, 0xC8090001u, 0xC80C0100u, 0xC80D0101u,
    0xF0800701u, 0x00000100u,
    0xD34E0100u, 0x00000100u,
    0x7E004B00u,
    0x42000103u, 0x3ED55555u,
    0xF8001C0Fu, 0x00000100u,
    0xBF810000u,
};
// The synthetic movie-VS fixture: tbuffer fetches, v_sad_u32, POS +
// param exports.
const uint32_t kVsCode[] = {
    0xBEEB03FFu, 0x0000000Bu, 0xBEFC03FFu, 0xEAC4ED47u,
    0xBF960000u, 0xEBF32000u, 0x80000100u, 0xD2BA0000u,
    0x04010084u, 0xEBF12000u, 0x80000500u, 0x7E000280u,
    0xBF8C0F71u, 0xF80008CFu, 0x04030201u, 0xBF8C0F70u,
    0xF800020Fu, 0x00000605u, 0xBF810000u,
};

uint32_t DecodeAll(const uint32_t* code, uint32_t dwords,
                   fl::shaders::GcnInst* out) {
    uint32_t n = 0;
    uint32_t d = 0;
    while (d < dwords) {
        const fl::shaders::GcnInst inst =
            fl::shaders::DecodeInstruction(code + d, dwords - d);
        if (inst.encoding == fl::shaders::InstEncoding::SOPP &&
            inst.opcode == 1) {
            break;
        }
        out[n++] = inst;
        d += inst.lengthDwords;
    }
    return n;
}

}  // namespace

TEST(shader_hash_is_stable_and_value_sensitive) {
    const uint32_t a[] = {1, 2, 3};
    const uint32_t b[] = {1, 2, 3};
    const uint32_t c[] = {1, 3, 3};
    CHECK_EQ(fl::shaders::ShaderHash(a, 3),
             fl::shaders::ShaderHash(b, 3));
    CHECK(fl::shaders::ShaderHash(a, 3) !=
          fl::shaders::ShaderHash(c, 3));
    // A length change also changes the hash (the trailing word is a
    // real input, not a boundary).
    CHECK(fl::shaders::ShaderHash(a, 3) !=
          fl::shaders::ShaderHash(a, 2));
}

TEST(layout_hash_separates_resource_shapes) {
    // The VS fixture: it carries the MTBUF pair whose dfmt feeds
    // the texel-buffer descriptor wiring.
    fl::shaders::GcnInst isa[16];
    const uint32_t n = DecodeAll(kVsCode, sizeof(kVsCode) / 4, isa);
    const uint64_t h1 = fl::shaders::LayoutHash(isa, n);

    // A dfmt change is a layout change (the texel format feeds the
    // descriptor wiring).
    fl::shaders::GcnInst mod[16];
    std::memcpy(mod, isa, sizeof(mod));
    for (uint32_t i = 0; i < n; ++i) {
        if (mod[i].encoding == fl::shaders::InstEncoding::MTBUF) {
            mod[i].mtbufDfmt ^= 1u;
        }
    }
    CHECK(fl::shaders::LayoutHash(mod, n) != h1);

    // A value-only change (the same shape, a different literal) is
    // NOT a layout change: same encoding/opcodes/fields.
    fl::shaders::GcnInst lit[16];
    std::memcpy(lit, isa, sizeof(lit));
    for (uint32_t i = 0; i < n; ++i) {
        if (lit[i].hasLiteral) {
            lit[i].literalDword += 1u;
        }
    }
    for (uint32_t i = 0; i < n; ++i) {
        if (fl::shaders::LayoutHash(lit + i, 1) !=
            fl::shaders::LayoutHash(isa + i, 1)) {
            std::printf(
                "inst %u: enc=%u op=%u expT=%u expEn=%u src0=%u/%u "
                "src1=%u/%u src2=%u/%u src3=%u/%u dst0=%u/%u dst1=%u/%u"
                " vattr=%u dfmt=%u nfmt=%u VS "
                "enc=%u op=%u expT=%u expEn=%u src0=%u/%u src1=%u/%u "
                "src2=%u/%u src3=%u/%u dst0=%u/%u dst1=%u/%u vattr=%u "
                "dfmt=%u nfmt=%u\n",
                i, static_cast<uint32_t>(lit[i].encoding), lit[i].opcode,
                lit[i].expTarget, lit[i].expEn, lit[i].src[0].field,
                lit[i].src[0].code, lit[i].src[1].field,
                lit[i].src[1].code, lit[i].src[2].field,
                lit[i].src[2].code, lit[i].src[3].field,
                lit[i].src[3].code, lit[i].dst[0].field,
                lit[i].dst[0].code, lit[i].dst[1].field,
                lit[i].dst[1].code, lit[i].vintrpAttr, lit[i].mtbufDfmt,
                lit[i].mtbufNfmt,
                static_cast<uint32_t>(isa[i].encoding), isa[i].opcode,
                isa[i].expTarget, isa[i].expEn, isa[i].src[0].field,
                isa[i].src[0].code, isa[i].src[1].field,
                isa[i].src[1].code, isa[i].src[2].field,
                isa[i].src[2].code, isa[i].src[3].field,
                isa[i].src[3].code, isa[i].dst[0].field,
                isa[i].dst[0].code, isa[i].dst[1].field,
                isa[i].dst[1].code, isa[i].vintrpAttr, isa[i].mtbufDfmt,
                isa[i].mtbufNfmt);
        }
    }
    CHECK_EQ(h1, fl::shaders::LayoutHash(lit, n));
}

TEST(shader_cache_roundtrip_and_counters) {
    fl::shaders::ShaderCache cache(8);
    fl::shaders::ShaderKey key{1, 2};
    std::vector<uint32_t> module = {0x07230203u, 42u};
    CHECK(!cache.Lookup(key, &module));
    CHECK_EQ(static_cast<uint64_t>(0), cache.Hits());
    CHECK_EQ(static_cast<uint64_t>(1), cache.Misses());
    cache.Insert(key, {7, 7, 7});
    std::vector<uint32_t> got;
    CHECK(cache.Lookup(key, &got));
    CHECK_EQ(static_cast<size_t>(3), got.size());
    CHECK_EQ(static_cast<uint32_t>(7), got[0]);
    CHECK_EQ(static_cast<uint64_t>(1), cache.Hits());
    // A different program hash or a different layout both miss.
    const fl::shaders::ShaderKey other1{9, 2};
    const fl::shaders::ShaderKey other2{1, 9};
    CHECK(!cache.Lookup(other1, &got));
    CHECK(!cache.Lookup(other2, &got));
    CHECK_EQ(static_cast<uint64_t>(3), cache.Misses());
}

TEST(shader_cache_fifo_eviction_at_capacity) {
    fl::shaders::ShaderCache cache(2);
    const fl::shaders::ShaderKey k1{1, 1};
    const fl::shaders::ShaderKey k2{2, 1};
    const fl::shaders::ShaderKey k3{3, 1};
    std::vector<uint32_t> out;
    cache.Insert(k1, {1});
    cache.Insert(k2, {2});
    CHECK(cache.Lookup(k1, &out));
    cache.Insert(k3, {3});  // evicts k1 (FIFO: the front leaves,
    // hits do not refresh - the documented policy)
    CHECK_EQ(static_cast<size_t>(2), cache.Size());
    CHECK(!cache.Lookup(k1, &out));
    CHECK(cache.Lookup(k2, &out));
    CHECK(cache.Lookup(k3, &out));
}

TEST(translate_cached_hits_after_first_translate) {
    fl::shaders::GcnInst isa[16];
    const uint32_t n = DecodeAll(kPsCode, sizeof(kPsCode) / 4, isa);
    fl::shaders::ShaderCache cache;
    std::vector<uint32_t> a, b;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &a, &cache));
    CHECK_EQ(static_cast<uint64_t>(0), cache.Hits());
    CHECK(fl::shaders::TranslateCached(isa, n, true, &b, &cache));
    CHECK_EQ(static_cast<uint64_t>(1), cache.Hits());
    CHECK(a == b);
    CHECK(!a.empty());
    // The VS path caches independently (the stage changes the key).
    const uint32_t vn = DecodeAll(kVsCode, sizeof(kVsCode) / 4, isa);
    std::vector<uint32_t> c;
    CHECK(fl::shaders::TranslateCached(isa, vn, false, &c, &cache));
    std::vector<uint32_t> d;
    CHECK(fl::shaders::TranslateCached(isa, vn, false, &d, &cache));
    CHECK(c == d);
    CHECK(!c.empty());
    CHECK_EQ(static_cast<uint64_t>(2), cache.Hits());
    CHECK_EQ(static_cast<uint64_t>(2), cache.Misses());
}

TEST(translate_cached_separates_raw_buffer_bounds_and_flat_inputs) {
    const uint32_t code[] = {0xc8080000, 0xe0302000, 0x80000100, 0xbf810000};
    fl::shaders::GcnInst isa[4];
    const auto n = DecodeAll(code, 4, isa);
    fl::shaders::ShaderCache cache;
    fl::shaders::GcnSpirvIntr iface{};
    iface.rawBuffer = {10, 4, 2, 1};
    std::vector<uint32_t> initial, larger, flat;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &initial, &cache, nullptr, &iface));
    ++iface.rawBuffer.records;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &larger, &cache, nullptr, &iface));
    CHECK(initial != larger);
    iface.flatInputMask = 1;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &flat, &cache, nullptr, &iface));
    CHECK(larger != flat);
}

TEST(translate_cached_rejects_outside_the_subset) {
    fl::shaders::GcnInst isa[16];
    // v_sad_u32 with a non-const-zero src1 = the honest-rejection
    // fixture from the gcn_spirv tests.
    const uint32_t sad[] = {0x04020284u, 0x04020305u, 0xBF810000u};
    const uint32_t n = DecodeAll(sad, 3, isa);
    fl::shaders::ShaderCache cache;
    std::vector<uint32_t> out;
    CHECK(!fl::shaders::TranslateCached(isa, n, false, &out, &cache));
    // A rejected translate leaves no cache entry (the retry
    // replays the miss, not a hit).
    std::vector<uint32_t> out2;
    CHECK(!fl::shaders::TranslateCached(isa, n, false, &out2, &cache));
    CHECK_EQ(static_cast<uint64_t>(2), cache.Misses());
    CHECK_EQ(static_cast<uint64_t>(0), cache.Hits());
}

// E87: the FL_G5_DUMPDIR diagnostic (env-gated, silent when unset).
// The dump name = the same program hash TranslateCached computed, so
// the test locates the file by directory scan.
static bool FindDumpedSpv(const char* dir, const char* prefix,
                          char* outPath, size_t cap) {
    char wild[MAX_PATH];
    snprintf(wild, sizeof wild, "%s\\%s*.spv", dir, prefix);
    WIN32_FIND_DATAA fd = {};
    HANDLE h = FindFirstFileA(wild, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    snprintf(outPath, cap, "%s\\%s", dir, fd.cFileName);
    FindClose(h);
    return true;
}

TEST(translate_cached_env_dump_writes_module_on_first_translate) {
    char original[512] = {};
    const bool had = GetEnvironmentVariableA("FL_G5_DUMPDIR", original,
                                             sizeof original) > 0;
    char tmpDir[MAX_PATH];
    GetTempPathA(MAX_PATH, tmpDir);
    char dir[MAX_PATH];
    snprintf(dir, sizeof dir, "%sfl_g5_dump_test", tmpDir);
    CreateDirectoryA(dir, nullptr);
    {
        // Leftovers from an earlier run would fake the match: clear
        // any previous dump of this translate first.
        char old_[MAX_PATH];
        while (FindDumpedSpv(dir, "ps_", old_, sizeof old_)) {
            DeleteFileA(old_);
        }
    }

    fl::shaders::GcnInst isa[16];
    const uint32_t n = DecodeAll(kPsCode, sizeof kPsCode / 4, isa);
    fl::shaders::ShaderCache cache;
    SetEnvironmentVariableA("FL_G5_DUMPDIR", dir);
    std::vector<uint32_t> out;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &out, &cache));

    // A second translate of the same stream = a cache hit: silent
    // (no NEW file; the one file maps the hash).
    std::vector<uint32_t> out2;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &out2, &cache));
    char dumped[MAX_PATH];
    CHECK(FindDumpedSpv(dir, "ps_", dumped, sizeof dumped));
    if (FindDumpedSpv(dir, "ps_", dumped, sizeof dumped)) {
        HANDLE h = CreateFileA(dumped, GENERIC_READ, FILE_SHARE_READ,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(h != INVALID_HANDLE_VALUE);
        if (h != INVALID_HANDLE_VALUE) {
            CHECK_EQ(static_cast<uint64_t>(out.size() * 4),
                     static_cast<uint64_t>(GetFileSize(h, nullptr)));
            CloseHandle(h);
        }
    }
    // The env restored exactly as found (set or unset).
    if (had) {
        SetEnvironmentVariableA("FL_G5_DUMPDIR", original);
    } else {
        SetEnvironmentVariableA("FL_G5_DUMPDIR", nullptr);
    }
}


// INVESTIGATION 9 (E116): the caller's translation interface must reach
// the emitted module. TranslateCached used to hardcode the DEFAULT
// interfaces, so the renderer's texBufBinding=2 contract
// (vulkan_draw_pipe.cpp / vulkan_draw_canary.cpp) never landed: the VS
// texel-buffer variable was decorated Binding 0 - the PS image's own
// slot (the Khronos validation layer named VUID-07752 x1137 +
// VUID-07988 on every live draw).

namespace {
// The distinct Binding(33)-decorate literals in a module.
std::vector<uint32_t> BindingLiterals(const std::vector<uint32_t>& m) {
    std::vector<uint32_t> out;
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        if ((m[i] & 0xFFFFu) == 71u && m[i + 2] == 33u) {
            out.push_back(m[i + 3]);
        }
        i += wc;
    }
    return out;
}

bool Contains(const std::vector<uint32_t>& v, uint32_t x) {
    for (uint32_t y : v) {
        if (y == x) return true;
    }
    return false;
}
}  // namespace

TEST(translate_cached_honors_caller_iface) {
    fl::shaders::GcnInst isa[16];
    const uint32_t n = DecodeAll(kVsCode, sizeof kVsCode / 4, isa);
    fl::shaders::ShaderCache cache;
    // The renderer's contract: the VS texel buffer rides binding 2.
    fl::shaders::VsSpirvIntr iface{};
    iface.texBufBinding = 2;
    std::vector<uint32_t> b2, def;
    CHECK(fl::shaders::TranslateCached(isa, n, false, &b2, &cache, &iface));
    CHECK(fl::shaders::TranslateCached(isa, n, false, &def, &cache));
    CHECK(!b2.empty() && !def.empty());
    const std::vector<uint32_t> b2B = BindingLiterals(b2);
    const std::vector<uint32_t> defB = BindingLiterals(def);
    CHECK(Contains(b2B, 2u) && !Contains(b2B, 0u));
    CHECK(Contains(defB, 0u) && !Contains(defB, 2u));
    // The two interface shapes are DIFFERENT cache entries (an iface
    // change is a layout change; a stale hit would silently re-emit a
    // wrong-binding module).
    CHECK(b2 != def);
    CHECK_EQ(static_cast<uint64_t>(0), cache.Hits());
}

TEST(translate_cached_iface_key_does_not_collide) {
    fl::shaders::GcnInst isa[16];
    const uint32_t n = DecodeAll(kVsCode, sizeof kVsCode / 4, isa);
    fl::shaders::ShaderCache cache;
    fl::shaders::VsSpirvIntr iface{};
    iface.texBufBinding = 2;
    std::vector<uint32_t> a, b;
    CHECK(fl::shaders::TranslateCached(isa, n, false, &a, &cache, &iface));
    CHECK(fl::shaders::TranslateCached(isa, n, false, &b, &cache, &iface));
    CHECK_EQ(static_cast<uint64_t>(1), cache.Hits());
    CHECK(a == b);
}


TEST(translate_cached_resolves_image_and_sampler_sgpr_groups) {
    // Two image_sample instructions: T# in s0 and s8, both use S# in s12.
    const uint32_t code[] = {0xf0800100u, 0x00600000u,
                             0xf0800100u, 0x00620100u};
    fl::shaders::GcnInst isa[2];
    const uint32_t n = DecodeAll(code, 4, isa);
    CHECK_EQ(n, 2u);
    using fl::shaders::PsResourceBinding;
    const PsResourceBinding images[] = {{0, 6}, {8, 9}};
    const PsResourceBinding otherImages[] = {{0, 6}, {8, 10}};
    const PsResourceBinding sampler[] = {{12, 7}};
    fl::shaders::GcnSpirvIntr iface{};
    iface.images = images;
    iface.samplers = sampler;
    fl::shaders::ShaderCache cache;
    std::vector<uint32_t> output, changed;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &output, &cache,
                                       nullptr, &iface));
    const auto bindings = BindingLiterals(output);
    CHECK_EQ(bindings.size(), 3u);
    CHECK(Contains(bindings, 6u) && Contains(bindings, 9u) &&
          Contains(bindings, 7u));
    iface.images = otherImages;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &changed, &cache,
                                       nullptr, &iface));
    CHECK(Contains(BindingLiterals(changed), 10u));
    CHECK_EQ(cache.Hits(), 0u);
    iface.images = std::span(images).first<1>();
    CHECK(!fl::shaders::TranslateCached(isa, n, true, &changed, &cache,
                                        nullptr, &iface));
}

TEST(translate_cached_distinguishes_image_descriptor_epochs) {
    using namespace fl::shaders;
    GcnInst isa[3]{};
    isa[0].encoding = InstEncoding::MIMG;
    isa[0].opcode = 1;
    isa[0].hex = 0x100;
    isa[0].src[0] = {OperandField::VectorGpr, 0};
    isa[0].src[2] = {OperandField::ScalarGpr, 0};
    isa[0].dst[0] = {OperandField::VectorGpr, 4};
    isa[1].encoding = InstEncoding::SMRD;
    isa[1].opcode = 0;
    isa[1].smrdImm = true;
    isa[1].smrdCount = 1;
    isa[1].src[0] = {OperandField::ScalarGpr, 12};
    isa[1].dst[0] = {OperandField::ScalarGpr, 0};
    isa[2] = isa[0];
    const PsResourceBinding images[] = {{0, 0, 0}, {0, 4, 1}};
    const PsResourceBinding missingEpoch[] = {{0, 0, 0}, {0, 4, 2}};
    const PsResourceBinding buffer[] = {{12, 3}};
    GcnSpirvIntr iface{};
    iface.images = images;
    iface.scalarBuffers = buffer;
    ShaderCache cache;
    std::vector<uint32_t> module;
    CHECK(TranslateCached(isa, 3, true, &module, &cache, nullptr, &iface));
    iface.images = missingEpoch;
    CHECK(!TranslateCached(isa, 3, true, &module, &cache, nullptr, &iface));
    CHECK_EQ(cache.Hits(), 0u);
    const PsResourceBinding uintImages[] = {{0, 0, 0}, {0, 4, 1, true}};
    iface.images = uintImages;
    CHECK(TranslateCached(isa, 3, true, &module, &cache, nullptr, &iface));
    CHECK_EQ(cache.Hits(), 0u);
}


TEST(translate_cached_accepts_long_straight_line_programs) {
    std::vector<uint32_t> words(96, 0xbf800000);  // s_nop
    words.insert(words.end(), {0x7e000280, 0xf800180f, 0, 0xbf810000});
    std::vector<fl::shaders::GcnInst> isa(words.size());
    const auto n = DecodeAll(words.data(), static_cast<uint32_t>(words.size()),
                             isa.data());
    CHECK(n > 64);
    std::vector<uint32_t> output;
    fl::shaders::ShaderCache cache;
    CHECK(fl::shaders::TranslateCached(isa.data(), n, true, &output, &cache));
    CHECK(!output.empty());
}

TEST(translate_cached_distinguishes_literal_color_exports) {
    const uint32_t words[] = {0x7e0002ff, 0x3c003c00, 0xf8001c0f, 0};
    fl::shaders::GcnInst isa[4];
    const auto n = DecodeAll(words, 4, isa);
    fl::shaders::ShaderCache cache;
    std::vector<uint32_t> first, second;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &first, &cache));
    isa[0].literalDword = 0x38003800;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &second, &cache));
    CHECK(first != second);
    CHECK_EQ(cache.Hits(), 0u);
}

TEST(translate_ps_loads_immediate_scalar_buffer_words) {
    const uint32_t words[] = {
        0xc2800120,              // s_buffer_load_dwordx4 s[0:3], s[0:3], 32
        0x7e020201, 0x7e000203, // move loaded SGPRs to VGPRs
        0x5e020200, 0x5e000002, // pack RG and BA
        0xf8001c0f, 1,          // export compressed MRT0
    };
    fl::shaders::GcnInst isa[7];
    const auto n = DecodeAll(words, 7, isa);
    const fl::shaders::PsResourceBinding buffers[] = {{0, 5}};
    fl::shaders::GcnSpirvIntr iface{};
    iface.scalarBuffers = buffers;
    std::vector<uint32_t> module;
    fl::shaders::ShaderCache cache;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &module, &cache,
                                       nullptr, &iface));
    CHECK(Contains(BindingLiterals(module), 5u));
    unsigned fetches = 0;
    for (size_t i = 5; i < module.size(); i += module[i] >> 16) {
        if ((module[i] & 0xffffu) == 95) ++fetches;
    }
    CHECK_EQ(fetches, 4u);
    CHECK(!fl::shaders::TranslatePsToSpirv(isa, n, {}, &module));
}

TEST(translate_ps_chain_iface_two_inline_images_and_scalar) {
    // The chain PS shape (16da94400): two image_samples with inline
    // T# descriptors at s0 and s4, a sampler at s2, and SMRD loads
    // based on s12. The iface sgpr fields are the byte offsets
    // (DeclarePsResources finds sgpr == code*4); scalarBuffers use
    // the raw sgpr code.
    const uint32_t code[] = {
        0xf0800100u, 0x00400000u,  // image_sample srsrc=0 ssamp=2
        0xf0800100u, 0x00440000u,  // image_sample srsrc=4 ssamp=2
        0xc2880d00u,               // s_buffer_load_dwordx4 s[16:19], s[12:15]
        0xc2800d00u,               // s_buffer_load_dwordx4 s[0:3], s[12:15]
    };
    fl::shaders::GcnInst isa[6];
    const uint32_t n = DecodeAll(code, 6, isa);
    CHECK_EQ(n, 4u);
    using fl::shaders::PsResourceBinding;
    const PsResourceBinding images[] = {{0, 0}, {16, 4}};
    const PsResourceBinding samplers[] = {{8, 1}};  // ssamp code 2
    const PsResourceBinding scalars[] = {{12, 3}};
    fl::shaders::GcnSpirvIntr iface{};
    iface.images = images;
    iface.samplers = samplers;
    iface.scalarBuffers = scalars;
    std::vector<uint32_t> module;
    fl::shaders::ShaderCache cache;
    CHECK(fl::shaders::TranslateCached(isa, n, true, &module, &cache,
                                       nullptr, &iface));
    const auto bindings = BindingLiterals(module);
    CHECK(Contains(bindings, 0u));
    CHECK(Contains(bindings, 4u));
    CHECK(Contains(bindings, 3u));
    // The single-image movie iface must reject the same stream (the
    // second sample's T# and the s12 SMRD base are undeclared there).
    fl::shaders::GcnSpirvIntr movie{};
    const PsResourceBinding oneImage[] = {{0, 0}};
    const PsResourceBinding oneSampler[] = {{8, 1}};
    movie.images = oneImage;
    movie.samplers = oneSampler;
    std::vector<uint32_t> rejected;
    CHECK(!fl::shaders::TranslateCached(isa, n, true, &rejected, &cache,
                                        nullptr, &movie));
}

// (revert with investigation 11) raw-word decode probe for the chain
// PS VOP2 semantics.
TEST(decode_probe_chain_vop2_words) {
    using fl::shaders::DecodeInstruction;
    using fl::shaders::GcnInst;
    const uint32_t w[] = {0x060406ffu, 0x3F079A10u, 0x40060501u,
                          0xBF504000u, 0x100408ffu, 0x3F950150u};
    GcnInst s[6];
    for (int i = 0; i < 6; ++i) s[i] = DecodeInstruction(w + i, 6 - i);
    for (int i = 0; i < 6; ++i) {
        std::printf("[dec-probe] [%d] enc=%u op=%u len=%u "
                    "src0=%x/%u src1=%x/%u lit=%u\n",
                    i, unsigned(s[i].encoding), s[i].opcode,
                    s[i].lengthDwords, s[i].src[0].code,
                    unsigned(s[i].src[0].field), s[i].src[1].code,
                    unsigned(s[i].src[1].field),
                    s[i].hasLiteral ? s[i].literalDword : 0u);
    }
}

TEST(translate_cached_distinguishes_scalar_load_sites) {
    using namespace fl::shaders;
    GcnInst insts[2]{};
    for (auto& inst : insts) {
        inst.encoding = InstEncoding::SMRD;
        inst.opcode = 0;
        inst.lengthDwords = 1;
        inst.smrdImm = true;
        inst.smrdCount = 1;
        inst.src[0] = {OperandField::ScalarGpr, 12};
        inst.dst[0] = {OperandField::ScalarGpr, 4};
    }
    const PsResourceBinding valid[] = {{12, 3, 0, false, 0}, {12, 4, 0, false, 1}};
    const PsResourceBinding missing[] = {{12, 3, 0, false, 0}, {12, 4, 0, false, 2}};
    GcnSpirvIntr iface{};
    iface.scalarBuffers = valid;
    ShaderCache cache;
    std::vector<uint32_t> module;
    CHECK(TranslateCached(insts, 2, true, &module, &cache, nullptr, &iface));
    iface.scalarBuffers = missing;
    CHECK(!TranslateCached(insts, 2, true, &module, &cache, nullptr, &iface));
    CHECK_EQ(cache.Hits(), 0u);
}
