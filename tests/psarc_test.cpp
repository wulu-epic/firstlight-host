// Tests for hle/psarc.h — the PSARC reader (Investigation 13: the splash's
// audio track lives inside art/cache/psarc/english_a.psarc; the engine's
// fios2 open of /in_archive/dialogue/splash_america.wem must resolve to real
// bytes). Format pinned from the shipped archives (english_a/music_b) and
// the PSARC spec (psdevwiki): 32-byte header, 30-byte toc entries
// (16B digest + u32 first-block + u40 size + u40 offset), u16 block-size
// table (0 = stored blksz), zlib or stored blocks, manifest = entry 0.
// Tests build SYNTHETIC archives in memory - zero game data (ADR-005).
#include <cstdint>
#include <string>
#include <vector>

#include "hle/psarc.h"
#include "test_harness.h"

namespace {

using fl::hle::PsarcReader;

constexpr uint32_t kBlksz = 0x10000;

// Wraps raw bytes as a zlib stream using STORED deflate blocks (RFC1950 +
// RFC1951): 2-byte header, [BFINAL/BTYPE + LEN/NLEN + bytes]..., adler32.
// The reader's inflate path must accept this without a zlib dependency.
std::vector<uint8_t> ZlibStored(const std::vector<uint8_t>& raw) {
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
    for (int i = 3; i >= 0; --i)
        out.push_back(static_cast<uint8_t>(((b << 16) | a) >> (8 * i)));
    return out;
}

void PutU16(std::vector<uint8_t>* v, uint16_t x) {
    v->push_back(static_cast<uint8_t>((x >> 8) & 0xff));
    v->push_back(static_cast<uint8_t>(x & 0xff));
}

void PutU32(std::vector<uint8_t>* v, uint32_t x) {
    for (int i = 3; i >= 0; --i) v->push_back(static_cast<uint8_t>((x >> (8 * i)) & 0xff));
}

void PutU40(std::vector<uint8_t>* v, uint64_t x) {
    for (int i = 4; i >= 0; --i) v->push_back(static_cast<uint8_t>((x >> (8 * i)) & 0xff));
}

// Appends a body split into blockLen-sized blocks: u16 compressed size
// (0 = stored) + the payload per block (each a zlib stream when compressed).
void AddBlock(std::vector<uint8_t>* table, std::vector<uint8_t>* data,
              const uint8_t* bytes, size_t n, bool compress, uint32_t blockLen) {
    size_t off = 0;
    do {
        const size_t chunk = std::min<size_t>(blockLen, n - off);
        std::vector<uint8_t> payload;
        if (compress) {
            payload = ZlibStored(std::vector<uint8_t>(bytes + off, bytes + off + chunk));
            PutU16(table, static_cast<uint16_t>(payload.size()));
        } else if (chunk == blockLen) {
            payload.assign(bytes + off, bytes + off + chunk);
            PutU16(table, 0);  // full stored block
        } else {
            payload.assign(bytes + off, bytes + off + chunk);
            PutU16(table, static_cast<uint16_t>(chunk));  // partial tail: actual length
        }
        data->insert(data->end(), payload.begin(), payload.end());
        off += chunk;
    } while (off < n);
}

// Builds a minimal archive: entry 0 = the manifest ('\n'-joined names, the
// shipped shape), entry 1.. = the files. blkszOverride forces multi-block /
// stored paths with small synthetic bodies.
std::vector<uint8_t> BuildPsarc(const std::vector<std::string>& names,
                                const std::vector<std::vector<uint8_t>>& bodies,
                                bool compressBlocks,
                                uint32_t blkszOverride = 0) {
    const uint32_t blksz = blkszOverride != 0 ? blkszOverride : kBlksz;
    const uint32_t nent = static_cast<uint32_t>(names.size() + 1);
    std::string manifest;
    for (size_t i = 0; i < names.size(); ++i) {
        manifest += names[i];
        if (i + 1 < names.size()) manifest += '\n';
    }
    std::vector<std::vector<uint8_t>> bodiesAll;
    bodiesAll.push_back(std::vector<uint8_t>(manifest.begin(), manifest.end()));
    bodiesAll.insert(bodiesAll.end(), bodies.begin(), bodies.end());

    std::vector<uint8_t> entries, table, data;
    // Pass 1: encode every payload into blocks, recording each entry's
    // data-relative offset; absolute offsets need toclen, known only after
    // the table exists (pass 2 patches the entries).
    struct Slot { uint32_t firstBlock; uint64_t size; uint64_t relOffset; };
    std::vector<Slot> slots;
    uint32_t firstBlock = 0;
    for (const auto& body : bodiesAll) {
        slots.push_back({firstBlock, body.size(), data.size()});
        AddBlock(&table, &data, body.data(), body.size(), compressBlocks, blksz);
        firstBlock++;
    }
    const uint32_t toclen = static_cast<uint32_t>(0x20 + bodiesAll.size() * 30 + table.size());
    for (const auto& s : slots) {
        for (int k = 0; k < 16; ++k) entries.push_back(0);
        PutU32(&entries, s.firstBlock);
        PutU40(&entries, s.size);
        PutU40(&entries, toclen + s.relOffset);
    }

    std::vector<uint8_t> out;
    out.insert(out.end(), {'P', 'S', 'A', 'R'});
    PutU32(&out, 0x00010004u);           // version 1.4
    out.insert(out.end(), {'z', 'l', 'i', 'b'});
    PutU32(&out, toclen);
    PutU32(&out, 30);                    // entry size
    PutU32(&out, nent);
    PutU32(&out, blksz);
    PutU32(&out, 3);                     // archive flags (shipped value)
    out.insert(out.end(), entries.begin(), entries.end());
    out.insert(out.end(), table.begin(), table.end());
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

TEST(psarc_reader_parses_synthetic_zlib_archive) {
    const std::vector<uint8_t> blob = BuildPsarc(
        {"/dialogue/splash_america.wem"},
        {{'R', 'I', 'F', 'F', 1, 2, 3, 4}}, true);
    PsarcReader r;
    CHECK(r.Parse(blob.data(), blob.size()));
    CHECK_EQ(r.EntryCount(), 2u);
    size_t idx = 0;
    CHECK(r.FindEntry("/dialogue/splash_america.wem", &idx));
    CHECK_EQ(idx, 1u);
    std::vector<uint8_t> body;
    CHECK(r.ReadEntry(idx, &body));
    CHECK_EQ(body.size(), 8u);
    CHECK_EQ(body[0], 'R');
    CHECK_EQ(body[4], 1);
    CHECK_EQ(body[7], 4);
}

TEST(psarc_reader_stored_blocks_round_trip) {
    // blksz override forces the multi-block path; compress=false exercises
    // the stored (table entry 0) block kind.
    std::vector<uint8_t> body(40, 0xab);
    const std::vector<uint8_t> blob =
        BuildPsarc({"/523696520.wem"}, {body}, false, 16);
    PsarcReader r;
    CHECK(r.Parse(blob.data(), blob.size()));
    size_t idx = 0;
    CHECK(r.FindEntry("/523696520.wem", &idx));
    std::vector<uint8_t> got;
    CHECK(r.ReadEntry(idx, &got));
    CHECK(got == body);
}

TEST(psarc_reader_rejects_truncated_and_wrong_magic) {
    PsarcReader r;
    CHECK(!r.Parse(nullptr, 0));
    const std::vector<uint8_t> blob = BuildPsarc(
        {"/dialogue/x.wem"}, {{'z'}}, true);
    CHECK(!r.Parse(blob.data(), 8));  // header only - no toc
    std::vector<uint8_t> bad = blob;
    bad[0] = 'X';
    CHECK(!r.Parse(bad.data(), bad.size()));
}

TEST(psarc_reader_find_entry_misses_cleanly) {
    const std::vector<uint8_t> blob = BuildPsarc(
        {"/dialogue/splash_america.wem"}, {{'z'}}, true);
    PsarcReader r;
    CHECK(r.Parse(blob.data(), blob.size()));
    size_t idx = 9;
    CHECK(!r.FindEntry("/dialogue/splash_asia.wem", &idx));
    CHECK(!r.FindEntry("", &idx));
}

// The mount-root derivation (Investigation 13): the engine's volume table
// mounts the dialogue archives at /in_archive (their entries carry the
// /dialogue/ subtree) and the numeric-id archives at /in_archive/scrubber.
TEST(psarc_mount_root_derivation_matches_engine_volume_table) {
    CHECK(fl::hle::PsarcMountRootForManifest("/dialogue/splash_america.wem") ==
          "/in_archive");
    CHECK(fl::hle::PsarcMountRootForManifest("/523696520.wem") ==
          "/in_archive/scrubber");
    CHECK(fl::hle::PsarcMountRootForManifest("/other/thing.bin") == "");
    CHECK(fl::hle::PsarcMountRootForManifest("") == "");
}

}  // namespace
