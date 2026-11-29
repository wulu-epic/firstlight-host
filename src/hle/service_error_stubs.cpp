#include "hle/service_error_stubs.h"

#include "hle/service_error_data.h"
#include "nids/nid_derive.h"

namespace fl::hle {

void InstallServiceErrorStubs(fl::nids::Registry* reg) {
    for (int i = 0; i < kServiceStubCount; ++i) {
        const ServiceStubEntry& e = kServiceStubs[i];
        auto fn = ServiceStubFnForCode(e.code);
        if (fn == nullptr) continue;
        reg->RegisterFn({e.module, e.library, nids::NidValue(e.name)}, fn);
    }
}

}  // namespace fl::hle
