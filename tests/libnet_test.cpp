#include "hle/libnet.h"

#include "test_harness.h"

using fl::hle::NetErrnoLoc;
using fl::hle::NetSocket;

TEST(net_errno_loc_returns_stable_writable_pointer) {
    const int64_t a = NetErrnoLoc();
    const int64_t b = NetErrnoLoc();
    CHECK_EQ(a, b);
    CHECK(a != 0);
    int* p = reinterpret_cast<int*>(a);
    *p = 42;
    CHECK_EQ(*reinterpret_cast<int*>(NetErrnoLoc()), 42);
    *p = 0;
}

TEST(net_socket_returns_minus_one_and_sets_errno) {
    int* err = reinterpret_cast<int*>(NetErrnoLoc());
    *err = 0;
    CHECK_EQ(static_cast<int>(NetSocket(0x1234, 2, 1, 0)), -1);
    CHECK_EQ(*err, 78);
    *err = 0;
}

TEST(net_term_returns_success) {
    // G7-52: the fatal "Unknown error -1" cascade started at sceNetTerm's
    // generic stub; teardown of a never-started stack is success.
    CHECK_EQ(fl::hle::NetTerm(), 0);
}

TEST(net_inet_ntop_formats_ipv4) {
    const uint8_t addr[4] = {10, 1, 2, 3};
    char dst[64] = {};
    const int64_t rc = fl::hle::NetInetNtop(2, reinterpret_cast<int64_t>(addr),
                                        reinterpret_cast<int64_t>(dst), 64);
    CHECK_EQ(rc, reinterpret_cast<int64_t>(dst));
    CHECK_EQ(std::string_view(dst), "10.1.2.3");
}

TEST(net_inet_ntop_formats_ipv6_with_compression) {
    const uint8_t addr[16] = {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0,
                              0,    0,    0,    0,    0, 0, 0, 1};
    char dst[64] = {};
    const int64_t rc = fl::hle::NetInetNtop(28, reinterpret_cast<int64_t>(addr),
                                        reinterpret_cast<int64_t>(dst), 64);
    CHECK_EQ(rc, reinterpret_cast<int64_t>(dst));
    CHECK_EQ(std::string_view(dst), "2001:db8::1");
}

TEST(net_inet_ntop_rejects_bad_family_and_small_buffer) {
    uint8_t addr[4] = {1, 2, 3, 4};
    char dst[8] = {};
    CHECK_EQ(fl::hle::NetInetNtop(7, reinterpret_cast<int64_t>(addr),
                              reinterpret_cast<int64_t>(dst), 8),
             0);
    CHECK_EQ(fl::hle::NetInetNtop(2, reinterpret_cast<int64_t>(addr),
                              reinterpret_cast<int64_t>(dst), 4),
             0);
}
