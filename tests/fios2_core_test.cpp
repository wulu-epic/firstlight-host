// Tests for hle/fios2_core.h - context init/terminate and the time family.
// Time units are host-internal and only need mutual consistency (deadlines
// are computed as now + interval); pinned here.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include "hle/libfios2.h"

#include "hle/fios2_core.h"
#include "hle/fios2_handles.h"
#include "hle/libfios2.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "test_harness.h"
#include "base/sysv.h"

namespace {

TEST(fios2_time_units_are_consistent) {
    // Interval conversions must be monotonic and match the clock unit so
    // that now + interval is meaningful (the game builds deadlines exactly
    // this way at the observed call sites).
    CHECK(fl::hle::Fios2TimeIntervalFromNs(0) == 0);
    CHECK(fl::hle::Fios2TimeIntervalFromNs(1'000'000'000ull) >
          fl::hle::Fios2TimeIntervalFromNs(200'000ull));
    const uint64_t now1 = fl::hle::Fios2TimeGetCurrent();
    const uint64_t now2 = fl::hle::Fios2TimeGetCurrent();
    CHECK(now2 >= now1);  // monotonic
    const uint64_t oneMs = fl::hle::Fios2TimeIntervalFromNs(1'000'000ull);
    CHECK(oneMs > 0);
}

TEST(fios2_context_init_terminate_lifecycle) {
    CHECK(fl::hle::Fios2IsInitialized() == false);
    CHECK_EQ(fl::hle::Fios2Init(nullptr), 0);
    CHECK(fl::hle::Fios2IsInitialized() == true);
    // Double init is rejected the way the real runtime rejects it.
    CHECK(fl::hle::Fios2Init(nullptr) != 0);
    fl::hle::Fios2Terminate();
    CHECK(fl::hle::Fios2IsInitialized() == false);
    fl::hle::Fios2Terminate();  // idempotent
}

TEST(fios2_handle_family_roundtrips_a_file) {
    fl::hle::Fios2ResetForTest();
    fl::hle::Fios2Mount mount;  // empty mount: relative paths resolve to CWD-less fail
    // Mount the temp dir the test writes.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "fios2_core_test";
    fs::create_directories(dir / "art");
    {
        std::ofstream f(dir / "art" / "x.bin", std::ios::binary);
        f << "hello world";
    }
    CHECK(mount.AddLayer(dir.string()));
    fl::hle::Fios2SetMount(mount);
    CHECK_EQ(fl::hle::Fios2Init(nullptr), 0);

    // Synchronous handle API (attr-first ABI, pinned by call-site disasm).
    // SceFiosFH is 32-bit wide (pinned: the game loads it with a DWORD
    // read at its FHReadSync call site) - never write past 4 guest bytes.
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(nullptr, &fh, "art/x.bin", nullptr), 0);
    CHECK(fh != 0);
    char buf[16] = {};
    const int32_t got = fl::hle::Fios2FHReadSync(nullptr, fh, buf, 5);
    CHECK_EQ(got, 5);
    CHECK(std::string(buf, 5) == "hello");
    const int64_t off = fl::hle::Fios2FHSeek(fh, 6, 0);  // SEEK_SET (attr-less, call-site pinned)
    CHECK_EQ(off, (int64_t)6);
    const int64_t sz = fl::hle::Fios2FHGetSize(fh);
    CHECK_EQ(sz, (int64_t)11);
    CHECK_EQ(fl::hle::Fios2FHCloseSync(nullptr, fh), 0);
    // Missing file fails with an error return, never fake success.
    uint32_t fh2 = 0;
    CHECK(fl::hle::Fios2FHOpenSync(nullptr, &fh2, "art/none.bin", nullptr) != 0);
    CHECK_EQ(fh2, (uint32_t)0);
    // Bad handle is rejected, not crashed on.
    CHECK(fl::hle::Fios2FHReadSync(nullptr, fh, buf, 4) != 0);

    std::error_code ec;
    fs::remove_all(dir, ec);
}

TEST(fios2_offsets_round_trip_above_2gb) {
    // TDD for the 64-bit offset fix: std::fseek/std::ftell take 32-bit
    // long on Windows, so a seek past 2^31 truncates SILENTLY and the
    // read lands at the wrong place. The game's asset reads (a 356 MB
    // .xpps) will cross that boundary; pread-at-large-offset must land
    // past EOF (0 bytes), not at the truncated offset.
    fl::hle::Fios2ResetForTest();
    fl::hle::Fios2Mount mount;
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "fios2_64bit_test";
    fs::create_directories(dir / "art");
    {
        std::ofstream f(dir / "art" / "big.bin", std::ios::binary);
        std::string body(512, 'x');
        f.write(body.data(), 512);
    }
    CHECK(mount.AddLayer(dir.string()));
    fl::hle::Fios2SetMount(mount);
    CHECK_EQ(fl::hle::Fios2Init(nullptr), 0);

    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(nullptr, &fh, "art/big.bin", nullptr), 0);
    // 4 GiB + 256: far beyond 32-bit long, low half non-zero so a
    // truncation produces a plausible-but-wrong offset.
    const int64_t target = 0x100000100LL;
    CHECK_EQ(fl::hle::Fios2FHSeek(fh, target, 0), target);  // seek+tell
    CHECK_EQ(fl::hle::Fios2FHTell(fh), target);
    CHECK_EQ(fl::hle::Fios2FHGetSize(fh), (int64_t)512);
    // pread past EOF reads 0 bytes (a truncated seek lands at 256 and
    // reads the tail of the file - the exact bug shape).
    char buf[64] = {};
    const fl::hle::Fios2Op op =
        fl::hle::Fios2SubmitPread(nullptr, fh, buf, 64, target);
    CHECK_EQ(fl::hle::Fios2OpGetActualCount(op), (int64_t)0);
    CHECK_EQ(fl::hle::Fios2FHCloseSync(nullptr, fh), 0);

    std::error_code ec;
    fs::remove_all(dir, ec);
}

// Contract pinned from the engine's OWN call sites (session 28e,
// PROGRESS E42): sceFiosFileExistsSync(fh=0, path); the caller reads AL
// as a boolean - nonzero = exists - and only then opens (0x21bac3,
// 0x21bba7, 0x3872dd all agree). The trap's 0xFFFFFFFF answered "exists"
// for every path, so the engine opened candidates that do not exist.
TEST(fios2_file_exists_sync_call_site_contract) {
    namespace fs = std::filesystem;
    fl::hle::Fios2ResetForTest();
    const fs::path dir = fs::temp_directory_path() / "fios2_exists_test";
    fs::create_directories(dir / "art");
    {
        std::ofstream f(dir / "art" / "present.bin", std::ios::binary);
        f << "x";
    }
    fl::hle::Fios2Mount mount;
    CHECK(mount.AddLayer(dir.string()));
    fl::hle::Fios2SetMount(mount);
    fl::nids::Registry reg;
    fl::hle::InstallLibFios2(&reg);
    using ExistsFn = int32_t(FL_SYSV_ABI*)(uint64_t, const char*);
    auto exists = reinterpret_cast<ExistsFn>(
        reg.Resolve({"libSceFios2", "libSceFios2",
                     fl::nids::NidValue("sceFiosFileExistsSync")}));
    CHECK(exists != nullptr);
    CHECK(exists(0, "/app0/art/present.bin") != 0);
    CHECK_EQ(exists(0, "/app0/art/missing.bin"), 0);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fl::hle::Fios2ResetForTest();
}

}  // namespace

TEST(archive_mount_buffer_size_is_deterministic) {
    const int64_t a = fl::hle::SceFiosArchiveGetMountBufferSize(nullptr);
    const int64_t b = fl::hle::SceFiosArchiveGetMountBufferSize(nullptr);
    CHECK_EQ(a, b);
    CHECK(a >= 0x1000);
}

TEST(archive_mount_returns_success) {
    int32_t out = -1;
    CHECK_EQ(fl::hle::SceFiosArchiveMount(&out, "/data", "/app0/data.psarc",
                                          nullptr, 0, 0, nullptr),
             0);
    CHECK_EQ(out, 0);
    CHECK_EQ(fl::hle::SceFiosArchiveUnmount(nullptr, nullptr), 0);
}
