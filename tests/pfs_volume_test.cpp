// Tests for pfs/pfs_volume.h — dinode table, file/dir reads, path lookup
// over synthetic images (tests/pfs_image_builder.h). Zero game data.
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "pkg/blob_source.h"
#include "pfs/pfsc_reader.h"
#include "pfs/pfs_volume.h"
#include "pfs_image_builder.h"
#include "pfs_synth.h"
#include "test_harness.h"

namespace {

using fl::pfs::Dirent;
using fl::pfs::PfscReader;
using fl::pfs::PfsVolume;
using fl::pkg::MemoryBlobSource;
using fl::test::PfsSynthNode;
using namespace fl::test;

// Synthetic tree: root(0) { flat_path_table(1), uroot(2) };
// uroot { hello.bin(3, 5000 B over 2 blocks), sub(4) }; sub { deep.txt(5) }.
std::vector<PfsSynthNode> Tree(std::vector<uint8_t>* hello) {
    hello->resize(5000);
    for (size_t i = 0; i < hello->size(); ++i)
        (*hello)[i] = static_cast<uint8_t>(i * 31 + 7);
    return {
        {0, 0, 3, "", {}, 0},
        {1, 0, 2, "flat_path_table", {'F', 'P', 'T'}, 0},
        {2, 0, 3, "uroot", {}, 0},
        {3, 2, 2, "hello.bin", *hello, 0},
        {4, 2, 3, "sub", {}, 0},
        {5, 4, 2, "deep.txt", {'d', 'e', 'e', 'p'}, 0x10},
    };
}

std::unique_ptr<PfsVolume> OpenVolume(const std::vector<uint8_t>& img,
                                      std::shared_ptr<MemoryBlobSource>* srcOut) {
    *srcOut = std::make_shared<MemoryBlobSource>(img);
    std::string err;
    auto vol = PfsVolume::Open(*srcOut, &err);
    CHECK(vol != nullptr);
    return vol;
}

TEST(pfs_volume_opens_and_reports_geometry) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    CHECK_EQ(vol->blockSize(), 4096u);
    CHECK_EQ(vol->rootIno(), 0ull);
    CHECK_EQ(vol->superblock().inodeCount, 6ull);
    CHECK_EQ(vol->format().dinodeSize, 0xA8u);
}

TEST(pfs_volume_lookup_paths) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    uint64_t ino = 99;
    CHECK(vol->Lookup("", &ino, &err));
    CHECK_EQ(ino, 0ull);
    CHECK(vol->Lookup("uroot", &ino, &err));
    CHECK_EQ(ino, 2ull);
    CHECK(vol->Lookup("uroot/hello.bin", &ino, &err));
    CHECK_EQ(ino, 3ull);
    CHECK(vol->Lookup("uroot/sub/deep.txt", &ino, &err));
    CHECK_EQ(ino, 5ull);
}

TEST(pfs_volume_readfile_crosses_blocks) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    std::vector<uint8_t> data;
    CHECK(vol->ReadFile(3, &data, &err));
    CHECK_EQ(data.size(), 5000u);
    CHECK(data == hello);  // vector op== is the byte oracle
}

TEST(pfs_volume_readfile_contiguous) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    std::vector<uint8_t> data;
    CHECK(vol->ReadFile(5, &data, &err));
    CHECK_EQ(std::string(data.begin(), data.end()), std::string("deep"));
}

TEST(pfs_volume_readdir_lists_entries) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    std::vector<Dirent> ents;
    CHECK(vol->ReadDir(2, &ents, &err));
    CHECK_EQ(ents.size(), 2u);
    CHECK_EQ(ents[0].name, std::string("hello.bin"));
    CHECK_EQ(ents[0].ino, 3u);
    CHECK_TRUE(ents[0].isFile());
    CHECK_EQ(ents[1].name, std::string("sub"));
    CHECK_TRUE(ents[1].isDir());
}

TEST(pfs_volume_lookup_missing_fails) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    uint64_t ino = 0;
    CHECK_FALSE(vol->Lookup("uroot/nope", &ino, &err));
    CHECK_FALSE(err.empty());
    err.clear();
    CHECK_FALSE(vol->Lookup("alsonope/deep.txt", &ino, &err));
}

