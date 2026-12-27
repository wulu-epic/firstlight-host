// G12-525: the host-side pre-engine boot splash is scaffolding (the
// engine's own splash path is verified). It must be OPT-IN: default-off
// unless the --host-splash flag or FL_HOST_SPLASH=1 is set.
#include "boot_splash.h"
#include "test_harness.h"

#include <cstdlib>
#include <cstring>

TEST(boot_splash_disabled_by_default) {
    _putenv_s("FL_HOST_SPLASH", "");
    CHECK(!fl::boot::HostSplashEnabled(false));
}

TEST(boot_splash_enabled_by_flag) {
    _putenv_s("FL_HOST_SPLASH", "");
    CHECK(fl::boot::HostSplashEnabled(true));
}

TEST(boot_splash_enabled_by_env_one) {
    _putenv_s("FL_HOST_SPLASH", "1");
    CHECK(fl::boot::HostSplashEnabled(false));
}

TEST(boot_splash_env_other_values_do_not_enable) {
    _putenv_s("FL_HOST_SPLASH", "0");
    CHECK(!fl::boot::HostSplashEnabled(false));
    _putenv_s("FL_HOST_SPLASH", "yes");
    CHECK(!fl::boot::HostSplashEnabled(false));
}
