// Tests for hle/fios2_mount.h — layered game-root path resolution over
// synthetic temp trees (zero game data, ADR-005). Update layer wins over
// base layer; paths resolve '/'-relative.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "hle/fios2_mount.h"
#include "test_harness.h"

namespace {

namespace fs = std::filesystem;

struct TempTree {
    fs::path root;
    explicit TempTree() {
        root = fs::temp_directory_path() / ("fios2_mount_" + std::to_string(counter()++));
        fs::create_directories(root);
    }
    ~TempTree() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    void Write(const std::string& rel, const std::string& body) {
        fs::create_directories((root / rel).parent_path());
        std::ofstream f(root / rel, std::ios::binary);
        f << body;
    }
    static int& counter() {
        static int c = 0;
        return c;
    }
};

TEST(fios2_mount_resolves_across_layers_update_wins) {
    TempTree base, update;
    base.Write("art/a.bin", "base-a");
    base.Write("art/b.bin", "base-b");
    update.Write("art/a.bin", "update-a");  // overrides base
    fl::hle::Fios2Mount m;
    CHECK(m.AddLayer(update.root.string()));
    CHECK(m.AddLayer(base.root.string()));  // lower priority

    std::string err;
    std::string resolved;
    CHECK(m.Resolve("art/a.bin", &resolved, &err));
    CHECK(resolved == (update.root / "art/a.bin").string());
    CHECK(m.Resolve("art/b.bin", &resolved, &err));
    CHECK(resolved == (base.root / "art/b.bin").string());
    // Missing in every layer.
    CHECK(!m.Resolve("art/missing.bin", &resolved, &err));
    CHECK(!err.empty());
}

TEST(fios2_mount_accepts_app0_prefix) {
    // The guest uses the PS4 mount convention: '/app0/<rel>' addresses the
    // game data root (observed at the first real open call site).
    TempTree base;
    base.Write("art/cache/all_shaders.xpps", "kcap!");
    fl::hle::Fios2Mount m;
    CHECK(m.AddLayer(base.root.string()));
    std::string err, resolved;
    CHECK(m.Resolve("/app0/art/cache/all_shaders.xpps", &resolved, &err));
    CHECK(resolved == (base.root / "art/cache/all_shaders.xpps").string());
    // app0:/ form too.
    CHECK(m.Resolve("app0:/art/cache/all_shaders.xpps", &resolved, &err));
    // Other absolute paths stay rejected.
    CHECK(!m.Resolve("/windows/system32", &resolved, &err));
    CHECK(!m.Resolve("/app0/../escape", &resolved, &err));
}

TEST(fios2_mount_rejects_empty_paths_and_traversals) {
    TempTree base;
    base.Write("art/a.bin", "x");
    fl::hle::Fios2Mount m;
    CHECK(m.AddLayer(base.root.string()));
    std::string err, resolved;
    CHECK(!m.Resolve("", &resolved, &err));
    CHECK(!m.Resolve("../escape.bin", &resolved, &err));
    CHECK(!m.Resolve("art/../../escape.bin", &resolved, &err));
}

TEST(fios2_mount_stat_reports_size_and_existence) {
    TempTree base;
    base.Write("art/a.bin", "12345");
    fl::hle::Fios2Mount m;
    CHECK(m.AddLayer(base.root.string()));
    std::string err;
    uint64_t size = 0;
    CHECK(m.Stat("art/a.bin", &size, &err));
    CHECK_EQ(size, (uint64_t)5);
    CHECK(!m.Stat("art/none.bin", &size, &err));
    CHECK(m.Exists("art/a.bin"));
    CHECK(!m.Exists("art/none.bin"));
}

}  // namespace
