#include "mem/direct_memory.h"

#include <algorithm>

#include "hle/kernel_errors.h"
#include "base/log.h"
#include "mem/address_space.h"

namespace fl::mem {

bool DirectMemory::OverlapsAny(uint64_t offset, uint64_t len) const {
    for (const Block& b : used_) {
        if (offset < b.offset + b.len && b.offset < offset + len) return true;
    }
    return false;
}

uint32_t DirectMemory::Allocate(uint64_t start, uint64_t end, uint64_t len,
                                uint64_t alignment, uint64_t* offset) {
    if (offset == nullptr || len == 0) return hle::kErrorEinval;
    if (alignment == 0 || (alignment & (alignment - 1)) != 0) return hle::kErrorEinval;
    std::lock_guard<std::mutex> lk(m_);
    const uint64_t lo = std::max(start, uint64_t{0});
    const uint64_t hi = std::min(end, poolBytes_);
    if (lo >= hi || len > hi - lo) return hle::kErrorEnomem;
    // First-fit over the used-block gaps, alignment respected.
    uint64_t cursor = (lo + alignment - 1) & ~(alignment - 1);
    std::vector<Block> sorted = used_;
    std::sort(sorted.begin(), sorted.end(),
              [](const Block& a, const Block& b) { return a.offset < b.offset; });
    for (const Block& b : sorted) {
        if (b.offset + b.len <= cursor) continue;
        if (cursor + len <= b.offset) break;  // fits before this block
        cursor = (b.offset + b.len + alignment - 1) & ~(alignment - 1);
    }
    if (cursor + len > hi || cursor + len < cursor) return hle::kErrorEnomem;
    used_.push_back(Block{cursor, len});
    *offset = cursor;
    return 0;
}

uint32_t DirectMemory::Release(uint64_t offset, uint64_t len) {
    if (len == 0) return hle::kErrorEinval;
    std::lock_guard<std::mutex> lk(m_);
    for (size_t i = 0; i < used_.size(); ++i) {
        if (used_[i].offset == offset && used_[i].len == len) {
            used_.erase(used_.begin() + static_cast<long>(i));
            return 0;
        }
    }
    return hle::kErrorEinval;  // must release an exact allocation
}

bool DirectMemory::IsAllocated(uint64_t offset, uint64_t len) const {
    std::lock_guard<std::mutex> lk(m_);
    if (len == 0) return false;
    for (const Block& b : used_) {
        if (offset >= b.offset && offset + len <= b.offset + b.len) return true;
    }
    return false;
}

uint32_t DirectMemory::Map(AddressSpace& as, uint64_t mapBase, void** addr, uint64_t len,
                           uint64_t offset) {
    if (addr == nullptr || len == 0) return hle::kErrorEinval;
    if (!IsAllocated(offset, len)) return hle::kErrorEinval;
    const uint64_t vaddr = mapBase + offset;
    if (vaddr < mapBase) return hle::kErrorEinval;  // overflow
    std::string err;
    if (!as.Commit(vaddr, len, Prot::ReadWrite, &err)) {
        FL_LOG("fl: DirectMemory::Map FAIL vaddr=0x%llx len=0x%llx %s",
               static_cast<unsigned long long>(vaddr),
               static_cast<unsigned long long>(len), err.c_str());
        return hle::kErrorEinval;
    }
    *addr = reinterpret_cast<void*>(vaddr);
    return 0;
}

}  // namespace fl::mem
