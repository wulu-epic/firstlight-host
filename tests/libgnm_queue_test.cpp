// Tests for the GNM queue-kick fence executor (libgnm_queue).
#include "hle/libgnm_queue.h"

#include <cstring>

#include "test_harness.h"

namespace {

// Builds one 7-dword fence packet at p (layout per libgnm_queue.h E67:
// d1 holds the 0x500/0x600 selector, d5:d6 the u64 value).
void WriteFence(uint32_t* p, uint64_t addr, uint32_t value, uint32_t selector) {
    p[0] = fl::hle::kPm4FenceHeader;
    p[1] = selector | 0x2F;  // selector | type (live shape: 0x62f)
    p[2] = 0x23000000;       // control
    p[3] = static_cast<uint32_t>(addr);
    p[4] = static_cast<uint32_t>(addr >> 32);
    p[5] = value;
    p[6] = 0;  // value[63:32]
}

}  // namespace

TEST(gnm_fence_executes_write_packet) {
    uint64_t counter = 0;  // 8-byte slot: the engine waits with qword compares
    uint32_t ring[16];
    std::memset(ring, 0, sizeof ring);
    WriteFence(ring, reinterpret_cast<uint64_t>(&counter), 42, 0x600);
    int n = fl::hle::ExecuteFencePackets(ring, ring + 7);
    CHECK_EQ(n, 1);
    CHECK_EQ(counter, 42u);
}

TEST(gnm_fence_32_bit_writes_keep_the_neighbouring_word) {
    alignas(8) uint32_t destination[] = {0, 0xfeedface};
    const auto addr = reinterpret_cast<uint64_t>(destination);
    uint32_t ring[7]{};
    WriteFence(ring, addr, 42, 0x600);
    ring[6] = 0xffffffffu;  // ignored on a 32-bit data selector
    CHECK_EQ(fl::hle::ExecuteFencePackets(ring, ring + 7), 1);
    CHECK_EQ(destination[0], 42u);
    CHECK_EQ(destination[1], 0xfeedfaceu);

    uint32_t eop[] = {
        0xc0044700u, 0x504u, static_cast<uint32_t>(addr),
        0x20000000u | static_cast<uint32_t>(addr >> 32), 7, 0xffffffffu,
    };
    CHECK_EQ(fl::hle::ExecuteFencePackets(eop, eop + 6), 1);
    CHECK_EQ(destination[0], 7u);
    CHECK_EQ(destination[1], 0xfeedfaceu);
}

TEST(gnm_fence_stamps_consumed_packets_idempotent) {
    uint64_t counter = 0;  // 8-byte slot: the engine waits with qword compares
    uint32_t ring[16];
    std::memset(ring, 0, sizeof ring);
    WriteFence(ring, reinterpret_cast<uint64_t>(&counter), 7, 0x500);
    CHECK_EQ(fl::hle::ExecuteFencePackets(ring, ring + 7), 1);
    // A second scan must not re-execute: the header is now the
    // count-preserving IT_NOP (G1: count kept so later stream walks
    // stay aligned).
    CHECK_EQ(ring[0], 0xC0051000u);
    counter = 99;  // prove the second scan does not overwrite it
    CHECK_EQ(fl::hle::ExecuteFencePackets(ring, ring + 7), 0);
    CHECK_EQ(counter, 99u);
}

TEST(gnm_fence_skips_garbage_and_unmapped) {
    uint32_t ring[32];
    std::memset(ring, 0x5A, sizeof ring);  // junk everywhere
    // One header-shaped dword with a BAD d1 selector: must not execute.
    ring[3] = fl::hle::kPm4FenceHeader;
    ring[3 + 1] = 0x1234;  // not 0x500/0x600 in the selector bits
    // One valid-looking packet with an unmapped (low) address: must skip.
    WriteFence(ring + 10, 0x10, 1, 0x600);
    int n = fl::hle::ExecuteFencePackets(ring, ring + 32);
    CHECK_EQ(n, 0);
}

TEST(gnm_fence_skips_misaligned_address) {
    uint64_t counter = 0;  // 8-byte slot: the engine waits with qword compares
    uint32_t ring[16];
    std::memset(ring, 0, sizeof ring);
    WriteFence(ring, reinterpret_cast<uint64_t>(&counter) + 1, 5, 0x600);
    CHECK_EQ(fl::hle::ExecuteFencePackets(ring, ring + 7), 0);
    CHECK_EQ(counter, 0u);
}

