#include "nids/worklist.h"

#include <algorithm>
#include <cstdio>
#include <tuple>

namespace fl::nids {
namespace {

std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

}  // namespace

void Worklist::Record(const ImportKey& key, uint64_t callerRip) {
    Entry& e = entries_[key];
    if (e.hits == 0) {
        e.key = key;
        e.firstRip = callerRip;
    }
    ++e.hits;
    e.lastRip = callerRip;
}

size_t Worklist::Count() const { return entries_.size(); }

std::vector<Worklist::Entry> Worklist::Entries() const {
    std::vector<Entry> out;
    out.reserve(entries_.size());
    for (const auto& [key, e] : entries_) {
        (void)key;
        out.push_back(e);
    }
    return out;
}

bool Worklist::WriteJson(const std::string& path) const {
    std::FILE* f = std::fopen(path.c_str(), "w");
    if (f == nullptr) return false;
    std::fprintf(f, "{\n  \"imports\": [\n");
    bool first = true;
    for (const auto& [key, e] : entries_) {
        (void)key;
        if (!first) std::fprintf(f, ",\n");
        first = false;
        std::fprintf(f,
                     "    {\"module\": \"%s\", \"library\": \"%s\", "
                     "\"nid\": \"0x%llx\", \"hits\": %llu, "
                     "\"first_rip\": \"0x%llx\", \"last_rip\": \"0x%llx\"}",
                     JsonEscape(e.key.module).c_str(), JsonEscape(e.key.library).c_str(),
                     static_cast<unsigned long long>(e.key.nid),
                     static_cast<unsigned long long>(e.hits),
                     static_cast<unsigned long long>(e.firstRip),
                     static_cast<unsigned long long>(e.lastRip));
    }
    std::fprintf(f, "\n  ]\n}\n");
    std::fclose(f);
    return true;
}

bool WriteStaticWorklistJson(const std::string& path,
                             const std::vector<StaticImport>& entries) {
    std::vector<StaticImport> sorted = entries;
    std::sort(sorted.begin(), sorted.end(), [](const StaticImport& a, const StaticImport& b) {
        return std::tie(a.library, a.module, a.nid) < std::tie(b.library, b.module, b.nid);
    });
    std::FILE* f = std::fopen(path.c_str(), "w");
    if (f == nullptr) return false;
    std::fprintf(f, "{\n  \"imports\": [\n");
    for (size_t i = 0; i < sorted.size(); ++i) {
        const auto& e = sorted[i];
        std::fprintf(f,
                     "    {\"module\": \"%s\", \"library\": \"%s\", "
                     "\"name\": \"%s\", \"nid\": \"0x%llx\", \"hits\": 0, "
                     "\"first_rip\": \"0x0\", \"last_rip\": \"0x0\"}%s\n",
                     JsonEscape(e.module).c_str(), JsonEscape(e.library).c_str(),
                     JsonEscape(e.name).c_str(),
                     static_cast<unsigned long long>(e.nid),
                     i + 1 < sorted.size() ? "," : "");
    }
    std::fprintf(f, "  ]\n}\n");
    std::fclose(f);
    return true;
}

}  // namespace fl::nids
