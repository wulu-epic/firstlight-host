// P2.9 tests: documented-error service stubs (generated table) and the
// shape-verified small services.
#include "hle/service_error_data.h"
#include "hle/service_error_stubs.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "test_harness.h"

namespace {

template <typename T>
T As(fl::nids::StubFn f) {
    return reinterpret_cast<T>(f);
}

struct SvcFixture {
    fl::nids::Registry reg;
    SvcFixture() {
        fl::hle::InstallServiceErrorStubs(&reg);
        fl::hle::InstallSmallServices(&reg);
    }
    fl::nids::StubFn Fn(const char* mod, const char* lib, const char* n) {
        return reg.Resolve({mod, lib, fl::nids::NidValue(n)});
    }
};

}  // namespace

TEST(service_error_stubs_cover_generated_table) {
    SvcFixture f;
    for (int i = 0; i < fl::hle::kServiceStubCount; ++i) {
        const auto& e = fl::hle::kServiceStubs[i];
        fl::nids::StubFn fn = f.Fn(e.module, e.library, e.name);
        CHECK(fn != nullptr);
        // The stub returns exactly its documented error code.
        using RetFn = uint64_t(FL_SYSV_ABI*)();
        CHECK_EQ(As<RetFn>(fn)(), static_cast<uint64_t>(static_cast<uint32_t>(e.code)));
    }
}

TEST(small_services_behave) {
    SvcFixture f;
    using InitFn = int32_t(FL_SYSV_ABI*)(void*);
    using GetInitialFn = int32_t(FL_SYSV_ABI*)(int32_t*);
    using ParamIntFn = int32_t(FL_SYSV_ABI*)(int32_t, int32_t*);
    using LoadFn = int32_t(FL_SYSV_ABI*)(int32_t);
    using VoidFn = int32_t(FL_SYSV_ABI*)();
    auto init = As<InitFn>(f.Fn("libSceUserService", "libSceUserService",
                                "sceUserServiceInitialize"));
    auto getInitial = As<GetInitialFn>(f.Fn("libSceUserService", "libSceUserService",
                                            "sceUserServiceGetInitialUser"));
    auto paramInt = As<ParamIntFn>(f.Fn("libSceSystemService", "libSceSystemService",
                                       "sceSystemServiceParamGetInt"));
    auto load = As<LoadFn>(f.Fn("libSceSysmodule", "libSceSysmodule",
                                "sceSysmoduleLoadModule"));
    auto hideSplash = As<VoidFn>(f.Fn("libSceSystemService", "libSceSystemService",
                                      "sceSystemServiceHideSplashScreen"));
    CHECK(init != nullptr);
    CHECK_EQ(init(nullptr), 0);
    int32_t user = 0;
    CHECK_EQ(getInitial(&user), 0);
    CHECK_EQ(user, 1);  // the port's single local user
    int32_t value = -1;
    CHECK_EQ(paramInt(1, &value), 0);  // language
    CHECK_EQ(value, 1);
    CHECK_EQ(paramInt(999, &value), 0);
    CHECK_EQ(value, 0);
    CHECK_EQ(load(7), 0);       // modules always "loaded" in HLE
    CHECK_EQ(hideSplash(), 0);
}

TEST(unverified_shapes_stay_unregistered) {
    // Out-struct shapes not verified -> trap-stub evidence, not guesses.
    SvcFixture f;
    CHECK(f.Fn("libSceRtc", "libSceRtc", "sceRtcGetTime_t") == nullptr);
    CHECK(f.Fn("libSceRtc", "libSceRtc", "sceRtcSetTick") == nullptr);
    CHECK(f.Fn("libSceSystemService", "libSceSystemService",
               "sceSystemServiceGetStatus") == nullptr);
    CHECK(f.Fn("libSceUserService", "libSceUserService",
               "sceUserServiceGetLoginUserIdList") == nullptr);
}
