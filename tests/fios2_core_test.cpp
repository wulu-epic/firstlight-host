// Tests for hle/fios2_core.h - context init/terminate and the time family.
// Time units are host-internal and only need mutual consistency (deadlines
// are computed as now + interval); pinned here.
#include <cstdint>
#include <atomic>
#include <array>
#include <barrier>
#include <thread>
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

TEST(fios2_concurrent_preads_keep_offsets_independent) {
    namespace fs = std::filesystem;
    constexpr int kWorkers = 8, kBlock = 4096, kIterations = 400;
    const fs::path dir = fs::temp_directory_path() / "fios2_parallel_pread";
    fs::create_directories(dir);
    {
        std::ofstream f(dir / "data.bin", std::ios::binary);
        for (int i = 0; i < kWorkers; ++i) f << std::string(kBlock, char('A' + i));
    }
    fl::hle::Fios2ResetForTest();
    fl::hle::Fios2Mount mount;
    CHECK(mount.AddLayer(dir.string()));
    fl::hle::Fios2SetMount(mount);
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(nullptr, &fh, "data.bin", nullptr), 0);
    std::atomic<bool> correct{true};
    std::barrier ready(kWorkers);
    std::array<std::thread, kWorkers> threads;
    for (int i = 0; i < kWorkers; ++i) threads[i] = std::thread([&, i] {
        ready.arrive_and_wait();
        for (int j = 0; j < kIterations; ++j) {
            std::array<char, 128> buf{};
            auto op = fl::hle::Fios2SubmitPread(nullptr, fh, buf.data(), int(buf.size()), i * kBlock);
            if (fl::hle::Fios2OpGetActualCount(op) != int64_t(buf.size())) correct = false;
            for (char c : buf) if (c != char('A' + i)) correct = false;
            fl::hle::Fios2OpDelete(op);
        }
    });
    for (auto& thread : threads) thread.join();
    CHECK(correct.load());
    CHECK_EQ(fl::hle::Fios2FHTell(fh), 0);
    CHECK_EQ(fl::hle::Fios2FHCloseSync(nullptr, fh), 0);
    std::error_code ec; fs::remove_all(dir, ec);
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
    const auto a = fl::hle::SceFiosArchiveGetMountBufferSize(nullptr, "a", nullptr);
    const auto b = fl::hle::SceFiosArchiveGetMountBufferSize(nullptr, "b", nullptr);
    CHECK(a > 0);
    CHECK(b > 0);
    CHECK_EQ(fl::hle::Fios2OpGetActualCount(a), fl::hle::Fios2OpGetActualCount(b));
}

