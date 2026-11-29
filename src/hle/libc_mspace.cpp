#include "hle/libc_mspace.h"


#include "base/sysv.h"
#include "hle/mspace.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {


// sceLibcMspaceCreate(name, base, size, opt) -> mspace handle.  (Call-site
// verified: the real eboot passes (name, region base, region size, NULL),
// then uses the return as the handle of every later mspace call.)
void* FL_SYSV_ABI MsCreate(const char* name, void* base, size_t size, void* opt) {
    (void)name;
    (void)opt;
    return CreateMspace(base, size);
}

int32_t FL_SYSV_ABI MsDestroy(void* mspace) {
    delete LookupMspace(mspace);
    return 0;
}

// sceLibcMspaceMemalign(mspace, alignment, size) — call-site verified.
void* FL_SYSV_ABI MsMemalign(void* mspace, size_t alignment, size_t size) {
    Mspace* m = LookupMspace(mspace);
    return m == nullptr ? nullptr : m->Memalign(alignment, size);
}

void FL_SYSV_ABI MsFree(void* mspace, void* ptr) {
    Mspace* m = LookupMspace(mspace);
    if (m != nullptr) m->Free(ptr);
}

// sceLibcMspaceReallocalign(mspace, ptr, size, alignment): realloc that
// honors alignment (family naming + dlmalloc mspace convention).
void* FL_SYSV_ABI MsReallocalign(void* mspace, void* ptr, size_t size, size_t alignment) {
    Mspace* m = LookupMspace(mspace);
    return m == nullptr ? nullptr : m->Realign(ptr, size, alignment);
}

size_t FL_SYSV_ABI MsMallocUsableSize(void* mspace, void* ptr) {
    Mspace* m = LookupMspace(mspace);
    return m == nullptr ? 0 : m->UsableSize(ptr);
}

}  // namespace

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
