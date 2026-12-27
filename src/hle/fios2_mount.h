#pragma once
// Layered game-root resolution for libSceFios2: the guest's '/'-relative
// paths resolve across mount layers (update layer first, then base), the
// host equivalent of the PS4's merged game tree. Archive mounts (the PSARC
// volumes - Investigation 13) resolve guest paths into a mounted archive's
// entries, extracted to host temp files so the FILE*-based fh layer reads
// real bytes unchanged. Pure host filesystem — zero game data required
// (tests use temp trees and synthetic archives).
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "hle/psarc.h"

namespace fl::hle {

class Fios2Mount {
public:
    // Adds a root directory as a LOWER-priority layer (call top-priority
    // first: an update layer added before the base layer wins).
    bool AddLayer(const std::string& dir);
    bool Empty() const { return layers_.empty(); }

    // Mounts a PSARC archive's contents at a guest path (e.g. '/in_archive').
    // Reads + parses the host file eagerly: a mount either stands on real
    // parsed bytes or fails (never a silent stub - ADR-006).
    // Without a handle, the mount remains available for the registry's lifetime.
    bool AddArchiveMount(const std::string& guestMount,
                         const std::string& hostPsarcPath, std::string* err,
                         int32_t* handle = nullptr) const;
    bool RemoveArchiveMount(int32_t handle) const;
    size_t ArchiveMountCount() const;

    // Resolves a '/'-relative guest path (bare, '/app0/'-prefixed, or an
    // archive-mount path like '/in_archive/dialogue/x.wem') to an existing
    // host file: a layer file, or an archive entry extracted to a temp
    // file. False + *err for missing paths, empty paths, and any ".."
    // traversal (never escapes the roots).
    bool Resolve(const std::string& relPath, std::string* out, std::string* err) const;
    // File size of the resolved path.
    bool Stat(const std::string& relPath, uint64_t* size, std::string* err) const;
    bool Exists(const std::string& relPath) const;

private:
    struct ArchiveMount;
    // Mutexes live in the shared state so Fios2Mount stays copy-assignable
    // (Fios2SetMount's contract): copies share the registry.
    struct ArchiveState {
        std::mutex mutex;
        std::vector<std::shared_ptr<ArchiveMount>> archives;
        uint32_t nextHandle = 1;
        std::mutex extractMutex;
        std::vector<std::pair<std::string, std::string>> extracted;
    };
    // Shared resolution body: a layer hit or an archive-entry extraction.
    bool ResolveImpl(const std::string& relPath, std::string* out,
                     std::string* err) const;

    std::vector<std::string> layers_;
    std::shared_ptr<ArchiveState> archiveState_ = std::make_shared<ArchiveState>();
};

}  // namespace fl::hle