TEST(gnm_dingdong_executes_ring_fences) {
    uint64_t counter = 0;  // 8-byte slot: the engine waits with qword compares
    uint32_t ring[16];
    std::memset(ring, 0, sizeof ring);
    WriteFence(ring, reinterpret_cast<uint64_t>(&counter), 21, 0x600);
    // Fake the engine's writer: begin/end/cursor around the packet.
    uint64_t writer[4] = {reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring + 7),
                          reinterpret_cast<uint64_t>(ring + 7), 0};
    fl::hle::SetGnmQueueWriterRuntime(reinterpret_cast<uint64_t>(writer));
    uint64_t ret = fl::hle::GnmDingDong(0, 4, 0x44, 1, 1, 0x50);
    CHECK_EQ(ret, 0u);
    CHECK_EQ(counter, 21u);
    // The count-preserving NOP (G1): the fence header 0xC0054902
    // becomes 0xC0051000 - opcode/tail reset, count kept.
    CHECK_EQ(ring[0], 0xC0051000u);
}

// L133 contract: the kicked queue's own fence-wait must be satisfiable.
// The wait fn (FUN_002388c0) emits its fence into the FRAME cmd-buffer
// writer at *(obj+0x1dca0)+8 (same {begin,end,cursor} triplet as the
// ring writer) targeting the completion table *(kLoadBias+0xF2E0B0) at
// slot *(int*)(obj+0x124); the spin compares table[slot] < *(obj+0x130).
TEST(gnm_dingdong_satisfies_fence_wait_contract) {
    // Full-size fake queue object: the wait fields live at +0x124,
    // +0x130 and the frame-writer pointer at +0x1dca0.
    static uint8_t obj[0x1dd00];
    std::memset(obj, 0, sizeof obj);
    uint64_t table[4] = {0, 0, 0, 0};
    uint64_t tablePtr = reinterpret_cast<uint64_t>(table);
    fl::hle::SetGnmFenceTableCellRuntime(reinterpret_cast<uint64_t>(&tablePtr));

    // Ring writer at obj+0x10 (empty: no packets).
    static uint32_t ring[8];
    std::memset(ring, 0, sizeof ring);
    uint64_t writer[3] = {reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring)};
    std::memcpy(obj + 0x10, writer, sizeof writer);

    // Frame writer (*(obj+0x1dca0) -> writer triplet at ptr+8) with
    // the wait's own emitted fence: table[0] = 9.
    static uint32_t fcb[16];
    std::memset(fcb, 0, sizeof fcb);
    WriteFence(fcb, reinterpret_cast<uint64_t>(&table[0]), 9, 0x600);
    static uint64_t frameObj[4] = {0, 0, 0, 0};
    frameObj[1] = reinterpret_cast<uint64_t>(fcb);
    frameObj[2] = reinterpret_cast<uint64_t>(fcb + 7);
    frameObj[3] = reinterpret_cast<uint64_t>(fcb + 7);
    const uint64_t framePtr = reinterpret_cast<uint64_t>(frameObj);
    std::memcpy(obj + 0x1dca0, &framePtr, sizeof framePtr);

    // Wait fields: slot 0, target 9 (what the wait wrote before spinning).
    const int slot = 0;
    const uint64_t target = 9;
    std::memcpy(obj + 0x124, &slot, sizeof slot);
    std::memcpy(obj + 0x130, &target, sizeof target);

    fl::hle::SetGnmQueueWriterRuntime(reinterpret_cast<uint64_t>(obj) + 0x10);
    fl::hle::GnmDingDong(0, 0, 0, 1, 1, 0x50);
    CHECK_EQ(table[0], 9u);  // the frame writer's fence executed

    // Idempotent: a second kick does not regress the table.
    fl::hle::GnmDingDong(0, 0, 0, 1, 1, 0x50);
    CHECK_EQ(table[0], 9u);
}

