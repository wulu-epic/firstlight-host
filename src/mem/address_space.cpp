#include "mem/address_space.h"

#include <cstdio>
#include <cstring>
#include <atomic>
#include <set>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <intrin.h>
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace fl::mem {
namespace {

uint64_t PageSize() {
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwPageSize;
#else
    long ps = sysconf(_SC_PAGESIZE);
    return ps > 0 ? static_cast<uint64_t>(ps) : 4096u;
#endif
}

uint64_t RoundUpToPage(uint64_t v) {
    const uint64_t ps = PageSize();
    return (v + ps - 1) / ps * ps;
}

#ifdef _WIN32
constexpr uint64_t kGranule = 0x10000;  // Windows allocation granularity

// E104 probe (revert with investigation 8): when FL_DM_PROBE is set,
// log every machine op whose range intersects the two suspect ranges
// (the fault-time MEM_MAPPED/reserved arena and the free-object class).
static bool DmProbeOn() {
    static int state = -1;
    if (state == -1) {
        char b[8] = {0};
        state = (GetEnvironmentVariableA("FL_DM_PROBE", b, sizeof b) != 0 &&
                 b[0] == '1')
                    ? 1
                    : 0;
    }
    return state == 1;
}
static void DmTrace(const char* op, uint64_t vaddr, uint64_t size) {
    // E109 trace (revert with investigation 8): when FL_DM_TRACE=1,
    // append every machine op to a temp file for harness replay.
    static FILE* tf = nullptr;
    if (tf == nullptr) {
        char b[8] = {0};
        if (GetEnvironmentVariableA("FL_DM_TRACE", b, sizeof b) == 0 ||
            b[0] != '1') {
            tf = reinterpret_cast<FILE*>(1);
            return;
        }
        tf = std::fopen("C:\\Users\\cente\\AppData\\Local\\Temp\\"
                        "g5_dm_trace.txt", "w");
    }
    if (tf == nullptr || tf == reinterpret_cast<FILE*>(1)) return;
    std::fprintf(tf, "%s %llx %llx\n", op, (unsigned long long)vaddr,
                 (unsigned long long)size);
}

static void DmProbe(const char* op, uint64_t vaddr, uint64_t size,
                    const char* detail) {
    if (!DmProbeOn()) return;
    const uint64_t lo = vaddr, hi = vaddr + size;
    const bool r1 = (lo & ~0xFFFFFFFull) <= 0xE62FFFFFFFull &&
                    (hi & ~0xFFFFFFfull) >= 0xE61000000ull;
    const bool r2 =
        lo <= 0xF10000000ull && hi >= 0xF00000000ull;  // 256MB-wide net
    if (r1 || r2) {
        std::fprintf(stderr, "[dm] %s vaddr=%llx size=%llx %s\n", op,
                     (unsigned long long)vaddr, (unsigned long long)size,
                     detail);
        std::fflush(stderr);
    }
}

// Windows model: reserve whole 64KB granules once, commit exact pages
// inside them (page-granular mappings at exact guest vaddrs, including
// adjacent mappings inside one granule).

// G7-48 probe (revert with investigation 9): MEM_PRIVATE pages only
// become MEM_FREE through VirtualFree(MEM_RELEASE), and every call site
// lives in this file - the freed-exec-page crash class (G7-43..45) needs
// the freer's identity. Log every MEM_RELEASE with one return address,
// bounded to 64 events.
void LogFree(const void* p, uint64_t g) {
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) >= 64) return;
    void* ra = _ReturnAddress();
    std::fprintf(stderr,
                 "[mem] FREE granule=0x%llx ptr=%p ra=%p\n",
                 (unsigned long long)g, p, ra);
    std::fflush(stderr);
}

std::set<uint64_t> g_reservedGranules;

bool ReserveGranule(uint64_t g, std::string* err) {
    if (g_reservedGranules.count(g) != 0) return true;
    void* p = VirtualAlloc(reinterpret_cast<void*>(g), kGranule, MEM_RESERVE, PAGE_NOACCESS);
    if (p == nullptr || reinterpret_cast<uint64_t>(p) != g) {
        const DWORD e = GetLastError();
        if (p != nullptr) { LogFree(p, g); VirtualFree(p, 0, MEM_RELEASE); }
        if (err != nullptr) {
            char buf[96];
            std::snprintf(buf, sizeof buf,
                          "ReserveGranule(0x%llx) VirtualAlloc failed winerr=%lu got=%p",
                          static_cast<unsigned long long>(g),
                          static_cast<unsigned long>(e), p);
            *err = buf;
        }
        return false;
    }
    DmTrace("R", g, kGranule);
    DmProbe("granule-reserve", g, kGranule, "");
    g_reservedGranules.insert(g);
    return true;
}

