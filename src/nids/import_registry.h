#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "base/sysv.h"

namespace fl::nids {

// Orbis library imports are identified by (module, library, NID). The
// registry maps each to a host stub. Game code calls stubs with the SysV
// ABI, hence FL_SYSV_ABI. Resolution is strict: unknown imports return
// nullptr and must be routed to the Worklist (ADR-006: no silent stubs).

using StubFn = void (FL_SYSV_ABI *)();

struct ImportKey {
    std::string module;
    std::string library;
    uint64_t nid = 0;

    bool operator<(const ImportKey& o) const {
        if (module != o.module) return module < o.module;
        if (library != o.library) return library < o.library;
        return nid < o.nid;
    }
    bool operator==(const ImportKey& o) const {
        return module == o.module && library == o.library && nid == o.nid;
    }
};

class Registry {
public:
    void Register(const ImportKey& key, StubFn fn);

    // Registers any FL_SYSV_ABI function under its real signature. The
    // storage cast is the only type punning; call sites keep true types.
    template <typename Fn>
    void RegisterFn(const ImportKey& key, Fn* fn) {
        Register(key, reinterpret_cast<StubFn>(fn));
    }

    StubFn Resolve(const ImportKey& key) const;   // nullptr when unknown
    std::vector<ImportKey> Registered() const;    // sorted, for tooling
    size_t Count() const;

private:
    std::map<ImportKey, StubFn> stubs_;
};

}  // namespace fl::nids