// Ring-consumption contract (FUN_0018da50 decode, L137-L138): the
// frame submitter's management ring (+0x1bb0 base, +0x1bc0 cursor,
// capacity +0x1be8) has its counter packets executed, and the GPU
// fetch pointer (**(int**)(obj+0x1ba0)) is advanced mod capacity to
// (written + cap - 8) mod cap - max free headroom, wrap-safe.
TEST(gnm_dingdong_executes_management_ring_and_advances_fetch_ptr) {
    static uint8_t obj[0x1dd00];
    std::memset(obj, 0, sizeof obj);
    uint64_t table[4] = {0, 0, 0, 0};
    uint64_t tablePtr = reinterpret_cast<uint64_t>(table);
    fl::hle::SetGnmFenceTableCellRuntime(reinterpret_cast<uint64_t>(&tablePtr));

    static uint32_t ring[8];
    std::memset(ring, 0, sizeof ring);
    uint64_t writer[3] = {reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring)};
    std::memcpy(obj + 0x10, writer, sizeof writer);

    // Management ring (ring B) holding the wait's emitted fence:
    // table[0] = 9.
    static uint32_t ringB[32];
    std::memset(ringB, 0, sizeof ringB);
    WriteFence(ringB, reinterpret_cast<uint64_t>(&table[0]), 9, 0x600);
    const uint64_t ringBBase = reinterpret_cast<uint64_t>(ringB);
    const uint64_t ringBCur = ringBBase + 7 * 4;
    std::memcpy(obj + 0x1bb0, &ringBBase, sizeof ringBBase);
    std::memcpy(obj + 0x1bc0, &ringBCur, sizeof ringBCur);
    const uint32_t cap = 0x2000;
    std::memcpy(obj + 0x1be8, &cap, sizeof cap);

    // GPU fetch pointer: *(u32*)rpHolder.
    static uint32_t gpuRead = 0;
    const uint64_t rpHolder = reinterpret_cast<uint64_t>(&gpuRead);
    std::memcpy(obj + 0x1ba0, &rpHolder, sizeof rpHolder);

    fl::hle::SetGnmQueueWriterRuntime(reinterpret_cast<uint64_t>(obj) + 0x10);
    fl::hle::GnmDingDong(0, 0, 0, 1, 1, 0x50);
    CHECK_EQ(table[0], 9u);  // ring B's fence executed
    // written = 7 dwords -> fetch = (7 + 0x2000 - 8) % 0x2000 = 0x1FF8.
    CHECK_EQ(gpuRead, 0x1FFFu);  // (7 + cap - 8) % cap.
    CHECK_EQ(table[0], 9u);

    // Wrap-safe: after the engine resets its cursor (written back to
    // 3), the fetch pointer follows mod cap - it must NOT stay stale.
    const uint64_t cur3 = ringBBase + 3 * 4;
    std::memcpy(obj + 0x1bc0, &cur3, sizeof cur3);
    fl::hle::GnmDingDong(0, 0, 0, 1, 1, 0x50);
    CHECK_EQ(gpuRead, (3u + 0x2000u - 8u) % 0x2000u);  // 0x1FFB.
}

// The final instant-GPU guarantee: even when the frame writer carries
// no packets (cursor == begin), a kicked queue's completion counter
// reaches the value the object wrote (L133 semantics).
TEST(gnm_dingdong_bumps_completion_counter_when_frame_writer_silent) {
    static uint8_t obj[0x1dd00];
    std::memset(obj, 0, sizeof obj);
    uint64_t table[4] = {0, 0, 0, 0};
    uint64_t tablePtr = reinterpret_cast<uint64_t>(table);
    fl::hle::SetGnmFenceTableCellRuntime(reinterpret_cast<uint64_t>(&tablePtr));

    static uint32_t ring[8];
    std::memset(ring, 0, sizeof ring);
    uint64_t writer[3] = {reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring)};
    std::memcpy(obj + 0x10, writer, sizeof writer);
    // Frame writer: pointer present, empty stream (no packets).
    static uint32_t fcb[8];
    std::memset(fcb, 0, sizeof fcb);
    static uint64_t frameObj[4] = {0, reinterpret_cast<uint64_t>(fcb),
                                   reinterpret_cast<uint64_t>(fcb),
                                   reinterpret_cast<uint64_t>(fcb)};
    const uint64_t framePtr = reinterpret_cast<uint64_t>(frameObj);
    std::memcpy(obj + 0x1dca0, &framePtr, sizeof framePtr);

    const int slot = 2;
    const uint64_t target = 0x402;
    std::memcpy(obj + 0x124, &slot, sizeof slot);
    std::memcpy(obj + 0x130, &target, sizeof target);

    fl::hle::SetGnmQueueWriterRuntime(reinterpret_cast<uint64_t>(obj) + 0x10);
    fl::hle::GnmDingDong(0, 0, 0, 1, 1, 0x50);
    CHECK_EQ(table[2], 0x402u);
}

