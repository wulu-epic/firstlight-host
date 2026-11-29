// Tests for pfs/pfsc_reader.h — PFSC v2 chunk rules against synthetic
// containers (tests/pfs_synth.h). Zero game data.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "pkg/blob_source.h"
#include "inflate_vectors.h"
#include "pfs/pfsc_reader.h"
#include "pfs_synth.h"
#include "test_harness.h"

namespace {

using fl::pfs::PfscReader;
using fl::pkg::MemoryBlobSource;
using namespace fl::test;

// Container exercising all three chunk rules (docs/formats.md):
// stored raw / sparse zeros / 2-byte-prefix raw deflate. Note the rules are
// length-driven: a deflate chunk's payload must be < blockSize (the blk64
// stream is 66 B, so bs must exceed 68).
TEST(pfsc_reader_stored_zero_and_deflate_chunks) {
    const uint32_t bs = 256;
    std::vector<uint8_t> stored(bs);
    for (uint32_t i = 0; i < bs; ++i) stored[i] = static_cast<uint8_t>(i + 1);
    // Sparse chunk payload is larger than blockSize: reader must zero-fill.
    std::vector<uint8_t> sparse(bs + 8, 0xAA);
    std::vector<uint8_t> defl = {0x00, 0x00};  // 2-byte PFSC prefix
    defl.insert(defl.end(), kInflateIn_blk64, kInflateIn_blk64 + kInflateIn_blk64_len);
    CHECK(defl.size() < bs);

    const auto img = BuildPfsc(bs, 3 * bs, {stored, sparse, defl});
    auto src = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    auto pf = PfscReader::Open(src, &err);
    CHECK(pf != nullptr);
    CHECK_EQ(pf->Size(), 3ull * bs);

    std::vector<uint8_t> out(bs);
    CHECK(pf->ReadAt(0, out));
    for (uint32_t i = 0; i < bs; ++i) CHECK_EQ(out[i], static_cast<uint8_t>(i + 1));
    CHECK(pf->ReadAt(bs, out));
    for (uint8_t b : out) CHECK_EQ(b, 0u);
    // Deflate chunk is short (64 produced of 256): only its produced range
    // is readable; reads past it fail instead of inventing bytes.
    std::vector<uint8_t> tail(64);
    CHECK(pf->ReadAt(2 * bs, tail));
    for (uint32_t i = 0; i < 64; ++i) CHECK_EQ(tail[i], static_cast<uint8_t>(i + 1));
    std::vector<uint8_t> tooMuch(128);
    CHECK_FALSE(pf->ReadAt(2 * bs, tooMuch));
}

TEST(pfsc_reader_cross_chunk_read) {
    const uint32_t bs = 32;
    std::vector<uint8_t> a(bs, 0x11), b(bs, 0x22), c(bs, 0x33);
    const auto img = BuildPfsc(bs, 3 * bs, {a, b, c});
    auto src = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    auto pf = PfscReader::Open(src, &err);
    CHECK(pf != nullptr);
    std::vector<uint8_t> out(48);  // spans chunk 0 -> 1
    CHECK(pf->ReadAt(bs - 16, out));
    for (size_t i = 0; i < 16; ++i) CHECK_EQ(out[i], 0x11u);
    for (size_t i = 16; i < 48; ++i) CHECK_EQ(out[i], 0x22u);
}

TEST(pfsc_reader_partial_tail_read) {
    const uint32_t bs = 32;
    std::vector<uint8_t> a(bs, 0x44);
    const auto img = BuildPfsc(bs, bs, {a});
    auto src = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    auto pf = PfscReader::Open(src, &err);
    CHECK(pf != nullptr);
    std::vector<uint8_t> out(4);
    CHECK(pf->ReadAt(bs - 4, out));   // ends exactly at Size()
    CHECK_FALSE(pf->ReadAt(bs - 2, out));  // past Size()
    CHECK(pf->ReadAt(bs, {}));        // empty read at EOF is trivially ok
}

TEST(pfsc_reader_rejects_bad_magic) {
    const uint32_t bs = 32;
    auto img = BuildPfsc(bs, bs, {std::vector<uint8_t>(bs, 7)});
    img[1] ^= 0xFF;
    auto src = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    CHECK(PfscReader::Open(src, &err) == nullptr);
    CHECK_FALSE(err.empty());
}

TEST(pfsc_reader_rejects_table_out_of_file) {
    const uint32_t bs = 32;
    auto img = BuildPfsc(bs, 4 * bs, {std::vector<uint8_t>(bs, 7)});
    // Corrupt table offset past EOF.
    for (int i = 0; i < 8; ++i) img[0x18 + i] = 0xF0;
    auto src = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    CHECK(PfscReader::Open(src, &err) == nullptr);
}

TEST(pfsc_reader_rejects_chunk_offset_past_file) {
    const uint32_t bs = 32;
    auto img = BuildPfsc(bs, 2 * bs, {std::vector<uint8_t>(bs, 7),
                                      std::vector<uint8_t>(bs, 8)});
    // Second chunk range end -> beyond the container.
    const uint64_t tableOff = RdU64(img, 0x18);
    WrU64(&img, tableOff + 2 * 8, img.size() + 4096);
    auto src = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    auto pf = PfscReader::Open(src, &err);
    if (pf) {
        std::vector<uint8_t> out(bs);
        CHECK_FALSE(pf->ReadAt(bs, out));  // corrupt chunk fails on use
    }
}

TEST(pfsc_reader_rejects_inverted_chunk_range) {
    const uint32_t bs = 32;
    auto img = BuildPfsc(bs, 2 * bs, {std::vector<uint8_t>(bs, 7),
                                      std::vector<uint8_t>(bs, 8)});
    const uint64_t tableOff = RdU64(img, 0x18);
    WrU64(&img, tableOff + 1 * 8, RdU64(img, tableOff) - 8);  // map[1] < map[0]
    auto src = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    auto pf = PfscReader::Open(src, &err);
    if (pf) {
        std::vector<uint8_t> out(bs);
        CHECK_FALSE(pf->ReadAt(0, out));
    }
}

TEST(pfsc_reader_rejects_corrupt_deflate_chunk) {
    const uint32_t bs = 32;
    std::vector<uint8_t> bad = {0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    const auto img = BuildPfsc(bs, bs, {bad});
    auto src = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    auto pf = PfscReader::Open(src, &err);
    CHECK(pf != nullptr);  // container parses; chunk decode fails on use
    std::vector<uint8_t> out(bs);
    CHECK_FALSE(pf->ReadAt(0, out));
}

}  // namespace
