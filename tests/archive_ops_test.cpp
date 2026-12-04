// Tests for the archive-op completion plan (Investigation 7, L58-L60):
// the engine's loader machine submits four psarc archive ops
// (/{app0/}art/cache/psarc/{music,english}_{a,b}.psarc) whose async chain
// is dead-ended inside the engine (never dequeued, never completed), so the
// loader's 2->3 cascade never fires and the splash train stays parked at
// state 2. The plan layer decides, per loader slot, whether to deliver the
// ENGINE's own completion (bless+step kick) - gated on the real file being
// resolvable + readable through Fios2Mount (the data-quality gate: never
// fake a completion for data we do not have).
//
// Pure logic, tested against temp trees (no game data needed). The live
// delivery glue (guest-memory reads, counter bumps, the FL_SYSV_ABI kick
// call into the engine) lives in tools/flboot/archive_ops and rides the
// live-image contract (replay-protocol smoke).
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "hle/archive_ops.h"
#include "hle/fios2_mount.h"
#include "test_harness.h"

namespace {

using fl::hle::ArchiveOpAction;
using fl::hle::ArchiveOpSnapshot;
using fl::hle::Fios2Mount;
using fl::hle::PlanArchiveOp;

// Builds a one-layer mount rooted at a temp tree containing the given
// relative files (empty content is enough for the existence gate).
Fios2Mount MakeMount(const std::vector<std::pair<std::string, bool>>& files) {
    Fios2Mount mount;
    static int counter = 0;
    const auto dir = std::filesystem::temp_directory_path() /
                     ("archive_ops_test_" + std::to_string(++counter));
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    for (const auto& [rel, present] : files) {
        if (!present) continue;
        const auto p = dir / rel;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream f(p, std::ios::binary);
        f << "x";
    }
    mount.AddLayer(dir.string());
    return mount;
}

ArchiveOpSnapshot Pending(const char* url, uint64_t item = 0x1234) {
    ArchiveOpSnapshot s{};
    s.item = item;
    s.state = 1;  // in-progress state 1 (L52: 1-4 = stalled in-flight)
    s.result = 0;
    std::snprintf(s.url, sizeof(s.url), "%s", url);
    return s;
}

}  // namespace

TEST(archive_op_rel_path_maps_app0_prefix) {
    std::string rel;
    CHECK(fl::hle::ArchiveOpRelPath("/app0/art/cache/psarc/music_a.psarc", &rel));
    CHECK_EQ(rel, std::string("art/cache/psarc/music_a.psarc"));
    CHECK(fl::hle::ArchiveOpRelPath("art/cache/psarc/music_b.psarc", &rel));
    CHECK_EQ(rel, std::string("art/cache/psarc/music_b.psarc"));
}

TEST(archive_op_rel_path_rejects_empty_and_foreign) {
    std::string rel;
    CHECK(!fl::hle::ArchiveOpRelPath("", &rel));
    CHECK(!fl::hle::ArchiveOpRelPath("/app0/art/movies/x.bsf", &rel));  // not a psarc request
    CHECK(!fl::hle::ArchiveOpRelPath("..\/..\/etc/passwd", &rel));      // traversal hostile
}

TEST(archive_op_plan_empty_slot_skips) {
    ArchiveOpSnapshot s{};  // item == 0
    const Fios2Mount mount;
    const auto a = PlanArchiveOp(2, s, mount);
    CHECK(a.kind == ArchiveOpAction::Kind::SkipEmpty);
}

TEST(archive_op_plan_completed_slot_skips_idempotent) {
    auto s = Pending("/app0/art/cache/psarc/music_a.psarc");
    s.state = 8;  // done (>= 5)
    const Fios2Mount mount;
    const auto a = PlanArchiveOp(0, s, mount);
    CHECK(a.kind == ArchiveOpAction::Kind::SkipDone);
}

TEST(archive_op_plan_completes_when_file_resolves) {
    auto mount = MakeMount({{"art/cache/psarc/music_a.psarc", true}});
    const auto a = PlanArchiveOp(0, Pending("/app0/art/cache/psarc/music_a.psarc"), mount);
    CHECK(a.kind == ArchiveOpAction::Kind::Complete);
    CHECK_EQ(a.relPath, std::string("art/cache/psarc/music_a.psarc"));
    CHECK_EQ(a.slot, 0);
    CHECK_EQ(a.item, 0x1234u);
}

TEST(archive_op_plan_gaps_when_file_missing) {
    auto mount = MakeMount({{"art/cache/psarc/music_a.psarc", true}});
    const auto a = PlanArchiveOp(1, Pending("/app0/art/cache/psarc/english_a.psarc"), mount);
    CHECK(a.kind == ArchiveOpAction::Kind::GapMissing);
}

TEST(archive_op_plan_gaps_on_foreign_url) {
    auto mount = MakeMount({});
    const auto a = PlanArchiveOp(3, Pending("/app0/art/movies/x.bsf"), mount);
    CHECK(a.kind == ArchiveOpAction::Kind::GapBadUrl);
}

TEST(archive_op_plan_all_four_known_ops_resolve_on_planted_tree) {
    // The loader's real four URLs (L58) - pins the mapping end to end.
    auto mount = MakeMount({{"art/cache/psarc/music_a.psarc", true},
                            {"art/cache/psarc/music_b.psarc", true},
                            {"art/cache/psarc/english_a.psarc", true},
                            {"art/cache/psarc/english_b.psarc", true}});
    const char* urls[4] = {"/app0/art/cache/psarc/music_a.psarc",
                           "/app0/art/cache/psarc/music_b.psarc",
                           "/app0/art/cache/psarc/english_a.psarc",
                           "/app0/art/cache/psarc/english_b.psarc"};
    for (int i = 0; i < 4; ++i) {
        const auto a = PlanArchiveOp(i, Pending(urls[i], 0x2000 + i), mount);
        CHECK(a.kind == ArchiveOpAction::Kind::Complete);
    }
}