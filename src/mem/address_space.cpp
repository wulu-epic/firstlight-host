#include "mem/address_space.h"

#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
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

uint8_t* AllocHost(uint64_t size, Prot prot) {
#ifdef _WIN32
    const DWORD flProtect =
        prot == Prot::ReadWriteExecute ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE;
    return static_cast<uint8_t*>(
        VirtualAlloc(nullptr, static_cast<SIZE_T>(size), MEM_COMMIT | MEM_RESERVE, flProtect));
#else
    int p = PROT_READ | PROT_WRITE;
    if (prot == Prot::ReadWriteExecute) p |= PROT_EXEC;
    void* p2 = mmap(nullptr, static_cast<size_t>(size), p, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p2 == MAP_FAILED ? nullptr : static_cast<uint8_t*>(p2);
#endif
}

void FreeHost(uint8_t* host, uint64_t size) {
#ifdef _WIN32
    (void)size;
    if (host != nullptr) VirtualFree(host, 0, MEM_RELEASE);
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
}

bool AddressSpace::Commit(uint64_t vaddr, uint64_t size, Prot prot) {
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

    uint8_t* host = AllocHost(rounded, prot);
    if (host == nullptr) return false;
    mappings_[vaddr] = Mapping{vaddr, rounded, host};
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

}  // namespace fl::mem
