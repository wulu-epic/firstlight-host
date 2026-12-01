// Tests for pfs/game_tree.h — opening the game-tree PFS from either
// image shape flpkg produces: a bare PFSC container (pfs_image.dat) or a
// decrypted outer PFS carrying uroot/pfs_image.dat. Zero game data.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "pkg/blob_source.h"
#include "pfs/game_tree.h"
#include "pfs/pfs_volume.h"
#include "pfs_image_builder.h"
#include "pfs_synth.h"
#include "test_harness.h"

namespace {

using fl::pfs::OpenGameTree;
using fl::pfs::PfsVolume;
using fl::pkg::MemoryBlobSource;
using fl::test::PfsSynthNode;
using namespace fl::test;

// Inner game tree (same shape pfs_volume_test exercises):
// root(0) { flat_path_table(1), uroot(2) }; uroot { hello.bin(3, 5000 B) }.
std::vector<PfsSynthNode> InnerTree(std::vector<uint8_t>* hello) {
    hello->resize(5000);
    for (size_t i = 0; i < hello->size(); ++i)
        (*hello)[i] = static_cast<uint8_t>(i * 31 + 7);
    return {
        {0, 0, 3, "", {}, 0},
        {1, 0, 2, "flat_path_table", {'F', 'P', 'T'}, 0},
        {2, 0, 3, "uroot", {}, 0},
        {3, 2, 2, "hello.bin", *hello, 0},
    };
}

// Wrap an inner PFS image in a PFSC container of stored 4096-byte chunks
// (chunk len == blockSize -> stored raw, per docs/formats.md).
std::vector<uint8_t> WrapPfsc(const std::vector<uint8_t>& pfsImg) {
    const uint32_t bs = 4096;
    CHECK_EQ(pfsImg.size() % bs, 0u);
    std::vector<std::vector<uint8_t>> chunks;
    for (size_t at = 0; at < pfsImg.size(); at += bs) {
        chunks.emplace_back(pfsImg.begin() + at, pfsImg.begin() + at + bs);
    }
    return BuildPfsc(bs, pfsImg.size(), chunks);
}

void CheckGameTree(PfsVolume* vol, const std::vector<uint8_t>& hello) {
    CHECK(vol != nullptr);
    uint64_t ino = 0;
    std::string err;
    CHECK(vol->Lookup("uroot/hello.bin", &ino, &err));
    std::vector<uint8_t> got;
    CHECK(vol->ReadFile(ino, &got, &err));
    CHECK_EQ(got.size(), hello.size());
    for (size_t i = 0; i < got.size(); ++i) CHECK_EQ(got[i], hello[i]);
}

TEST(game_tree_opens_bare_pfsc_container) {
    std::vector<uint8_t> hello;
    const auto pfsc = WrapPfsc(MakePfsImage(0x0, 4096, InnerTree(&hello)));
    auto src = std::make_shared<MemoryBlobSource>(pfsc);
    std::string err;
    auto vol = OpenGameTree(src, &err);
    CheckGameTree(vol.get(), hello);
}

TEST(game_tree_opens_outer_chain) {
    std::vector<uint8_t> hello;
    const auto pfsc = WrapPfsc(MakePfsImage(0x0, 4096, InnerTree(&hello)));
    // Decrypted outer image: root { uroot { pfs_image.dat = PFSC } }.
    const auto outer = MakePfsImage(0x0, 4096, {
        {0, 0, 3, "", {}, 0},
        {1, 0, 3, "uroot", {}, 0},
        {2, 1, 2, "pfs_image.dat", pfsc, 0},
    });
    auto src = std::make_shared<MemoryBlobSource>(outer);
    std::string err;
    auto vol = OpenGameTree(src, &err);
    CheckGameTree(vol.get(), hello);
}

TEST(game_tree_rejects_outer_without_inner_image) {
    const auto outer = MakePfsImage(0x0, 4096, {
        {0, 0, 3, "", {}, 0},
        {1, 0, 3, "uroot", {}, 0},
        {2, 1, 2, "other.bin", {'x'}, 0},
    });
    auto src = std::make_shared<MemoryBlobSource>(outer);
    std::string err;
    auto vol = OpenGameTree(src, &err);
    CHECK(vol == nullptr);
    CHECK(!err.empty());
}

TEST(game_tree_rejects_garbage) {
    auto src = std::make_shared<MemoryBlobSource>(std::vector<uint8_t>(0x400, 0));
    std::string err;
    auto vol = OpenGameTree(src, &err);
    CHECK(vol == nullptr);
    CHECK(!err.empty());
}

}  // namespace
