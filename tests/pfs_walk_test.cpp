// Tests for pfs/pfs_walk.h — recursive tree listing over synthetic images
// (tests/pfs_image_builder.h). Zero game data (ADR-005).
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "pkg/blob_source.h"
#include "pfs/pfs_volume.h"
#include "pfs/pfs_walk.h"
#include "pfs_image_builder.h"
#include "pfs_synth.h"
#include "test_harness.h"

namespace {

using fl::pfs::PfsVolume;
using fl::pfs::WalkTree;
using fl::pkg::MemoryBlobSource;
using fl::test::PfsSynthNode;
using namespace fl::test;

struct Seen {
    std::string rel;
    bool isDir = false;
    uint64_t size = 0;
};

// root(0) { flat_path_table(1), uroot(2) }; uroot { hello.bin(3), sub(4) };
// sub { deep.txt(5) }.
std::vector<PfsSynthNode> Tree() {
    return {
        {0, 0, 3, "", {}, 0},
        {1, 0, 2, "flat_path_table", {'F', 'P', 'T'}, 0},
        {2, 0, 3, "uroot", {}, 0},
        {3, 2, 2, "hello.bin", {'h', 'i', '!', '!', 'y'}, 0},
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

TEST(pfs_walk_lists_tree_with_sizes_and_dot_skip) {
    const auto img = MakePfsImage(0x0, 4096, Tree());
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::vector<Seen> seen;
    std::string err;
    CHECK(WalkTree(*vol, "",
                   [&](const std::string& rel, bool isDir, uint64_t size, uint64_t) {
                       seen.push_back({rel, isDir, size});
                       return true;
                   },
                   &err));
    CHECK(err.empty());
    // "." / ".." must never appear.
    for (const Seen& s : seen) CHECK(s.rel != "." && s.rel != "..");
    // Membership + sizes (order = ReadDir order; not asserted).
    std::vector<Seen> sorted = seen;
    std::sort(sorted.begin(), sorted.end(),
              [](const Seen& a, const Seen& b) { return a.rel < b.rel; });
    const std::vector<Seen> want = {
        {"flat_path_table", false, 3}, {"uroot", true, 0},
        {"uroot/hello.bin", false, 5}, {"uroot/sub", true, 0},
        {"uroot/sub/deep.txt", false, 4},
    };
    std::vector<Seen> wantSorted = want;
    std::sort(wantSorted.begin(), wantSorted.end(),
              [](const Seen& a, const Seen& b) { return a.rel < b.rel; });
    CHECK_EQ(sorted.size(), wantSorted.size());
    for (size_t i = 0; i < sorted.size(); ++i) {
        CHECK_EQ(sorted[i].rel, wantSorted[i].rel);
        CHECK_EQ(sorted[i].isDir, wantSorted[i].isDir);
        CHECK_EQ(sorted[i].size, wantSorted[i].size);
    }
    // Pre-order invariant: no child may appear before its directory.
    for (size_t i = 0; i < seen.size(); ++i) {
        if (!seen[i].isDir) continue;
        for (size_t j = 0; j < i; ++j) {
            const bool under = seen[j].rel.rfind(seen[i].rel + "/", 0) == 0;
            CHECK(!under);
        }
    }
}

TEST(pfs_walk_root_path_narrows_to_subtree) {
    const auto img = MakePfsImage(0x0, 4096, Tree());
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::vector<std::string> rels;
    std::string err;
    CHECK(WalkTree(*vol, "uroot/sub",
                   [&](const std::string& rel, bool, uint64_t, uint64_t) {
                       rels.push_back(rel);
                       return true;
                   },
                   &err));
    CHECK_EQ(rels.size(), (size_t)1);
    CHECK_EQ(rels[0], std::string("deep.txt"));
}

TEST(pfs_walk_missing_root_fails_with_error) {
    const auto img = MakePfsImage(0x0, 4096, Tree());
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    std::string err;
    CHECK(!WalkTree(*vol, "no_such_dir",
                    [](const std::string&, bool, uint64_t, uint64_t) { return true; },
                    &err));
    CHECK(!err.empty());
}

TEST(pfs_walk_callback_false_stops_early) {
    const auto img = MakePfsImage(0x0, 4096, Tree());
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(img, &src);
    size_t count = 0;
    std::string err;
    CHECK(WalkTree(*vol, "",
                   [&](const std::string&, bool, uint64_t, uint64_t) {
                       return ++count < 2;  // stop after 2 entries
                   },
                   &err));
    CHECK_EQ(count, (size_t)2);
    CHECK(err.empty());
}

}  // namespace