// Investigation 13 contract: archiveMount registers the psarc's contents
// at the mount path (real parse) and honestly fails when the psarc does
// not resolve. A mounted entry resolves to real bytes.
TEST(archive_mount_returns_success) {
    namespace fs = std::filesystem;
    fl::hle::Fios2ResetForTest();
    const fs::path dir = fs::temp_directory_path() / "fios2_arc_mount_test";
    fs::create_directories(dir);
    // Synthetic psarc: manifest + one zlib-block entry (stored deflate).
    const std::string name = "/dialogue/splash_america.wem";
    const std::string body = "WEM-TEST-BYTES";
    auto put32 = [](std::vector<uint8_t>* v, uint32_t x) {
        for (int i = 3; i >= 0; --i) v->push_back(uint8_t((x >> (8 * i)) & 0xff));
    };
    auto put40 = [](std::vector<uint8_t>* v, uint64_t x) {
        for (int i = 4; i >= 0; --i) v->push_back(uint8_t((x >> (8 * i)) & 0xff));
    };
    auto deflate = [](const std::vector<uint8_t>& raw) {
        std::vector<uint8_t> out{0x78, 0x01};
        size_t off = 0;
        do {
            const size_t chunk = std::min<size_t>(65535, raw.size() - off);
            const bool fin = off + chunk == raw.size();
            out.push_back(fin ? 0x01 : 0x00);
            out.push_back(uint8_t(chunk & 0xff));
            out.push_back(uint8_t((chunk >> 8) & 0xff));
            out.push_back(uint8_t(~chunk & 0xff));
            out.push_back(uint8_t((~chunk >> 8) & 0xff));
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
        for (int i = 3; i >= 0; --i) out.push_back(uint8_t(adler >> (8 * i)));
        return out;
    };
    const std::vector<std::vector<uint8_t>> payloads = {
        std::vector<uint8_t>(name.begin(), name.end()),
        std::vector<uint8_t>(body.begin(), body.end())};
    std::vector<uint8_t> entries, table, data;
    struct Slot { uint32_t firstBlock; uint64_t size; uint64_t rel; };
    std::vector<Slot> slots;
    uint32_t fb = 0;
    for (const auto& p : payloads) {
        slots.push_back({fb, p.size(), data.size()});
        const std::vector<uint8_t> comp = deflate(p);
        table.push_back(uint8_t((comp.size() >> 8) & 0xff));
        table.push_back(uint8_t(comp.size() & 0xff));
        data.insert(data.end(), comp.begin(), comp.end());
        fb++;
    }
    const uint32_t toclen = uint32_t(0x20 + payloads.size() * 30 + table.size());
    for (const auto& s : slots) {
        for (int k = 0; k < 16; ++k) entries.push_back(0);
        put32(&entries, s.firstBlock);
        put40(&entries, s.size);
        put40(&entries, toclen + s.rel);
    }
    std::vector<uint8_t> blob;
    blob.insert(blob.end(), {'P', 'S', 'A', 'R'});
    put32(&blob, 0x00010004u);
    blob.insert(blob.end(), {'z', 'l', 'i', 'b'});
    put32(&blob, toclen);
    put32(&blob, 30);
    put32(&blob, static_cast<uint32_t>(payloads.size()));
    put32(&blob, 0x10000);
    put32(&blob, 3);
    blob.insert(blob.end(), entries.begin(), entries.end());
    blob.insert(blob.end(), table.begin(), table.end());
    blob.insert(blob.end(), data.begin(), data.end());
    {
        std::ofstream f(dir / "data.psarc", std::ios::binary);
        f.write(reinterpret_cast<const char*>(blob.data()),
                static_cast<std::streamsize>(blob.size()));
    }
    fl::hle::Fios2Mount mount;
    CHECK(mount.AddLayer(dir.string()));
    fl::hle::Fios2SetMount(mount);

    int32_t out = -1;
    const auto op = fl::hle::SceFiosArchiveMount(nullptr, &out, "/app0/data.psarc",
                                                  "/in_archive", nullptr, 0, nullptr);
    CHECK(op > 0);
    CHECK_EQ(fl::hle::Fios2OpWait(op), 0);
    CHECK(out > 0);
    CHECK_EQ(fl::hle::Fios2GetMount().ArchiveMountCount(), (size_t)1);
    std::string resolved, err;
    CHECK(fl::hle::Fios2GetMount().Resolve(
        "/in_archive/dialogue/splash_america.wem", &resolved, &err));
    std::ifstream f(resolved, std::ios::binary);
    std::string got((std::istreambuf_iterator<char>(f)),
                    std::istreambuf_iterator<char>());
    CHECK_EQ(got, body);
    // A missing psarc fails honestly (enoent class), no fake mount.
    int32_t out2 = 0;
    const auto op2 = fl::hle::SceFiosArchiveMount(
        nullptr, &out2, "/app0/missing.psarc", "/other", nullptr, 0, nullptr);
    CHECK(op2 > 0);
    CHECK(fl::hle::Fios2OpWait(op2) < 0);
    CHECK_EQ(out2, 0);
    CHECK_EQ(fl::hle::Fios2GetMount().ArchiveMountCount(), (size_t)1);
    const auto duplicate = fl::hle::SceFiosArchiveMount(
        nullptr, &out2, "/app0/data.psarc", "/in_archive", nullptr, 0, nullptr);
    CHECK(duplicate > 0);
    CHECK_EQ(fl::hle::Fios2OpWait(duplicate), 0);
    CHECK(out2 > 0 && out2 != out);
    const auto unmount = fl::hle::SceFiosArchiveUnmount(nullptr, out);
    CHECK(unmount > 0);
    CHECK_EQ(fl::hle::Fios2OpWait(unmount), 0);
    CHECK_EQ(fl::hle::Fios2GetMount().ArchiveMountCount(), (size_t)1);
    const auto stale = fl::hle::SceFiosArchiveUnmount(nullptr, out);
    CHECK(stale > 0);
    CHECK(fl::hle::Fios2OpWait(stale) < 0);
    const auto last = fl::hle::SceFiosArchiveUnmount(nullptr, out2);
    CHECK(last > 0);
    CHECK_EQ(fl::hle::Fios2OpWait(last), 0);
    CHECK(!fl::hle::Fios2GetMount().Exists("/in_archive/dialogue/splash_america.wem"));
    CHECK_EQ(fl::hle::Fios2GetMount().ArchiveMountCount(), (size_t)0);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fl::hle::Fios2ResetForTest();
}