void ReleaseGranules() {
    for (uint64_t g : g_reservedGranules) {
        LogFree(reinterpret_cast<void*>(g), g);
        VirtualFree(reinterpret_cast<void*>(g), 0, MEM_RELEASE);
    }
    g_reservedGranules.clear();
}
#endif

// Host pages AT the guest vaddr (the guest is non-PIE: its code embeds
// absolute addresses). Fails honestly when the address is not mappable
// (e.g. below the platform's minimum address).
uint8_t* AllocHostAt(uint64_t vaddr, uint64_t size, Prot prot, std::string* err) {
#ifdef _WIN32
    // Windows rule (observed winerr=487): MEM_COMMIT must lie within ONE
    // reserved region — a commit spanning several granule reservations
    // fails. Reserve per 64KB granule (adjacent mappings share granules),
    // then commit the range one granule at a time.
    const DWORD flProtect =
        prot == Prot::ReadWriteExecute ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE;
    for (uint64_t g = vaddr & ~(kGranule - 1); g < vaddr + size; g += kGranule) {
        if (!ReserveGranule(g, err)) return nullptr;
    }
    for (uint64_t g = vaddr & ~(kGranule - 1); g < vaddr + size; g += kGranule) {
        const uint64_t lo = g > vaddr ? g : vaddr;
        const uint64_t hi = (g + kGranule) < vaddr + size ? g + kGranule : vaddr + size;
        void* p = VirtualAlloc(reinterpret_cast<void*>(lo), static_cast<SIZE_T>(hi - lo),
                               MEM_COMMIT, flProtect);
        if (p == nullptr || reinterpret_cast<uint64_t>(p) != lo) {
            const DWORD e = GetLastError();
            if (p != nullptr) { LogFree(p, g); VirtualFree(p, 0, MEM_RELEASE); }
            if (err != nullptr) {
                char buf[96];
                std::snprintf(buf, sizeof buf,
                              "MEM_COMMIT(0x%llx,+0x%llx) failed winerr=%lu got=%p",
                              static_cast<unsigned long long>(lo),
                              static_cast<unsigned long long>(hi - lo),
                              static_cast<unsigned long>(e), p);
                *err = buf;
            }
            return nullptr;
        }
    }
    // G7-48: a commit must hand the caller ZEROED pages. Granules are
    // process-lifetime now (the destructor never releases them), so a
    // re-commit over a previously-committed granule would otherwise
    // surface stale bytes - the boot harness re-brings-up into a second
    // AddressSpace after the probe's, and the fresh boot must not read
    // the probe run's leftovers.
    std::memset(reinterpret_cast<void*>(vaddr), 0,
                static_cast<size_t>(size));
    DmTrace("C", vaddr, size);
    DmProbe("commit", vaddr, size,
            prot == Prot::ReadWriteExecute ? "rwx" : "rw");
    return reinterpret_cast<uint8_t*>(vaddr);
#else
    int p = PROT_READ | PROT_WRITE;
    if (prot == Prot::ReadWriteExecute) p |= PROT_EXEC;
    void* p2 = mmap(reinterpret_cast<void*>(vaddr), static_cast<size_t>(size), p,
                    MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p2 == MAP_FAILED || reinterpret_cast<uint64_t>(p2) != vaddr) {
        if (err != nullptr) *err = "mmap MAP_FIXED_NOREPLACE failed";
        return nullptr;
    }
    return static_cast<uint8_t*>(p2);
#endif
}

void FreeHost(uint8_t* host, uint64_t size) {
#ifdef _WIN32
    DmProbe("free(no-op)", reinterpret_cast<uint64_t>(host), size, "");
    (void)host;
    (void)size;  // granules are released in ReleaseGranules()
#else
    if (host != nullptr) munmap(host, static_cast<size_t>(size));
#endif
}

}  // namespace

