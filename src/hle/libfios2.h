#pragma once
// libSceFios2 stubs (P2.7): the game's file layer. ABI facts are pinned
// in hle/fios2_types.h — attr-first calls, 32-bit handles, negative errno
// error family. Registration via InstallLibFios2.
#include <cstdint>

#include "../base/sysv.h"

namespace fl::nids {
class Registry;
}
namespace fl::hle {

// Archive mount family (contracts pinned at guest 0x9f756..0x9f7a3 - see
// libfios2.cpp).  Exported for tests.
int64_t FL_SYSV_ABI SceFiosArchiveGetMountBufferSize(void* params);
int32_t FL_SYSV_ABI SceFiosArchiveMount(void* out, const char* mountPath,
                                        const char* archivePath, void* buffer,
                                        int64_t p8, int64_t p9, void* params);
int32_t FL_SYSV_ABI SceFiosArchiveUnmount(void* a, void* b);

void InstallLibFios2(fl::nids::Registry* reg);

}  // namespace fl::hle