// G12-152 park contract: the queue-depth wait (runtime 0x19de50 decode,
// the G12-151 park at 392 presents) polls a SECOND field pair on the
// same queue object: target = u32 at obj+0x1b88 (the engine's submitted-
// submission counter, 393 at the park), slot = i32 at obj+0x1b8c. The
// spin is `while (tbl32[slot] < target) spin(50)` - a 32-bit compare on
// the same completion table the L133 pair uses. The GPU CP advances the
// per-slot completion counter as it finishes submissions; our instant
// GPU must do the same after the kick's packet pass, or the first deep-
// queue wait (frame ~393, stochastic with pacing) parks forever.
TEST(gnm_dingdong_advances_queue_depth_completion_counter) {
    static uint8_t obj[0x1dd00];
    std::memset(obj, 0, sizeof obj);
    uint64_t table[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    uint64_t tablePtr = reinterpret_cast<uint64_t>(table);
    fl::hle::SetGnmFenceTableCellRuntime(reinterpret_cast<uint64_t>(&tablePtr));

    // Ring writer at obj+0x10 (empty: no packets) - the CP contract is
    // independent of the packet stream's fences.
    static uint32_t ring[8];
    std::memset(ring, 0, sizeof ring);
    uint64_t writer[3] = {reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring)};
    std::memcpy(obj + 0x10, writer, sizeof writer);

    // The park's field pair: slot 7, target 0x189 (393, the live value).
    const int slot = 7;
    const uint32_t target = 0x189;
    std::memcpy(obj + 0x1b8c, &slot, sizeof slot);
    std::memcpy(obj + 0x1b88, &target, sizeof target);

    fl::hle::SetGnmQueueWriterRuntime(reinterpret_cast<uint64_t>(obj) + 0x10);
    fl::hle::GnmDingDong(0, 0, 0, 1, 1, 0x50);
    CHECK_EQ(static_cast<uint32_t>(table[7]), target);

    // Monotonic: a later kick with a smaller target must not regress.
    const uint32_t lower = 5;
    std::memcpy(obj + 0x1b88, &lower, sizeof lower);
    fl::hle::GnmDingDong(0, 0, 0, 1, 1, 0x50);
    CHECK_EQ(static_cast<uint32_t>(table[7]), target);
}

// The trap-hook path (GnmQueueProcessPending) satisfies the same
// contract - other threads' GNM traps must unblock a waiter.
TEST(gnm_process_pending_satisfies_fence_wait_contract) {
    static uint8_t obj[0x1dd00];
    std::memset(obj, 0, sizeof obj);
    uint64_t table[4] = {0, 0, 0, 0};
    uint64_t tablePtr = reinterpret_cast<uint64_t>(table);
    fl::hle::SetGnmFenceTableCellRuntime(reinterpret_cast<uint64_t>(&tablePtr));
    static uint32_t ring[8];
    std::memset(ring, 0, sizeof ring);
    uint64_t writer[3] = {reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring),
                          reinterpret_cast<uint64_t>(ring)};
    std::memcpy(obj + 0x10, writer, sizeof writer);
    const int slot = 0;
    const uint64_t target = 7;
    std::memcpy(obj + 0x124, &slot, sizeof slot);
    std::memcpy(obj + 0x130, &target, sizeof target);
    fl::hle::SetGnmQueueWriterRuntime(reinterpret_cast<uint64_t>(obj) + 0x10);

    fl::hle::GnmQueueProcessPending();
    CHECK_EQ(table[0], 7u);
}

// DMA_DATA is a transfer packet. A shader prefetch using a readable,
// writable source must not be consumed by the fence walker.
TEST(gnm_counter_walker_preserves_dma_source_and_executes_following_fence) {
    alignas(8) uint64_t shaderCode = 0x11223344aabbccddull;
    uint64_t counter = 0;
    const auto shader = reinterpret_cast<uintptr_t>(&shaderCode);
    const auto fence = reinterpret_cast<uintptr_t>(&counter);
    uint32_t stream[] = {
        0xC0055000u, 0x60000000u,
        static_cast<uint32_t>(shader), static_cast<uint32_t>(shader >> 32),
        0x3022cu, 0, 0x200u,
        0xC0044700u, 0x504u, static_cast<uint32_t>(fence),
        0x40000000u | static_cast<uint32_t>(fence >> 32), 3u, 0u,
    };
    CHECK_EQ(fl::hle::ExecuteCounterPackets(stream, stream + 13), 1);
    CHECK_EQ(shaderCode, 0x11223344aabbccddull);
    CHECK_EQ(stream[0], 0xC0055000u);
    CHECK_EQ(counter, 3u);
    CHECK_EQ(fl::hle::ExecuteCounterPackets(stream, stream + 13), 0);
}

