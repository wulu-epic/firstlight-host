#include "hle/libkernel_memory.h"

#include "base/log.h"
#include "base/sysv.h"
#include "hle/kernel_errors.h"
#include "mem/address_space.h"
#include "mem/direct_memory.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// The HLE owns the guest layout: direct memory maps at kDirectMapBase +
// offset (fixed addresses; the guest is non-PIE), and the PRT apertures
// are real reserved windows above the direct span (see the window
// constants in the header for the L140 base/span rationale).
using fl::hle::kDirectMapBase;
constexpr uint64_t kPrtAperture0 = 0x200000000ull;
constexpr uint64_t kPrtAperture1 = 0x300000000ull;
constexpr uint64_t kPrtApertureSize = 1ull << 30;

mem::DirectMemory& Pool() {
    static mem::DirectMemory pool;
    return pool;
}

mem::AddressSpace& HleAddressSpace() {
    static mem::AddressSpace as;
    return as;
}

mem::AddressSpace& Space() { return HleAddressSpace(); }

uint32_t FL_SYSV_ABI AllocDirect(uint64_t start, uint64_t end, uint64_t len,
                                 uint64_t alignment, int32_t /*memoryType*/,
                                 uint64_t* offset) {
    const uint32_t rc =
        Pool().Allocate(start, end, len, alignment != 0 ? alignment : 0x1000, offset);
    if (rc != 0) {
        FL_LOG("fl: sceKernelAllocateDirectMemory FAIL rc=0x%x start=0x%llx end=0x%llx "
               "len=0x%llx align=0x%llx",
               rc, static_cast<unsigned long long>(start),
               static_cast<unsigned long long>(end), static_cast<unsigned long long>(len),
               static_cast<unsigned long long>(alignment));
    }
    return rc;
}

uint32_t FL_SYSV_ABI ReleaseDirect(uint64_t offset, uint64_t len) {
    return Pool().Release(offset, len);
}

uint32_t FL_SYSV_ABI MapDirect(void** addr, uint64_t len, int32_t prot, int32_t /*flags*/,
                               uint64_t offset, uint64_t /*alignment*/) {
    (void)prot;  // host pages are RW; RWX only where code runs (documented)
    const uint32_t rc = Pool().Map(Space(), kDirectMapBase, addr, len, offset);
    if (rc != 0) {
        FL_LOG("fl: sceKernelMapDirectMemory FAIL rc=0x%x len=0x%llx offset=0x%llx",
               rc, static_cast<unsigned long long>(len),
               static_cast<unsigned long long>(offset));
    }
    return rc;
}

uint64_t FL_SYSV_ABI GetDirectMemorySize() { return Pool().PoolSize(); }

uint32_t FL_SYSV_ABI GetPrtAperture(int32_t id, void** base, uint64_t* size) {
    if (base == nullptr || size == nullptr) return kErrorEinval;
    if (id == 0) {
        *base = reinterpret_cast<void*>(kPrtAperture0);
    } else if (id == 1) {
        *base = reinterpret_cast<void*>(kPrtAperture1);
    } else {
        return kErrorEinval;
    }
    *size = kPrtApertureSize;
    return 0;
}

uint32_t FL_SYSV_ABI Mprotect(const void* addr, uint64_t len, int32_t prot) {
    const uint64_t vaddr = reinterpret_cast<uint64_t>(addr);
    const auto p = (prot & 4) != 0 ? mem::Prot::ReadWriteExecute : mem::Prot::ReadWrite;
    return Space().Protect(vaddr, len, p) ? 0 : kErrorEinval;
}

uint32_t FL_SYSV_ABI QueryMemoryProtection(void* addr, void** start, void** end,
                                           int32_t* prot) {
    uint64_t s = 0, sz = 0;
    mem::Prot p = mem::Prot::ReadWrite;
    if (!Space().Lookup(reinterpret_cast<uint64_t>(addr), &s, &sz, &p)) return kErrorEinval;
    if (start != nullptr) *start = reinterpret_cast<void*>(s);
    if (end != nullptr) *end = reinterpret_cast<void*>(s + sz);
    if (prot != nullptr) *prot = p == mem::Prot::ReadWriteExecute ? 5 : 3;  // R|X / R|W
    return 0;
}

}  // namespace

void InstallLibkernelMemory(fl::nids::Registry* reg) {
    auto r = [reg](const char* name, void* fn) {
        reg->RegisterFn({"libkernel", "libkernel", nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("sceKernelAllocateDirectMemory", &AllocDirect);
    r("sceKernelReleaseDirectMemory", &ReleaseDirect);
    r("sceKernelMapDirectMemory", &MapDirect);
    r("sceKernelGetDirectMemorySize", &GetDirectMemorySize);
    r("sceKernelGetPrtAperture", &GetPrtAperture);
    r("sceKernelMprotect", &Mprotect);
    r("sceKernelQueryMemoryProtection", &QueryMemoryProtection);
}

}  // namespace fl::hle