TEST(pfs_volume_lookup_rejects_file_as_directory) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    uint64_t ino = 0;
    CHECK_FALSE(vol->Lookup("uroot/hello.bin/x", &ino, &err));
    CHECK_FALSE(err.empty());
}

TEST(pfs_volume_stream_file_to) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    uint64_t written = 0;
    std::FILE* f = std::tmpfile();
    CHECK(f != nullptr);
    CHECK(vol->StreamFileTo(3, f, &written, &err));
    CHECK_EQ(written, 5000ull);
    std::rewind(f);
    std::vector<uint8_t> got(5000);
    CHECK_EQ(std::fread(got.data(), 1, got.size(), f), got.size());
    CHECK(got == hello);
    std::fclose(f);
}

TEST(pfs_volume_over_pfsc_full_stack) {
    // The real chain shape: PfsVolume reading through a PFSC container.
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::vector<std::vector<uint8_t>> chunks;
    for (size_t at = 0; at < img.size(); at += 4096) {
        std::vector<uint8_t> c(img.begin() + at, img.begin() + std::min<size_t>(at + 4096, img.size()));
        c.resize(4096, 0);
        chunks.push_back(c);  // stored (len == blockSize) chunks
    }
    const auto pfsc = BuildPfsc(4096, img.size(), chunks);
    auto src = std::make_shared<MemoryBlobSource>(pfsc);
    std::string err;
    auto pf = PfscReader::Open(src, &err);
    CHECK(pf != nullptr);
    auto vol = PfsVolume::Open(std::shared_ptr<fl::pkg::BlobSource>(pf.release()), &err);
    CHECK(vol != nullptr);
    uint64_t ino = 0;
    CHECK(vol->Lookup("uroot/hello.bin", &ino, &err));
    std::vector<uint8_t> data;
    CHECK(vol->ReadFile(ino, &data, &err));
    CHECK(data == hello);
}

TEST(pfs_volume_file_size_matches_content) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    uint64_t size = 0;
    CHECK(vol->FileSize(3, &size, &err));  // hello.bin = 5000 B
    CHECK_EQ(size, (uint64_t)5000);
    CHECK(vol->FileSize(5, &size, &err));  // deep.txt = 4 B
    CHECK_EQ(size, (uint64_t)4);
    CHECK(!vol->FileSize(999, &size, &err));
    CHECK(!err.empty());
}

TEST(pfs_volume_read_prefix_returns_head_bytes) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    std::vector<uint8_t> out;
    CHECK(vol->ReadPrefix(3, 4, &out, &err));  // hello.bin head
    CHECK_EQ(out.size(), (size_t)4);
    for (size_t i = 0; i < 4; ++i) CHECK_EQ(out[i], hello[i]);
    // Prefix longer than the file returns the whole file.
    CHECK(vol->ReadPrefix(5, 64, &out, &err));
    CHECK_EQ(out.size(), (size_t)4);
    CHECK_EQ(out[0], (uint8_t)'d');
}

TEST(pfs_volume_file_source_random_access_across_blocks) {
    std::vector<uint8_t> hello;
    const auto img = MakePfsImage(0x0, 4096, Tree(&hello));
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    std::shared_ptr<fl::pkg::BlobSource> file;
    CHECK(vol->OpenFileSource(3, &file, &err));  // hello.bin = 5000 B over 2 blocks
    CHECK(file != nullptr);
    CHECK_EQ(file->Size(), (uint64_t)5000);
    // Whole content matches.
    std::vector<uint8_t> out;
    CHECK(file->ReadAtVec(0, 5000, &out));
    CHECK(out == hello);
    // A read CROSSELS the 4096-byte block boundary and still matches.
    CHECK(file->ReadAtVec(4090, 20, &out));
    for (size_t i = 0; i < 20; ++i) CHECK_EQ(out[i], hello[4090 + i]);
    // Out-of-range reads fail (BlobSource contract).
    CHECK(!file->ReadAtVec(4990, 20, &out));
    CHECK(!file->ReadAtVec(0, 5001, &out));
    // Unknown inode fails.
    std::shared_ptr<fl::pkg::BlobSource> bad;
    CHECK(!vol->OpenFileSource(999, &bad, &err));
    CHECK(!err.empty());
}

}  // namespace