// The submit surface executes the counters of the submitted command
// buffers (the frame loop's tbl[0] wait is satisfied by the 0xc0044700
// event-writes inside them).
TEST(gnm_submit_command_buffers_execute_counters) {
    static uint64_t counter = 0;
    uint32_t cb[] = {
        0xC0044700u, 0x504u, 0u, 0x40000000u, 7u, 0u,
    };
    const uintptr_t base = reinterpret_cast<uintptr_t>(&counter);
    cb[2] = static_cast<uint32_t>(base & 0xFFFFFFFFu);
    cb[3] = 0x40000000u | static_cast<uint32_t>(base >> 32);
    const uint64_t ptrs[1] = {reinterpret_cast<uint64_t>(cb)};
    const uint32_t sizes[1] = {24};  // bytes (verified semantics)
    CHECK_EQ(fl::hle::GnmExecuteCommandBuffers(ptrs, sizes, 1), 1);
    CHECK_EQ(counter, 7u);
    // Invalid cb pointer is skipped honestly, never crashes.
    const uint64_t badPtrs[1] = {0x10u};
    CHECK_EQ(fl::hle::GnmExecuteCommandBuffers(badPtrs, sizes, 1), 0);
}

// ---- G7-40: the counter walk must never desync on packets it does not
// execute. Every branch advances by the packet's TRUE span (the decoder
// alignment law: type-3 total = count+2); a one-dword advance lets
// payload dwords execute as (addr,value) writes - measured live as small
// integers written into command buffers and shader addresses
// (logs/g8_live3.log census + counter EXEC lines).

namespace {

// Builds one bait fence packet that writes |value| at |addr| - the shape
// the desynced walk fabricates out of payload dwords.
void WriteBaitFence(uint32_t* p, uint64_t addr, uint32_t value) {
    p[0] = fl::hle::kPm4FenceHeader;
    p[1] = 0x62f;
    p[2] = 0x23000000;  // 64-bit data selector
    p[3] = static_cast<uint32_t>(addr);
    p[4] = static_cast<uint32_t>(addr >> 32);
    p[5] = value;
    p[6] = 0;
}

}  // namespace

TEST(gnm_counter_walk_skips_unknown_family_by_its_true_span) {
    alignas(8) uint64_t canary = 0x1111111111111111ull;
    uint64_t counter = 0;
    const auto ca = reinterpret_cast<uint64_t>(&canary);
    const auto ka = reinterpret_cast<uint64_t>(&counter);
    uint32_t buf[16] = {};
    size_t i = 0;
    // Unknown family, count=6 -> span 8 dwords; its PAYLOAD holds a
    // complete bait fence the old one-dword advance executed.
    buf[i++] = 0xc0022d00u | (6u << 16);  // DRAW_INDEX_AUTO-shaped, count 6
    WriteBaitFence(buf + i, ca, 0x7f);
    i += 7;
    buf[i++] = 0;  // payload tail dword
    WriteFence(buf + i, ka, 42, 0x600);
    i += 7;
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + i);
    CHECK_EQ(n, 1);
    CHECK_EQ(counter, 42u);
    CHECK_EQ(canary, 0x1111111111111111ull);
}

TEST(gnm_set_sh_reg_span_covers_its_last_value_dword) {
    alignas(8) uint64_t canary = 0x2222222222222222ull;
    uint64_t counter = 0;
    const auto ca = reinterpret_cast<uint64_t>(&canary);
    const auto ka = reinterpret_cast<uint64_t>(&counter);
    uint32_t buf[24] = {};
    size_t i = 0;
    // SET_SH_REG, base 0x2c00, two values; the LAST value dword is a
    // bait fence header - the off-by-one advance re-scanned it as a
    // packet header and executed the bait.
    buf[i++] = 0xc0027600u;  // count=2 -> span 4 (header, base, v1, v2)
    buf[i++] = 0x2c00u;      // base (SH rel law: user data)
    buf[i++] = 0x1234u;      // v1
    buf[i++] = fl::hle::kPm4FenceHeader;  // v2 = bait header
    buf[i++] = 0x62f;        // bait flags
    buf[i++] = 0x23000000;   // bait ctrl
    buf[i++] = static_cast<uint32_t>(ca);
    buf[i++] = static_cast<uint32_t>(ca >> 32);
    buf[i++] = 0x7f;
    buf[i++] = 0;
    WriteFence(buf + i, ka, 42, 0x600);
    i += 7;
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + i);
    CHECK_EQ(n, 1);
    CHECK_EQ(counter, 42u);
    CHECK_EQ(canary, 0x2222222222222222ull);
}

