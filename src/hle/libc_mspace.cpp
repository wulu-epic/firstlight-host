#include "hle/libc_mspace.h"


#include "base/log.h"
#include "base/sysv.h"
#include "hle/mspace.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {
// L122: the engine's most recently used mspace (for the boot probe).
void* g_engineMspace = nullptr;


// sceLibcMspaceCreate(name, base, size, opt) -> mspace handle.  (Call-site
// verified: the real eboot passes (name, region base, region size, NULL),
// then uses the return as the handle of every later mspace call.)
void* FL_SYSV_ABI MsCreate(const char* name, void* base, size_t size, void* opt) {
    (void)name;
    (void)opt;
    void* h = CreateMspace(base, size);
    if (h == nullptr) {
        FL_LOG("fl: sceLibcMspaceCreate FAIL name=%s base=%p size=0x%llx",
               name != nullptr ? name : "(null)", base,
               static_cast<unsigned long long>(size));
    }
    return h;
}

int32_t FL_SYSV_ABI MsDestroy(void* mspace) {
    delete LookupMspace(mspace);
    return 0;
}

// sceLibcMspaceMemalign(mspace, alignment, size) — call-site verified.
void* FL_SYSV_ABI MsMemalign(void* mspace, size_t alignment, size_t size) {
    // L122: remember the engine's own mspace so the boot probe can
    // allocate through the same heap (a null mspace = no default here).
    if (mspace != nullptr) g_engineMspace = mspace;
    Mspace* m = LookupMspace(mspace);
    void* p = m == nullptr ? nullptr : m->Memalign(alignment, size);
    if (p == nullptr) {
        FL_LOG("fl: sceLibcMspaceMemalign FAIL mspace=%p align=0x%llx size=0x%llx "
               "capacity=0x%llx inUse=0x%llx largestFree=0x%llx",
               mspace, static_cast<unsigned long long>(alignment),
               static_cast<unsigned long long>(size),
               static_cast<unsigned long long>(m != nullptr ? m->Capacity() : 0),
               static_cast<unsigned long long>(m != nullptr ? m->InUse() : 0),
               static_cast<unsigned long long>(m != nullptr ? m->LargestFree() : 0));
    } else if (size >= (1ull << 20)) {
        FL_LOG("fl: sceLibcMspaceMemalign BIG size=0x%llx -> %p",
               static_cast<unsigned long long>(size), p);
    }
    return p;
}

void FL_SYSV_ABI MsFree(void* mspace, void* ptr) {
    Mspace* m = LookupMspace(mspace);
    if (m != nullptr) m->Free(ptr);
}

// sceLibcMspaceReallocalign(mspace, ptr, alignment, size): realloc that
// honors alignment. ARG ORDER PINNED FROM THE ENGINE'S OWN CALL SITE
// (session 28e): the table-grow helper (guest 0x380fd0 -> PLT 0xa69b30,
// slot 0xe978f0) passes alignment in rdx and size in rcx, and grow sizes
// are (2*cap|1)*8 - never powers of two. The family-name analogy
// (size, alignment) was wrong and every grow returned NULL (the non-pot
// size read as "alignment"), which the engine memset through.
void* FL_SYSV_ABI MsReallocalign(void* mspace, void* ptr, size_t alignment, size_t size) {
    Mspace* m = LookupMspace(mspace);
    void* p = m == nullptr ? nullptr : m->Realign(ptr, size, alignment);
    if (p == nullptr) {
        FL_LOG("fl: sceLibcMspaceReallocalign FAIL mspace=%p ptr=%p align=0x%llx "
               "size=0x%llx",
               mspace, ptr, static_cast<unsigned long long>(alignment),
               static_cast<unsigned long long>(size));
    }
    return p;
}

size_t FL_SYSV_ABI MsMallocUsableSize(void* mspace, void* ptr) {
    Mspace* m = LookupMspace(mspace);
    return m == nullptr ? 0 : m->UsableSize(ptr);
}

}  // namespace

// L122: exported for the boot probe's guest-buffer allocation (the
// anonymous-namespace MsMemalign is not linkable from tools/). A null
// mspace uses the engine's own most-recent mspace.
void* FL_SYSV_ABI MsMemalignExport(void* mspace, size_t alignment,
                                   size_t size) {
    if (mspace == nullptr) mspace = g_engineMspace;
    return MsMemalign(mspace, alignment, size);
}

void InstallLibcMspace(nids::Registry* registry) {
    struct Entry {
        const char* name;
        void* fn;
    };
    const Entry entries[] = {
        {"sceLibcMspaceCreate", reinterpret_cast<void*>(&MsCreate)},
        {"sceLibcMspaceDestroy", reinterpret_cast<void*>(&MsDestroy)},
        {"sceLibcMspaceMemalign", reinterpret_cast<void*>(&MsMemalign)},
        {"sceLibcMspaceFree", reinterpret_cast<void*>(&MsFree)},
        {"sceLibcMspaceReallocalign", reinterpret_cast<void*>(&MsReallocalign)},
        {"sceLibcMspaceMallocUsableSize", reinterpret_cast<void*>(&MsMallocUsableSize)},
    };
    for (const Entry& e : entries) {
        registry->RegisterFn({"libc", "libc", nids::NidValue(e.name)}, e.fn);
    }
}

}  // namespace fl::hle
