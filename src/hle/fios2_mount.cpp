#include "hle/fios2_mount.h"

#include <filesystem>

namespace fl::hle {
namespace {

namespace fs = std::filesystem;

// Guest paths are '/'-relative; accept the PS4 app-root convention
// ('/app0/<rel>' and 'app0:/<rel>' address the game data root — the form
// observed at the target's real open call sites). Reject empty paths and
// any parent traversal.
bool Normalize(const std::string& in, std::string* rel) {
    std::string p = in;
    if (p.rfind("/app0/", 0) == 0) p = p.substr(6);
    else if (p.rfind("app0:/", 0) == 0) p = p.substr(6);
    if (p.empty() || p[0] == '/' || p.find('\\') != std::string::npos) return false;
    size_t pos = 0;
    while (pos < p.size()) {
        const size_t next = p.find('/', pos);
        const std::string part = p.substr(pos, next == std::string::npos ? next : next - pos);
        if (part == "..") return false;
        if (next == std::string::npos) break;
        pos = next + 1;
    }
    *rel = p;
    return true;
}

}  // namespace

bool Fios2Mount::AddLayer(const std::string& dir) {
    std::error_code ec;
    if (!fs::is_directory(fs::path(dir), ec)) return false;
    layers_.push_back(dir);
    return true;
}

bool Fios2Mount::Resolve(const std::string& relPath, std::string* out, std::string* err) const {
    std::string rel;
    if (!Normalize(relPath, &rel)) {
        if (err != nullptr) *err = "fios2: unsafe or empty guest path: '" + relPath + "'";
        return false;
    }
    for (const std::string& layer : layers_) {
        const fs::path candidate = fs::path(layer) / fs::path(rel);
        std::error_code ec;
        if (fs::is_regular_file(candidate, ec)) {
            if (out != nullptr) *out = candidate.string();
            return true;
        }
    }
    if (err != nullptr) *err = "fios2: not found in any mount layer: '" + relPath + "'";
    return false;
}

bool Fios2Mount::Stat(const std::string& relPath, uint64_t* size, std::string* err) const {
    std::string resolved;
    if (!Resolve(relPath, &resolved, err)) return false;
    std::error_code ec;
    const uint64_t n = fs::file_size(fs::path(resolved), ec);
    if (ec) {
        if (err != nullptr) *err = "fios2: stat failed: '" + resolved + "': " + ec.message();
        return false;
    }
    if (size != nullptr) *size = n;
    return true;
}

bool Fios2Mount::Exists(const std::string& relPath) const {
    return Resolve(relPath, nullptr, nullptr);
}

}  // namespace fl::hle