TEST(gnm_wait_reg_mem_and_event_release_mem_span_seven_dwords) {
    alignas(8) uint64_t canary = 0x3333333333333333ull;
    uint64_t counter = 0;
    const auto ca = reinterpret_cast<uint64_t>(&canary);
    const auto ka = reinterpret_cast<uint64_t>(&counter);

    // WAIT_REG_MEM (7d) with the bait fence header inside its payload.
    uint32_t buf[24] = {};
    size_t i = 0;
    buf[i++] = 0xC0053C00u;
    buf[i++] = 0x5u;                       // ctrl
    buf[i++] = 0x2c00u;                    // addr lo (register space)
    buf[i++] = 0u;                         // addr hi
    buf[i++] = fl::hle::kPm4FenceHeader;   // ref lo = bait
    buf[i++] = 0x62f;                      // ref hi
    buf[i++] = 0x23000000u;                // mask
    buf[i++] = static_cast<uint32_t>(ca);
    buf[i++] = static_cast<uint32_t>(ca >> 32);
    buf[i++] = 0x7f;
    buf[i++] = 0;
    WriteFence(buf + i, ka, 42, 0x600);
    i += 7;
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + i);
    CHECK_EQ(n, 1);
    CHECK_EQ(counter, 42u);
    CHECK_EQ(canary, 0x3333333333333333ull);

    // RELEASE_MEM event-only (addr=0, 7d) with the bait in its payload.
    uint32_t buf2[24] = {};
    i = 0;
    buf2[i++] = 0xC0055800u;
    buf2[i++] = 0x5u;                      // ctrl
    buf2[i++] = 0u;                        // addr lo = 0: event-only
    buf2[i++] = 0u;                        // addr hi
    buf2[i++] = fl::hle::kPm4FenceHeader;  // value lo = bait
    buf2[i++] = 0x62f;                     // value hi
    buf2[i++] = 0x23000000u;               // d6 ctrl
    buf2[i++] = static_cast<uint32_t>(ca);
    buf2[i++] = static_cast<uint32_t>(ca >> 32);
    buf2[i++] = 0x7f;
    buf2[i++] = 0;
    WriteFence(buf2 + i, ka, 43, 0x600);
    i += 7;
    const int n2 = fl::hle::ExecuteCounterPackets(buf2, buf2 + i);
    CHECK_EQ(n2, 1);
    CHECK_EQ(counter, 43u);
    CHECK_EQ(canary, 0x3333333333333333ull);
}

TEST(gnm_dma_data_packet_skipped_by_its_span_keeps_walk_aligned) {
    // A packet payload that resembles a fence must be skipped with
    // its enclosing DMA_DATA packet. The real fence follows it.
    alignas(8) uint64_t canary = 0x4444444444444444ull;
    uint64_t counter = 0;
    const auto ca = reinterpret_cast<uint64_t>(&canary);
    const auto ka = reinterpret_cast<uint64_t>(&counter);
    uint32_t buf[24] = {};
    buf[0] = 0xC0055000u;                  // DMA_DATA header
    buf[1] = fl::hle::kPm4FenceHeader;     // d1 = bait header
    buf[2] = 0x62f;                        // d2 = bait flags
    buf[3] = 0x23000000u;                  // d3 = bait ctrl (addr!=0 too)
    buf[4] = static_cast<uint32_t>(ca);    // d4 = bait addr lo
    buf[5] = static_cast<uint32_t>(ca >> 32);
    buf[6] = 0x7fu;                        // d6 = bait value lo
    buf[7] = 0;                            // bait value hi
    WriteFence(buf + 8, ka, 42, 0x600);
    const int n = fl::hle::ExecuteCounterPackets(buf, buf + 15);
    CHECK_EQ(n, 1);
    CHECK_EQ(counter, 42u);
    CHECK_EQ(canary, 0x4444444444444444ull);
}
