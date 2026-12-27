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
int32_t FL_SYSV_ABI SceFiosArchiveGetMountBufferSize(const void* attr, const char* path,
                                                     const void* params);
int32_t FL_SYSV_ABI SceFiosArchiveMount(const void* attr, int32_t* outArchive,
                                        const char* archivePath, const char* mountPath,
                                        void* buffer, int64_t bufferSize, const void* params);
int32_t FL_SYSV_ABI SceFiosArchiveUnmount(const void* attr, int32_t archiveHandle);

void InstallLibFios2(fl::nids::Registry* reg);

}  // namespace fl::hle
