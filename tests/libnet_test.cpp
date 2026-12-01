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
