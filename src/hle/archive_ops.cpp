// Archive-op completion plan - implementation (see archive_ops.h).
// Rule of record (L58): completion = engine's own bless+step kick after our
// data gate passes; gap lines name the missing psarc loudly (a real file we
// cannot resolve is never faked into a completion).
#include "hle/archive_ops.h"

#include <cstring>

namespace fl::hle {

bool ArchiveOpRelPath(const char* url, std::string* out) {
    if (url == nullptr || out == nullptr) return false;
    std::string u(url);
    if (u.empty()) return false;
    const std::string prefix = "/app0/";
    if (u.rfind(prefix, 0) == 0) u = u.substr(prefix.size());
    if (u.empty() || u.find("..") != std::string::npos) return false;
    if (u.front() == '/') u = u.substr(1);
    // Only the psarc backlog is ours to complete (the loader's archive ops).
    if (u.rfind("art/cache/psarc/", 0) != 0) return false;
    if (u.size() <= std::strlen("art/cache/psarc/") + 1) return false;
    if (u.compare(u.size() - 6, 6, ".psarc") != 0) return false;
    *out = u;
    return true;
}

ArchiveOpAction PlanArchiveOp(int slot, const ArchiveOpSnapshot& snap,
                              const Fios2Mount& mount) {
    ArchiveOpAction a;
    a.slot = slot;
    a.item = snap.item;
    if (snap.item == 0) {
        a.kind = ArchiveOpAction::Kind::SkipEmpty;
        return a;
    }
    if (snap.state >= 5) {
        a.kind = ArchiveOpAction::Kind::SkipDone;
        return a;
    }
    std::string rel;
    if (!ArchiveOpRelPath(snap.url, &rel)) {
        a.kind = ArchiveOpAction::Kind::GapBadUrl;
        return a;
    }
    if (!mount.Exists(rel)) {
        a.kind = ArchiveOpAction::Kind::GapMissing;
        return a;
    }
    a.kind = ArchiveOpAction::Kind::Complete;
    a.relPath = rel;
    return a;
}

}  // namespace fl::hle