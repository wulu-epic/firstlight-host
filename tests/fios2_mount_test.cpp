// Tests for hle/fios2_mount.h — layered game-root path resolution over
// synthetic temp trees (zero game data, ADR-005). Update layer wins over
// base layer; paths resolve '/'-relative.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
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

// --- Archive mounts (Investigation 13): the PSARC volumes ---

// Builds a tiny synthetic psarc on disk: manifest + one zlib-block entry.
static fs::path WriteSyntheticPsarc(const fs::path& dir, const std::string& name,
                                    const std::string& body) {
    auto put32 = [](std::vector<uint8_t>* v, uint32_t x) {
        for (int i = 3; i >= 0; --i) v->push_back(uint8_t((x >> (8 * i)) & 0xff));
    };
    auto put40 = [](std::vector<uint8_t>* v, uint64_t x) {
        for (int i = 4; i >= 0; --i) v->push_back(uint8_t((x >> (8 * i)) & 0xff));
    };
    auto deflate = [](const std::vector<uint8_t>& raw) {
        // zlib stream with stored deflate blocks (no zlib dependency).
        std::vector<uint8_t> out{0x78, 0x01};
        size_t off = 0;
        do {
            const size_t chunk = std::min<size_t>(65535, raw.size() - off);
            const bool final = off + chunk == raw.size();
            out.push_back(final ? 0x01 : 0x00);
            out.push_back(static_cast<uint8_t>(chunk & 0xff));
            out.push_back(static_cast<uint8_t>((chunk >> 8) & 0xff));
            out.push_back(static_cast<uint8_t>(~chunk & 0xff));
            out.push_back(static_cast<uint8_t>((~chunk >> 8) & 0xff));
            out.insert(out.end(), raw.begin() + static_cast<long>(off),
                       raw.begin() + static_cast<long>(off + chunk));
            off += chunk;
        } while (off < raw.size());
        uint32_t a = 1, b = 0;
        for (const uint8_t c : raw) {
            a = (a + c) % 65521u;
            b = (b + a) % 65521u;
        }
        const uint32_t adler = (b << 16) | a;
        for (int i = 3; i >= 0; --i)
            out.push_back(static_cast<uint8_t>(adler >> (8 * i)));
        return out;
    };
    const std::vector<uint8_t> manifestBody(name.begin(), name.end());
    const std::vector<uint8_t> fileBody(body.begin(), body.end());
    const std::vector<std::vector<uint8_t>> payloads = {manifestBody, fileBody};

    std::vector<uint8_t> entries, table, data;
    struct Slot { uint32_t firstBlock; uint64_t size; uint64_t relOffset; };
    std::vector<Slot> slots;
    uint32_t firstBlock = 0;
    for (const auto& p : payloads) {
        slots.push_back({firstBlock, p.size(), data.size()});
        const std::vector<uint8_t> comp = deflate(p);
        table.push_back(uint8_t((comp.size() >> 8) & 0xff));
        table.push_back(uint8_t(comp.size() & 0xff));
        data.insert(data.end(), comp.begin(), comp.end());
        firstBlock++;
    }
    const uint32_t toclen =
        uint32_t(0x20 + payloads.size() * 30 + table.size());
    for (const auto& s : slots) {
        for (int k = 0; k < 16; ++k) entries.push_back(0);
        put32(&entries, s.firstBlock);            // first block
        put40(&entries, s.size);                  // uncompressed size
        put40(&entries, toclen + s.relOffset);    // absolute offset
    }
    std::vector<uint8_t> out;
    out.insert(out.end(), {'P', 'S', 'A', 'R'});
    put32(&out, 0x00010004u);            // version 1.4
    out.insert(out.end(), {'z', 'l', 'i', 'b'});
    put32(&out, toclen);
    put32(&out, 30);                     // entry size
    put32(&out, static_cast<uint32_t>(payloads.size()));
    put32(&out, 0x10000);                // block size
    put32(&out, 3);                      // archive flags (shipped value)
    out.insert(out.end(), entries.begin(), entries.end());
    out.insert(out.end(), table.begin(), table.end());
    out.insert(out.end(), data.begin(), data.end());
    fs::create_directories(dir);
    const fs::path p = dir / "test.psarc";
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(out.data()),
            static_cast<std::streamsize>(out.size()));
    return p;
}

