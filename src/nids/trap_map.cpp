#include "nids/trap_map.h"

#include <array>
#include <cstdio>
#include <utility>

#include "base/sysv.h"
#include "host/tp.h"
#include "nids/nid_db.h"
#include "nids/nid_derive.h"

#include <cstdlib>

namespace fl::nids {

TrapMap* TrapMap::live_ = nullptr;

namespace {

// One trap stub per slot; the game's six register arguments arrive as
// parameters and are forwarded to the log unchanged. (SysV is
// caller-cleanup, so a stub with any parameter list is safe under any
// real signature.) The guest return address and the first two FP
// registers are captured before anything else can clobber them.
template <size_t N>
uint64_t FL_SYSV_ABI TrapFn(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                            uint64_t a5, uint64_t a6) {
#if defined(__clang__) || defined(__GNUC__)
    const uint64_t ret = reinterpret_cast<uint64_t>(__builtin_return_address(0));
    uint64_t xa = 0;
    uint64_t xb = 0;
    asm volatile("movq %%xmm0, %0" : "=r"(xa));
    asm volatile("movq %%xmm1, %0" : "=r"(xb));
#else
    const uint64_t ret = 0;  // capability-limited toolchain (ADR-003)
    const uint64_t xa = 0;
    const uint64_t xb = 0;
#endif
    return TrapMap::Record(N, ret, xa, xb, a1, a2, a3, a4, a5, a6);
}

template <size_t... I>
auto MakeTraps(std::index_sequence<I...>) {
    return std::array<StubFn, sizeof...(I)>{reinterpret_cast<StubFn>(&TrapFn<I>)...};
}

const auto kTrapFns = MakeTraps(std::make_index_sequence<TrapMap::kCapacity>{});

}  // namespace

TrapMap::PreRecordHook TrapMap::preRecordHook_ = nullptr;


void TrapMap::SetPreRecordHook(PreRecordHook hook) { preRecordHook_ = hook; }

StubFn TrapMap::Assign(const ImportKey& key) {
    for (size_t i = 0; i < used_; ++i) {
        if (contexts_[i].key == key) return kTrapFns[i];
    }
    if (used_ >= kCapacity) return nullptr;
    contexts_[used_] = Context{key, 0};
    live_ = this;
    // G7-54 probe (revert with investigation 10): assign-time log so a
    // crash inside a trap call can be mapped slot -> NID by slot index.
    if (std::getenv("FL_TRAP_ASSIGN") != nullptr) {
        const std::string nid = NidString11(key.nid);
        const char* name = NidDb::FindName(nid);
        std::fprintf(stderr, "[trap-assign] %zu: %s#%s#%s %s\n", used_,
                     key.module.c_str(), key.library.c_str(), nid.c_str(),
                     name != nullptr ? name : "?");
        std::fflush(stderr);
    }
    return kTrapFns[used_++];
}

uint64_t TrapMap::Record(uint64_t id, uint64_t ret, uint64_t xa, uint64_t xb,
                         uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                         uint64_t a5, uint64_t a6) {
    if (live_ == nullptr || id >= live_->used_) return 0xFFFFFFFFull;
    Context& c = live_->contexts_[id];
    if (preRecordHook_ != nullptr) preRecordHook_(c.key.module.c_str());
    c.count += 1;
    // ADR-013 discipline: a trap fires on a GUEST thread whose fsbase
    // points at the guest TCB; the CRT below (std::string, fprintf's
    // locale/TLS reads) needs the host thread pointer. Without this the
    // first trap call on a fresh guest thread crashes inside MSVCP140
    // (g8_pw3: write to 0x3EFFFFFFFF inside NidString11's std machinery).
    fl::host::EnsureThreadPointer();
    const std::string nid = NidString11(c.key.nid);
    const char* name = NidDb::FindName(nid);
    std::fprintf(stderr,
                 "[trap] %s#%s#%s%s%s%s ret=%016llx xmm0=%016llx xmm1=%016llx "
                 "args=%016llx %016llx %016llx %016llx %016llx %016llx\n",
                 c.key.module.c_str(), c.key.library.c_str(), nid.c_str(),
                 name != nullptr ? " (" : "", name != nullptr ? name : "",
                 name != nullptr ? ")" : "",
                 static_cast<unsigned long long>(ret),
                 static_cast<unsigned long long>(xa),
                 static_cast<unsigned long long>(xb),
                 static_cast<unsigned long long>(a1),
                 static_cast<unsigned long long>(a2),
                 static_cast<unsigned long long>(a3),
                 static_cast<unsigned long long>(a4),
                 static_cast<unsigned long long>(a5),
                 static_cast<unsigned long long>(a6));
    return 0xFFFFFFFFull;  // documented generic failure: the log identifies
}

void TrapMap::LogAll() const {
    for (size_t i = 0; i < used_; ++i) {
        const std::string nid = NidString11(contexts_[i].key.nid);
        const char* name = NidDb::FindName(nid);
        std::fprintf(stderr, "  trap %2zu: %s (%s) %s/%s count=%llu\n", i,
                     nid.c_str(), name != nullptr ? name : "?",
                     contexts_[i].key.module.c_str(),
                     contexts_[i].key.library.c_str(),
                     static_cast<unsigned long long>(contexts_[i].count));
    }
}

}  // namespace fl::nids
