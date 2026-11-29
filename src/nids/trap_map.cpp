#include "nids/trap_map.h"

#include <array>
#include <cstdio>
#include <utility>

#include "base/sysv.h"
#include "nids/nid_derive.h"

namespace fl::nids {
namespace {

std::string NidToString(uint64_t value) {
    uint8_t h8[8];
    for (int i = 0; i < 8; ++i) h8[i] = static_cast<uint8_t>(value >> (8 * i));
    return EncodeNidString(h8);
}

}  // namespace

TrapMap* TrapMap::live_ = nullptr;

namespace {

// One trap stub per slot; the game's six register arguments arrive as
// parameters and are forwarded to the log unchanged. (SysV is
// caller-cleanup, so a stub with any parameter list is safe under any
// real signature.)
template <size_t N>
uint64_t FL_SYSV_ABI TrapFn(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                            uint64_t a5, uint64_t a6) {
    return TrapMap::Record(N, a1, a2, a3, a4, a5, a6);
}

template <size_t... I>
auto MakeTraps(std::index_sequence<I...>) {
    return std::array<StubFn, sizeof...(I)>{reinterpret_cast<StubFn>(&TrapFn<I>)...};
}

const auto kTrapFns = MakeTraps(std::make_index_sequence<TrapMap::kCapacity>{});

}  // namespace

StubFn TrapMap::Assign(const ImportKey& key) {
    for (size_t i = 0; i < used_; ++i) {
        if (contexts_[i].key == key) return kTrapFns[i];
    }
    if (used_ >= kCapacity) return nullptr;
    contexts_[used_] = Context{key, 0};
    live_ = this;
    return kTrapFns[used_++];
}

uint64_t TrapMap::Record(uint64_t id, uint64_t a1, uint64_t a2, uint64_t a3,
                         uint64_t a4, uint64_t a5, uint64_t a6) {
    if (live_ == nullptr || id >= live_->used_) return 0xFFFFFFFFull;
    Context& c = live_->contexts_[id];
    c.count += 1;
    std::fprintf(stderr,
                 "[trap] %s#%s#%s args=%016llx %016llx %016llx %016llx %016llx %016llx\n",
                 c.key.module.c_str(), c.key.library.c_str(),
                 NidToString(c.key.nid).c_str(), static_cast<unsigned long long>(a1),
                 static_cast<unsigned long long>(a2),
                 static_cast<unsigned long long>(a3),
                 static_cast<unsigned long long>(a4),
                 static_cast<unsigned long long>(a5),
                 static_cast<unsigned long long>(a6));
    return 0xFFFFFFFFull;  // documented generic failure: the log identifies
}

void TrapMap::LogAll() const {
    for (size_t i = 0; i < used_; ++i) {
        std::fprintf(stderr, "  trap %2zu: %s (%s/%s) count=%llu\n", i,
                     NidToString(contexts_[i].key.nid).c_str(),
                     contexts_[i].key.module.c_str(),
                     contexts_[i].key.library.c_str(),
                     static_cast<unsigned long long>(contexts_[i].count));
    }
}

}  // namespace fl::nids
