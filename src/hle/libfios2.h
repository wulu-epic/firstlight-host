#pragma once
// libSceFios2 stubs (P2.7): the game's file layer. ABI facts are pinned
// in hle/fios2_types.h — attr-first calls, 32-bit handles, negative errno
// error family. Registration via InstallLibFios2.
namespace fl::nids {
class Registry;
}
namespace fl::hle {

void InstallLibFios2(fl::nids::Registry* reg);

}  // namespace fl::hle
