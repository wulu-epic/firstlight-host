#include "hle/service_error_stubs.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <utility>

#include "hle/service_error_data.h"
#include "nids/nid_derive.h"

namespace fl::hle {

namespace {

// G7-52 (revert with investigation 9): the silent service stubs returned
// their error codes invisibly; the wwsPlatform "Unknown error -1" death
// needs the failing service's NAME. One logging thunk per entry (the
// TrapMap pattern): the first two calls of each entry log module/name.
template <int I>
uint64_t FL_SYSV_ABI ServiceLogThunk() {
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) < 64) {
        const ServiceStubEntry& e = kServiceStubs[I];
        std::fprintf(stderr, "fl: service-stub call %s/%s %s\n", e.module,
                     e.library, e.name);
        std::fflush(stderr);
    }
    auto fn = ServiceStubFnForCode(kServiceStubs[I].code);
    return reinterpret_cast<uint64_t (FL_SYSV_ABI*)()>(fn)();
}

template <int... Is>
auto MakeThunks(std::integer_sequence<int, Is...>) {
    return std::array<fl::nids::StubFn, sizeof...(Is)>{
        reinterpret_cast<fl::nids::StubFn>(&ServiceLogThunk<Is>)...};
}

const auto kServiceThunks =
    MakeThunks(std::make_integer_sequence<int, kServiceStubCount>{});

}  // namespace

void InstallServiceErrorStubs(fl::nids::Registry* reg) {
    for (int i = 0; i < kServiceStubCount; ++i) {
        const ServiceStubEntry& e = kServiceStubs[i];
        auto fn = ServiceStubFnForCode(e.code);
        if (fn == nullptr) continue;
        reg->RegisterFn({e.module, e.library, nids::NidValue(e.name)},
                        kServiceThunks[i]);
    }
}

}  // namespace fl::hle
