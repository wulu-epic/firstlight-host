#include "hle/fios2_mount.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>

namespace fl::hle {

struct Fios2Mount::ArchiveMount {
    std::string mount;   // '/in_archive' - leading '/', no trailing '/'
    std::shared_ptr<const std::vector<uint8_t>> bytes;
    PsarcReader reader;
    std::string origin;  // host psarc path (diagnostics)
    bool persistent = false;
    std::vector<int32_t> handles;
};

namespace {

namespace fs = std::filesystem;

// Guest paths are '/'-relative; accepted forms (observed at the target's
// open call sites): a bare layer-relative path, the PS4 app-root convention
// ('/app0/<rel>', 'app0:/<rel>'), and the absolute archive namespace
// ('/in_archive/dialogue/x.wem' - the PSARC volume mounts, Investigation
// 13). Rejects empty paths and any parent traversal.
bool Normalize(const std::string& in, std::string* rel) {
    std::string p = in;
    if (p.rfind("/app0/", 0) == 0) p = p.substr(6);
    else if (p.rfind("app0:/", 0) == 0) p = p.substr(6);
    else if (!p.empty() && p[0] == '/') p = p.substr(1);  // archive namespace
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

std::string Basename(const std::string& path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

}  // namespace

bool Fios2Mount::AddLayer(const std::string& dir) {
    std::error_code ec;
    if (!fs::is_directory(fs::path(dir), ec)) return false;
    layers_.push_back(dir);
    return true;
}

bool Fios2Mount::AddArchiveMount(const std::string& guestMount,
                                 const std::string& hostPsarcPath, std::string* err,
                                 int32_t* handle) const {
    if (guestMount.empty() || guestMount[0] != '/') {
        if (err != nullptr) *err = "fios2: archive mount must be an absolute "
                                   "guest path: '" +
                                   guestMount + "'";
        return false;
    }
    // G12-245: nested mount roots are legal (the engine's own volume table
    // derives '/in_archive/scrubber' for the numeric-id scrubber wems -
    // PsarcMountRootForManifest). The old no-inner-slash rule rejected
    // exactly the mounts the derivation produces, so no music psarc could
    // ever mount (G12-244: music_a/music_b both rejected).
    std::ifstream f(hostPsarcPath, std::ios::binary);
    if (!f) {
        if (err != nullptr) *err = "fios2: archive unreadable: '" + hostPsarcPath + "'";
        return false;
    }
    f.seekg(0, std::ios::end);
    const std::streamoff sz = f.tellg();
    if (sz <= 0) {
        if (err != nullptr) *err = "fios2: archive empty: '" + hostPsarcPath + "'";
        return false;
    }
    f.seekg(0, std::ios::beg);
    auto bytes = std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(sz));
    f.read(reinterpret_cast<char*>(bytes->data()), sz);
    if (static_cast<size_t>(f.gcount()) != bytes->size()) {
        if (err != nullptr) *err = "fios2: archive short read: '" + hostPsarcPath + "'";
        return false;
    }
    auto mount = std::make_shared<ArchiveMount>();
    mount->mount = guestMount;
    mount->origin = hostPsarcPath;
    if (!mount->reader.Parse(bytes->data(), bytes->size())) {
        if (err != nullptr) *err = "fios2: archive parse failed: '" + hostPsarcPath + "'";
        return false;
    }
    mount->bytes = std::move(bytes);
    auto* st = archiveState_.get();
    std::lock_guard lock(st->mutex);
    // A remount of the same file at the same mount point is
    // idempotent success, not a failure: the archive-ops kick-spawn
    // worker can race the game's synchronous mount of the same psarc
    // (G12-333: the 115-byte english_b_p cache archive mounted on the
    // worker thread, then the engine's sync mount -> the old
    // "already mounted" rejection stalled the title loop - the
    // engine waits for the mount that "failed"). Distinct origins
    // coexist at one mount point (the multi-archive entry search
    // below; G12-332: music_a + music_b + the english pair all at
    // /in_archive).
    const auto existing = std::find_if(st->archives.begin(), st->archives.end(),
        [&](const auto& archive) {
            return archive->mount == guestMount && archive->origin == hostPsarcPath;
        });
    if (existing != st->archives.end()) mount = *existing;
    if (handle != nullptr) {
        if (st->nextHandle > INT32_MAX) {
            if (err != nullptr) *err = "fios2: archive handle table exhausted";
            return false;
        }
        mount->handles.push_back(static_cast<int32_t>(st->nextHandle++));
        *handle = mount->handles.back();
    } else {
        mount->persistent = true;
    }
    if (existing == st->archives.end()) st->archives.push_back(std::move(mount));
    return true;
}

bool Fios2Mount::RemoveArchiveMount(int32_t handle) const {
    auto* st = archiveState_.get();
    std::lock_guard lock(st->mutex);
    for (auto archive = st->archives.begin(); archive != st->archives.end(); ++archive) {
        auto& handles = (*archive)->handles;
        const auto match = std::find(handles.begin(), handles.end(), handle);
        if (match == handles.end()) continue;
        handles.erase(match);
        if (handles.empty() && !(*archive)->persistent) st->archives.erase(archive);
        return true;
    }
    return false;
}

size_t Fios2Mount::ArchiveMountCount() const {
    auto* st = archiveState_.get();
    std::lock_guard lock(st->mutex);
    return st->archives.size();
}

// Extracts an archive entry to a per-(mount, entry) temp file once and
// returns the cached path: the FILE*-based fh layer then reads real bytes
// unchanged (seek/pread/getsize all correct).
bool Fios2Mount::ResolveImpl(const std::string& relPath, std::string* out,
                             std::string* err) const {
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
    // Archive mounts: the guest path must be '<mount>/<entry>' where the
    // entry name (with its leading '/') matches the archive's manifest.
    auto* st = archiveState_.get();
    std::shared_ptr<const ArchiveMount> hit;
    size_t idx = 0;
    std::string entryName;
    {
        std::lock_guard lock(st->mutex);
        for (const auto& a : st->archives) {
            if (relPath.size() > a->mount.size() + 1 &&
                relPath.compare(0, a->mount.size(), a->mount) == 0 &&
                relPath[a->mount.size()] == '/') {
                const std::string candidate = relPath.substr(a->mount.size());
                size_t candidateIndex = 0;
                if (a->reader.FindEntry(candidate, &candidateIndex) &&
                    (!hit || a->mount.size() > hit->mount.size())) {
                    hit = a;
                    idx = candidateIndex;
                    entryName = candidate;
                }
            }
        }
    }
    if (hit != nullptr) {
        // The cache key includes the archive's origin: distinct
        // archives coexist at one mount point, so the same
        // (mount, entry) pair from a different origin must not serve
        // the other archive's extracted bytes.
        const std::string cacheKey =
            hit->origin + hit->mount + entryName;
        {
            std::lock_guard lock(st->extractMutex);
            for (const auto& [k, v] : st->extracted) {
                if (k == cacheKey) {
                    if (out != nullptr) *out = v;
                    return true;
                }
            }
        }
        std::vector<uint8_t> body;
        if (!hit->reader.ReadEntry(idx, &body)) {
            if (err != nullptr)
                *err = "fios2: archive entry read failed: '" + hit->origin + "': " + entryName;
            return false;
        }
        const fs::path dir = fs::temp_directory_path() / "firstlight_psarc";
        std::error_code ec;
        fs::create_directories(dir, ec);
        const fs::path path =
            dir / (std::to_string(std::hash<std::string>{}(cacheKey)) + "_" + Basename(entryName));
        {
            std::ofstream f(path, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char*>(body.data()),
                    static_cast<std::streamsize>(body.size()));
            if (!f) {
                if (err != nullptr)
                    *err = "fios2: archive extract failed: '" + path.string() + "'";
                return false;
            }
        }
        std::lock_guard lock(st->extractMutex);
        st->extracted.emplace_back(cacheKey, path.string());
        if (out != nullptr) *out = path.string();
        return true;
    }
    if (err != nullptr) *err = "fios2: not found in any mount layer: '" + relPath + "'";
    return false;
}

bool Fios2Mount::Resolve(const std::string& relPath, std::string* out,
                         std::string* err) const {
    return ResolveImpl(relPath, out, err);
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
