#pragma once
// Layered game-root resolution for libSceFios2: the guest's '/'-relative
// paths resolve across mount layers (update layer first, then base), the
// host equivalent of the PS4's merged game tree. Pure host filesystem —
// zero game data required (tests use temp trees).
#include <cstdint>
#include <string>
#include <vector>

namespace fl::hle {

class Fios2Mount {
public:
    // Adds a root directory as a LOWER-priority layer (call top-priority
    // first: an update layer added before the base layer wins).
    bool AddLayer(const std::string& dir);
    bool Empty() const { return layers_.empty(); }

    // Resolves a '/'-relative guest path to an existing host file in the
    // first layer that has it. False + *err for missing paths, empty
    // paths, and any ".." traversal (never escapes the roots).
    bool Resolve(const std::string& relPath, std::string* out, std::string* err) const;
    // File size of the resolved path.
    bool Stat(const std::string& relPath, uint64_t* size, std::string* err) const;
    bool Exists(const std::string& relPath) const;

private:
    std::vector<std::string> layers_;
};

}  // namespace fl::hle
