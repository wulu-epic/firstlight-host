// Tests for pfs/pfs_extract.h — recursive tree extraction over synthetic
// images (tests/pfs_image_builder.h). Zero game data.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "pkg/blob_source.h"
#include "pfs/pfs_extract.h"
#include "pfs/pfs_volume.h"
#include "pfs_image_builder.h"
#include "test_harness.h"

namespace {

namespace fs = std::filesystem;
using fl::pfs::ExtractOptions;
using fl::pfs::ExtractStats;
using fl::pfs::ExtractTree;
using fl::pfs::PfsVolume;
using fl::pkg::MemoryBlobSource;
using fl::test::PfsSynthNode;

std::vector<PfsSynthNode> Tree() {
    return {
        {0, 0, 3, "", {}, 0},
        {1, 0, 2, "flat_path_table", {'F', 'P', 'T'}, 0},
        {2, 0, 3, "uroot", {}, 0},
        // Real trees carry dot entries; extraction must skip them.
        {3, 2, 4, ".", {}, 0},
        {4, 2, 5, "..", {}, 0},
        {5, 2, 2, "eboot.bin", {'E', 'L', 'F', '!'}, 0},
        {6, 2, 3, "sub", {}, 0},
        {7, 6, 2, "deep.txt", {'d', 'e', 'e', 'p'}, 0x10},
    };
}

fs::path TempDir(const std::string& name) {
    const fs::path p = fs::temp_directory_path() / ("fl_pfs_extract_" + name);
    std::error_code ec;
    fs::remove_all(p, ec);
    return p;
}

std::string Slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f),
                       std::istreambuf_iterator<char>());
}

std::unique_ptr<PfsVolume> OpenVolume(const std::vector<PfsSynthNode>& nodes,
                                      std::shared_ptr<MemoryBlobSource>* srcOut) {
    *srcOut = std::make_shared<MemoryBlobSource>(MakePfsImage(0x0, 4096, nodes));
    std::string err;
    auto vol = PfsVolume::Open(*srcOut, &err);
    CHECK(vol != nullptr);
    return vol;
}

TEST(pfs_extract_whole_tree_skips_dots) {
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(Tree(), &src);
    const fs::path out = TempDir("all");
    ExtractOptions opts;
    opts.outDir = out.string();
    opts.rootPath = "uroot";
    ExtractStats stats;
    std::string err;
    CHECK(ExtractTree(*vol, opts, &stats, &err));
    CHECK_EQ(stats.files, 2u);  // eboot.bin + deep.txt; dots skipped
    CHECK_EQ(stats.dirs, 1u);   // sub
    CHECK_EQ(stats.bytes, 8u);
    CHECK_EQ(Slurp(out / "eboot.bin"), std::string("ELF!"));
    CHECK_EQ(Slurp(out / "sub" / "deep.txt"), std::string("deep"));
    std::error_code ec;
    fs::remove_all(out, ec);
}

TEST(pfs_extract_only_path_extracts_one_file) {
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(Tree(), &src);
    const fs::path out = TempDir("only");
    ExtractOptions opts;
    opts.outDir = out.string();
    opts.rootPath = "uroot";
    opts.onlyPath = "sub/deep.txt";
    ExtractStats stats;
    std::string err;
    CHECK(ExtractTree(*vol, opts, &stats, &err));
    CHECK_EQ(stats.files, 1u);
    CHECK_EQ(Slurp(out / "sub" / "deep.txt"), std::string("deep"));
    CHECK_FALSE(fs::exists(out / "eboot.bin"));
    std::error_code ec;
    fs::remove_all(out, ec);
}

TEST(pfs_extract_only_path_missing_fails) {
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(Tree(), &src);
    const fs::path out = TempDir("missing");
    ExtractOptions opts;
    opts.outDir = out.string();
    opts.rootPath = "uroot";
    opts.onlyPath = "nope.bin";
    ExtractStats stats;
    std::string err;
    CHECK_FALSE(ExtractTree(*vol, opts, &stats, &err));
    CHECK_FALSE(err.empty());
    std::error_code ec;
    fs::remove_all(out, ec);
}

TEST(pfs_extract_full_tree_from_volume_root) {
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(Tree(), &src);
    const fs::path out = TempDir("root");
    ExtractOptions opts;
    opts.outDir = out.string();
    ExtractStats stats;
    std::string err;
    CHECK(ExtractTree(*vol, opts, &stats, &err));
    CHECK_EQ(stats.files, 3u);  // + flat_path_table at root level
    CHECK_EQ(Slurp(out / "uroot" / "eboot.bin"), std::string("ELF!"));
    std::error_code ec;
    fs::remove_all(out, ec);
}

TEST(pfs_extract_rejects_missing_outdir_arg) {
    std::shared_ptr<MemoryBlobSource> src;
    auto vol = OpenVolume(Tree(), &src);
    ExtractOptions opts;  // outDir empty
    ExtractStats stats;
    std::string err;
    CHECK_FALSE(ExtractTree(*vol, opts, &stats, &err));
    CHECK_FALSE(err.empty());
}

}  // namespace
