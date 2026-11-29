#include "nids/nid_db.h"

#include <mutex>
#include <string>
#include <unordered_map>

#include "nids/nid_derive.h"
#include "nids/nid_names_data.h"

namespace fl::nids {
namespace {

const std::unordered_map<std::string, const char*>& Table() {
    static const auto* table = [] {
        auto* m = new std::unordered_map<std::string, const char*>();
        m->reserve(kNidNameCount);
        for (size_t i = 0; i < kNidNameCount; ++i) {
            m->emplace(DeriveNid(kNidNames[i]), kNidNames[i]);
        }
        return m;
    }();
    return *table;
}

}  // namespace

const char* NidDb::FindName(std::string_view nid) {
    const auto& t = Table();
    const auto it = t.find(std::string(nid));
    return it == t.end() ? nullptr : it->second;
}

size_t NidDb::Size() {
    return Table().size();
}

}  // namespace fl::nids
