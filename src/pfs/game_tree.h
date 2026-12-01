#pragma once
#include <memory>
#include <string>

#include "pkg/blob_source.h"
#include "pfs/pfs_volume.h"

namespace fl::pfs {

// Opens the game-tree PFS - the filesystem whose tree is rooted at
// "uroot" (docs/formats.md) - from either image shape the tooling
// produces:
//   - a bare PFSC container (what flpkg extraction writes as
//     pfs_image.dat), or
//   - a decrypted outer PFS image carrying uroot/pfs_image.dat.
// Detection is by the "PFSC" magic. The returned volume owns its whole
// source chain (file source -> optional outer -> PfscReader), so no
// intermediate pfs_image.dat copy has to exist on disk. `err` must be
// non-null; it receives the first failure's message.
std::unique_ptr<PfsVolume> OpenGameTree(std::shared_ptr<const fl::pkg::BlobSource> src,
                                        std::string* err);

}  // namespace fl::pfs
