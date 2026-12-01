#include "libnet.h"

#include "../base/log.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {
thread_local int t_netErrno = 0;
constexpr int kEnosys = 78;  // sceNet ENOSYS - "function not implemented"
}  // namespace

int64_t FL_SYSV_ABI NetErrnoLoc() {
    return reinterpret_cast<int64_t>(&t_netErrno);
}

int64_t FL_SYSV_ABI NetSocket(int64_t namePtr, int64_t domain, int64_t type,
                              int64_t proto) {
    t_netErrno = kEnosys;
    FL_LOG("fl: sceNetSocket name=%llx domain=%lld type=%lld proto=%lld "
           "-> -1 errno=%d",
           static_cast<unsigned long long>(namePtr),
           static_cast<long long>(domain), static_cast<long long>(type),
           static_cast<long long>(proto), kEnosys);
    return -1;
}

void InstallLibnet(nids::Registry* reg) {
    // NIDs are the slot-import records (flinspect --slot): ErrnoLoc slot
    // 0xe97c48, Socket slot 0xe97cc8.  Names are inferred labels.
    uint64_t nid = 0;
    if (nids::NidValueFrom11("HQOwnfMGipQ", &nid)) {
        reg->RegisterFn({"libSceNet", "libSceNet", nid}, &NetErrnoLoc);
    }
    if (nids::NidValueFrom11("Q4qBuN-c0ZM", &nid)) {
        reg->RegisterFn({"libSceNet", "libSceNet", nid}, &NetSocket);
    }
}

}  // namespace fl::hle
