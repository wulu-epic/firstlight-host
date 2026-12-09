#include "libnet.h"

#include <cstdio>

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

// G7-52 (revert with investigation 9): sceNetTerm returning the generic -1
// sent the engine's wwsPlatform error translator into its fatal "Unknown
// error -1" path, which cascaded through the EH unwind into the crash.
// Teardown of a stack that was never started is an honest success.
int64_t FL_SYSV_ABI NetTerm() {
    FL_LOG("fl: sceNetTerm");
    return 0;
}

// int sceNetInetNtop(int af, const void* src, char* dst, size_t size):
// pure address formatting; implement for AF_INET (2) and AF_INET6
// (28 on the BSD family the guest uses).  Returns dst on success,
// 0 (NULL) on failure - the honest contract.
int64_t FL_SYSV_ABI NetInetNtop(int64_t af, int64_t srcPtr, int64_t dstPtr,
                                int64_t size) {
    const auto* src = reinterpret_cast<const uint8_t*>(srcPtr);
    auto* dst = reinterpret_cast<char*>(dstPtr);
    if (src == nullptr || dst == nullptr || size < 1) return 0;
    char tmp[64] = {};
    size_t n = 0;
    if (af == 2) {
        if (size < 16) return 0;
        n = static_cast<size_t>(
            std::snprintf(tmp, sizeof tmp, "%u.%u.%u.%u", src[0], src[1],
                          src[2], src[3]));
    } else if (af == 28) {
        if (size < 46) return 0;
        // RFC 5952-ish: hex groups, one zero-run compressed.
        uint16_t g[8];
        for (int i = 0; i < 8; ++i)
            g[i] = static_cast<uint16_t>((src[2 * i] << 8) | src[2 * i + 1]);
        int best = -1, bestLen = 0, cur = -1, curLen = 0;
        for (int i = 0; i < 8; ++i) {
            if (g[i] == 0) {
                if (cur < 0) cur = i;
                ++curLen;
                if (curLen > bestLen) {
                    bestLen = curLen;
                    best = cur;
                }
            } else {
                cur = -1;
                curLen = 0;
            }
        }
        n = 0;
        for (int i = 0; i < 8; ++i) {
            if (best > 0 && i == best) {
                n += static_cast<size_t>(
                    std::snprintf(tmp + n, sizeof tmp - n, ":"));
                i += bestLen - 1;
                if (best + bestLen == 8 &&
                    n + 1 < sizeof tmp)
                    tmp[n++] = ':';
                continue;
            }
            n += static_cast<size_t>(
                std::snprintf(tmp + n, sizeof tmp - n, i == 0 ? "%x" : ":%x",
                              g[i]));
        }
    } else {
        return 0;
    }
    if (n == 0 || n >= static_cast<size_t>(size)) return 0;
    for (size_t i = 0; i <= n; ++i) dst[i] = tmp[i];
    return dstPtr;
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
    // G7-52: teardown and address formatting - the worklist NIDs.
    if (nids::NidValueFrom11("cTGkc6-TBlI", &nid)) {
        reg->RegisterFn({"libSceNet", "libSceNet", nid}, &NetTerm);
    }
    if (nids::NidValueFrom11("9vA2aW+CHuA", &nid)) {
        reg->RegisterFn({"libSceNet", "libSceNet", nid}, &NetInetNtop);
    }
}

}  // namespace fl::hle
