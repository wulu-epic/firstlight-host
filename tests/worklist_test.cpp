#include "test_harness.h"

#include <cstdio>
#include <fstream>
#include <sstream>

#include "nids/worklist.h"

TEST(worklist_dedupes_and_counts_hits) {
    fl::nids::Worklist wl;
    fl::nids::ImportKey k{"libSceGnmDriver", "libSceGnmDriver", 0xabcdef};
    wl.Record(k, 0x1000);
    wl.Record(k, 0x2000);
    CHECK_EQ(wl.Count(), 1u);
    auto entries = wl.Entries();
    CHECK_EQ(entries.size(), 1u);
    CHECK_EQ(entries[0].hits, 2u);
    CHECK_EQ(entries[0].firstRip, 0x1000u);
    CHECK_EQ(entries[0].lastRip, 0x2000u);
}

TEST(worklist_writes_json) {
    fl::nids::Worklist wl;
    wl.Record({"libA", "libA", 0xabcdef}, 0x1000);
    wl.Record({"libA", "libA", 0xabcdef}, 0x2000);
    CHECK(wl.WriteJson("worklist_test_out.json"));
    std::ifstream f("worklist_test_out.json");
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string out = ss.str();
    CHECK(out.find("\"nid\": \"0xabcdef\"") != std::string::npos);
    CHECK(out.find("\"hits\": 2") != std::string::npos);
    CHECK(out.find("\"first_rip\": \"0x1000\"") != std::string::npos);
    CHECK(out.find("\"last_rip\": \"0x2000\"") != std::string::npos);
    CHECK(out.find("\"module\": \"libA\"") != std::string::npos);
    std::remove("worklist_test_out.json");
}

TEST(worklist_write_fails_on_bad_path) {
    fl::nids::Worklist wl;
    wl.Record({"libA", "libA", 1}, 0);
    CHECK(!wl.WriteJson("no_such_dir_xyz/out.json"));
}

TEST(worklist_escapes_json_strings) {
    fl::nids::Worklist wl;
    wl.Record({"lib\"A\\B", "lib\"A", 1}, 0);
    CHECK(wl.WriteJson("worklist_test_out.json"));
    std::ifstream f("worklist_test_out.json");
    std::stringstream ss;
    ss << f.rdbuf();
    CHECK(ss.str().find("lib\\\"A\\\\B") != std::string::npos);
    std::remove("worklist_test_out.json");
}

TEST(static_worklist_sorted_and_named) {
    std::vector<fl::nids::StaticImport> es = {
        {"libkernel", "libkernel", "sceKernelUsleep", 14378431295134316502ull},
        {"libc", "libc", "printf", 1392587820116265861ull},
        {"libX", "libX", "", 42},
    };
    CHECK(fl::nids::WriteStaticWorklistJson("worklist_test_out.json", es));
    std::ifstream f("worklist_test_out.json");
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string s = ss.str();
    CHECK(s.find("printf") < s.find("sceKernelUsleep"));  // sorted by library
    CHECK(s.find("\"name\": \"\"") != std::string::npos);  // unnamed kept
    CHECK(s.find("\"hits\": 0") != std::string::npos);
    CHECK(s.find("\"module\": \"libX\"") != std::string::npos);
    std::remove("worklist_test_out.json");
}

TEST(static_worklist_write_fails_on_bad_path) {
    std::vector<fl::nids::StaticImport> es = {{"a", "b", "c", 1}};
    CHECK(!fl::nids::WriteStaticWorklistJson("no_such_dir_xyz/out.json", es));
}
