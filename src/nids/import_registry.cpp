#include "nids/import_registry.h"

namespace fl::nids {

void Registry::Register(const ImportKey& key, StubFn fn) { stubs_[key] = fn; }

StubFn Registry::Resolve(const ImportKey& key) const {
    auto it = stubs_.find(key);
    return it == stubs_.end() ? nullptr : it->second;
}

std::vector<ImportKey> Registry::Registered() const {
    std::vector<ImportKey> out;
    out.reserve(stubs_.size());
    for (const auto& [key, fn] : stubs_) {
        (void)fn;
        out.push_back(key);
    }
    return out;
}

size_t Registry::Count() const { return stubs_.size(); }

}  // namespace fl::nids