AddressSpace::~AddressSpace() {
    for (auto& [vaddr, m] : mappings_) {
        (void)vaddr;
        FreeHost(m.host, m.size);
    }
#ifdef _WIN32
    // G7-48 fix: granule reservations are process-lifetime (the granule
    // set is global - Windows cannot reserve overlapping granules), so a
    // destructor must never release them: the boot harness destroys a
    // probe AddressSpace after a full BringUpSelf (the CRT init ran
    // inside it) and then re-brings-up into a second instance. Releasing
    // here freed the other instance's committed pages - zeroed live
    // guest state under live pointers (the torn-pointer / freed-page
    // death family, G7-41..45). The OS reclaims the reservations at
    // process exit.
#endif
}

bool AddressSpace::Commit(uint64_t vaddr, uint64_t size, Prot prot, std::string* err) {
    if (size == 0) return false;
    const uint64_t rounded = RoundUpToPage(size);
    const uint64_t end = vaddr + rounded;
    if (end < vaddr) return false;  // overflow

    // Overlap refusal: the mapping at or after vaddr must start at/after end,
    // and the one before must end at/before vaddr.
    auto next = mappings_.lower_bound(vaddr);
    if (next != mappings_.end() && next->first < end) return false;
    if (next != mappings_.begin()) {
        auto prev = std::prev(next);
        if (prev->second.vaddr + prev->second.size > vaddr) return false;
    }

    uint8_t* host = AllocHostAt(vaddr, rounded, prot, err);
    if (host == nullptr) return false;
    mappings_[vaddr] = Mapping{vaddr, rounded, host, prot};
    total_ += rounded;
    return true;
}

uint8_t* AddressSpace::Translate(uint64_t vaddr) const {
    auto it = mappings_.upper_bound(vaddr);
    if (it == mappings_.begin()) return nullptr;
    --it;
    const Mapping& m = it->second;
    if (vaddr - m.vaddr >= m.size) return nullptr;
    return m.host + (vaddr - m.vaddr);
}

bool AddressSpace::WriteBytes(uint64_t vaddr, std::span<const uint8_t> src) {
    if (src.empty()) return Translate(vaddr) != nullptr;
    auto it = mappings_.upper_bound(vaddr);
    if (it == mappings_.begin()) return false;
    --it;
    const Mapping& m = it->second;
    if (vaddr < m.vaddr) return false;
    const uint64_t off = vaddr - m.vaddr;
    if (off >= m.size) return false;  // past the mapping (would underflow below)
    if (src.size() > m.size - off) return false;  // must fit in one mapping
    std::memcpy(m.host + off, src.data(), src.size());
    return true;
}

uint64_t AddressSpace::Size() const { return total_; }

bool AddressSpace::Protect(uint64_t vaddr, uint64_t size, Prot prot) {
    if (size == 0) return false;
    auto it = mappings_.upper_bound(vaddr);
    if (it == mappings_.begin()) return false;
    --it;
    const Mapping& m = it->second;
    const uint64_t off = vaddr - m.vaddr;
    if (vaddr < m.vaddr || off >= m.size || size > m.size - off) return false;
#ifdef _WIN32
    const DWORD flProtect =
        prot == Prot::ReadWriteExecute ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE;
    DWORD old = 0;
    if (VirtualProtect(m.host + off, static_cast<SIZE_T>(size), flProtect, &old) == 0) {
        return false;
    }
    if (off == 0 && size == m.size) {
        mappings_[it->first].prot = prot;  // whole-mapping granularity (documented)
    }
    return true;
#else
    int p = PROT_READ | PROT_WRITE;
    if (prot == Prot::ReadWriteExecute) p |= PROT_EXEC;
    if (mprotect(m.host + off, static_cast<size_t>(size), p) != 0) return false;
    if (off == 0 && size == m.size) {
        mappings_[it->first].prot = prot;
    }
    return true;
#endif
}

bool AddressSpace::Lookup(uint64_t vaddr, uint64_t* start, uint64_t* size, Prot* prot) const {
    auto it = mappings_.upper_bound(vaddr);
    if (it == mappings_.begin()) return false;
    --it;
    const Mapping& m = it->second;
    if (vaddr - m.vaddr >= m.size) return false;
    if (start != nullptr) *start = m.vaddr;
    if (size != nullptr) *size = m.size;
    if (prot != nullptr) *prot = m.prot;
    return true;
}

}  // namespace fl::mem