TEST(fios2_archive_mount_resolves_entry_to_real_bytes) {
    TempTree tmp;
    const fs::path psarc = WriteSyntheticPsarc(
        tmp.root, "/dialogue/splash_america.wem", "WEM-BYTES-1234");
    fl::hle::Fios2Mount m;
    std::string err;
    CHECK(m.AddArchiveMount("/in_archive", psarc.string(), &err));
    CHECK_EQ(m.ArchiveMountCount(), (size_t)1);
    std::string resolved;
    CHECK(m.Resolve("/in_archive/dialogue/splash_america.wem", &resolved, &err));
    std::ifstream f(resolved, std::ios::binary);
    std::string got((std::istreambuf_iterator<char>(f)),
                    std::istreambuf_iterator<char>());
    CHECK_EQ(got, "WEM-BYTES-1234");
    uint64_t size = 0;
    CHECK(m.Stat("/in_archive/dialogue/splash_america.wem", &size, &err));
    CHECK_EQ(size, (uint64_t)14);
    CHECK(m.Exists("/in_archive/dialogue/splash_america.wem"));
    // A second resolve returns the same cached extraction.
    std::string again;
    CHECK(m.Resolve("/in_archive/dialogue/splash_america.wem", &again, &err));
    CHECK_EQ(again, resolved);
}

TEST(fios2_archive_mount_searches_multiple_archives_at_same_root) {
    TempTree tmp;
    const auto first = WriteSyntheticPsarc(tmp.root / "a", "/music/one.wem", "ONE");
    const auto second = WriteSyntheticPsarc(tmp.root / "b", "/dialogue/two.wem", "TWO");
    fl::hle::Fios2Mount mount;
    std::string err, resolved;
    CHECK(mount.AddArchiveMount("/in_archive", first.string(), &err));
    CHECK(mount.AddArchiveMount("/in_archive", second.string(), &err));
    CHECK_EQ(mount.ArchiveMountCount(), (size_t)2);
    CHECK(mount.Resolve("/in_archive/music/one.wem", &resolved, &err));
    CHECK(mount.Resolve("/in_archive/dialogue/two.wem", &resolved, &err));
    std::ifstream f(resolved, std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(f)), {});
    CHECK_EQ(contents, "TWO");
}

TEST(fios2_archive_mount_rejects_bad_input_and_misses) {
    TempTree tmp;
    const fs::path psarc = WriteSyntheticPsarc(
        tmp.root, "/dialogue/splash_america.wem", "x");
    fl::hle::Fios2Mount m;
    std::string err, resolved;
    CHECK(!m.AddArchiveMount("in_archive", psarc.string(), &err));   // no leading /
    // G12-245: nested roots are now legal (the engine's volume table
    // derives '/in_archive/scrubber'); a two-segment mount must be ACCEPTED
    // and must resolve its entries.
    CHECK(m.AddArchiveMount("/in_archive/x", psarc.string(), &err));
    CHECK(m.AddArchiveMount("/in_archive/y", psarc.string(), &err));  // second mount point, same psarc
    CHECK(!m.AddArchiveMount("/in_archive", (tmp.root / "none.psarc").string(), &err));
    CHECK(m.AddArchiveMount("/in_archive", psarc.string(), &err));
    CHECK(!m.Resolve("/in_archive/dialogue/splash_asia.wem", &resolved, &err));
    CHECK(!m.Resolve("/in_archive/../escape", &resolved, &err));
    CHECK(!m.Resolve("/elsewhere/dialogue/splash_america.wem", &resolved, &err));
    CHECK_EQ(m.ArchiveMountCount(), (size_t)3);
}

}  // namespace

TEST(fios2_archive_mount_remount_same_file_is_idempotent_success) {
    // G12-333: the archive-ops kick-spawn worker raced the engine's
    // synchronous mount of the same psarc (english_b_p.psarc); the
    // old "already mounted" rejection failed the mount and the title
    // loop stalled waiting on it. A same-(mount, origin) remount must
    // succeed without duplicating the archive entry.
    TempTree tmp;
    const auto psarc = WriteSyntheticPsarc(tmp.root / "a", "/d/x.wem", "X");
    fl::hle::Fios2Mount mount;
    std::string err, resolved;
    CHECK(mount.AddArchiveMount("/in_archive", psarc.string(), &err));
    CHECK(mount.AddArchiveMount("/in_archive", psarc.string(), &err));
    CHECK_EQ(mount.ArchiveMountCount(), (size_t)1);
    CHECK(mount.Resolve("/in_archive/d/x.wem", &resolved, &err));
    std::ifstream f(resolved, std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(f)), {});
    CHECK_EQ(contents, "X");
}
