// G1 (Phase 3 goal ladder): the live PM4 stream recorder. Called at
// every instant-GPU packet-walk entry (kick + submit paths), BEFORE the
// counter executor consumes packets, so the decoded stream is pristine.
// Logging is NOVELTY-triggered (g208 lesson: the interesting packets -
// the draws - appear thousands of calls into the run; the first calls
// are only the boot fence chain): a call whose decode contains an
// opcode not seen in the recent window logs its full packet list.
// Hard-capped total logged calls keeps the run log bounded.
#include "libgnm_stream_record.h"

#include <atomic>

#include "../base/log.h"
#include "../gpu/pm4_decode.h"
#include "../gpu/pm4_recorder.h"
#include "libgnm_queue.h"

namespace fl::hle {
namespace {

fl::gpu::Pm4Recorder g_streamRecorder(8192);
unsigned g1IbFollows = 0;
uint64_t g1IbBases[8] = {};
unsigned g1IbLastCall[8] = {};

void LogPacket(const char* tag, size_t idx, const fl::gpu::Pm4Recorder::Record& r) {
    FL_LOG("[g1-stream] %s#%zu %s cnt=%u d=%08x %08x %08x", tag, idx,
           fl::gpu::Pm4OpcodeName(r.opcode),
           static_cast<unsigned>(r.payload.size()),
           r.payload.size() > 0 ? r.payload[0] : 0,
           r.payload.size() > 1 ? r.payload[1] : 0,
           r.payload.size() > 2 ? r.payload[2] : 0);
}

void RecordIntoGlobal(const fl::gpu::Pm4Recorder::Record& r) {
    g_streamRecorder.Packet({r.header, r.opcode, r.type, r.payload.data(),
                             static_cast<uint32_t>(r.payload.size())});
}

// G3 (tiling-question census): scan each packet's payload for dwords in
// the decoder-surface window [0xd1000000, 0xd2000000) - the four live
// video surfaces sit at 0xd1000000/0xd1400000/0xd1800000/0xd1c00000
// (4 MiB stride, L142). The packet classes that name a surface tell
// the tiling verdict: WRITE_DATA/COPY_DATA = a linear CPU-side path;
// SET_SH/SET_CONTEXT resource binds = the surface is READ through the
// texture path (an SRD defines the real layout); draws with no surface
// reference = the engine samples an upload target copied elsewhere.
// Bounded: the first 48 distinct (opcode, dword-slot) signatures log.
void ScanSurfaceRefs(const fl::gpu::Pm4Recorder::Record& r) {
    struct Sig { uint32_t op; uint32_t slot; };
    static Sig seen[48] = {};
    static unsigned logged = 0;
    if (logged >= 48) return;
    for (size_t i = 0; i < r.payload.size(); ++i) {
        const uint32_t d = r.payload[i];
        // Two windows: the decoder-surface family (0xd1) and the
        // DISPLAY-buffer family (0xEC568000/0xECD60000, g269) - the
        // latter names the render-target binds the quad draws write
        // through.
        const bool inD1 = d >= 0xd1000000u && d < 0xd2000000u;
        const bool inEc = (d >= 0xec500000u && d < 0xec700000u) ||
                          (d >= 0xecd00000u && d < 0xecf00000u);
        // GCN base regs hold ADDRESSES IN 256-BYTE PAGES (addr >> 8):
        // 0xd1000000>>8 = 0xd10000, 0xec568000>>8 = 0xec5680.
        const bool inD1p = d >= 0xd10000u && d < 0xd20000u && (d & 3u) == 0;
        const bool inEcp = ((d >= 0xec5000u && d < 0xec7000u) ||
                            (d >= 0xecd000u && d < 0xecf000u)) &&
                           (d & 1u) == 0;
        if (!inD1 && !inEc && !inD1p && !inEcp) continue;
        bool known = false;
        for (unsigned k = 0; k < logged; ++k) {
            if (seen[k].op == r.opcode && seen[k].slot == i) {
                known = true;
                break;
            }
        }
        if (known) continue;
        seen[logged].op = r.opcode;
        seen[logged].slot = static_cast<uint32_t>(i);
        ++logged;
        // reg= = the SH/CONTEXT register the value lands in (the G3
        // verdict: SH reg 0x2F18 carries the display-buffer base in
        // 256B-page form; the full-packet dump that pinned it is in
        // g273's log).
        FL_LOG("[g3-surf] %s reg=%u payload[%zu]=%08x (of %zu)",
               fl::gpu::Pm4OpcodeName(r.opcode),
               r.payload.size() > 0 ? r.payload[0] : 0, i, d,
               r.payload.size());
    }
}

}  // namespace

void RecordGnmStream(const uint32_t* begin, const uint32_t* end) {
    if (begin == nullptr || end == nullptr || end <= begin) return;
    constexpr unsigned kLogCallCap = 64;
    static std::atomic<unsigned> g1LoggedCalls{0};
    static uint32_t seenOpcodes[2] = {0, 0};  // 64-opcode global bitmap
    const unsigned callNo = g1LoggedCalls.fetch_add(1);
    fl::gpu::Pm4Recorder frameRec;
    fl::gpu::Pm4DecodeBuffer(begin, static_cast<size_t>(end - begin),
                             frameRec);
    // Novelty = the call contains an opcode never seen in ANY earlier
    // call (the draws surface whenever they first appear - g209: they
    // live inside the 84k INDIRECT_BUFFERs, thousands of calls in).
    bool novel = callNo < 2;
    for (const auto& r : frameRec.records()) {
        if (r.opcode < 64 && !(seenOpcodes[r.opcode >> 5] &
                               (1u << (r.opcode & 31u)))) {
            seenOpcodes[r.opcode >> 5] |= 1u << (r.opcode & 31u);
            novel = true;
        }
    }
    for (const auto& r : frameRec.records()) {
        RecordIntoGlobal(r);
        ScanSurfaceRefs(r);
    }
    if (novel && callNo < kLogCallCap) {
        for (size_t k = 0; k < frameRec.records().size(); ++k) {
            LogPacket("cb", k, frameRec.records()[k]);
        }
    }
    // Follow one indirect-buffer level on EVERY call (the draws nest
    // below the state CBs - g210: the logged state streams hold no
    // draw opcode; the 84k IBs carry the frame content). Dedupe by
    // TARGET BASE: the ring slots recycle a few addresses, so each
    // distinct target is decoded once (bounded: 8 targets).
    for (const auto& r : frameRec.records()) {
        if (r.opcode != 0x3F || r.payload.size() < 3) {
            continue;
        }
        // IB payload = {base lo, base hi, size}; the size field's low
        // 16 bits = the dword count (the high bits = flags; the
        // g206/g207 walks confirmed the convention by landing on
        // headers).
        const uint64_t ib = static_cast<uint64_t>(r.payload[0]) |
                            (static_cast<uint64_t>(r.payload[1] & 0xFFu)
                             << 32);
        const uint32_t ibDwords = r.payload[2] & 0xFFFFu;
        if (ibDwords == 0 || ibDwords >= 0x40000 ||
            !ReadableRange(ib, ibDwords * 4)) {
            continue;
        }
        // A target's content changes every kick (the writer refills the
        // ring slot), so a known target is RE-followed after 256 calls
        // - bounded by the total-follow cap (32). No duplicate entries.
        int slot = -1;
        for (unsigned i = 0; i < g1IbFollows; ++i) {
            if (g1IbBases[i] == ib) {
                slot = static_cast<int>(i);
                break;
            }
        }
        if (slot >= 0) {
            if (callNo - g1IbLastCall[slot] < 256) {
                continue;
            }
            g1IbLastCall[slot] = callNo;
        } else {
            if (g1IbFollows >= 8) {
                continue;
            }
            slot = static_cast<int>(g1IbFollows++);
            g1IbBases[slot] = ib;
            g1IbLastCall[slot] = callNo;
        }
        FL_LOG("[g1-stream] -> indirect %llx dwords=%u",
               static_cast<unsigned long long>(ib), ibDwords);
        fl::gpu::Pm4Recorder ibRec;
        fl::gpu::Pm4DecodeBuffer(reinterpret_cast<const uint32_t*>(ib),
                                 ibDwords, ibRec);
        for (size_t j = 0; j < ibRec.records().size(); ++j) {
            const auto& q = ibRec.records()[j];
            RecordIntoGlobal(q);
            ScanSurfaceRefs(q);
            LogPacket("  ib", j, q);
        }
    }
    // Periodic histogram: the cumulative opcode spread (bounded).
    if (callNo % 512 == 0 && !frameRec.records().empty()) {
        FL_LOG("[g1-hist] call=%u recs=%zu ops:", callNo,
               g_streamRecorder.records().size());
        for (const auto& e : g_streamRecorder.histogram()) {
            FL_LOG("[g1-hist]   %s x%u", fl::gpu::Pm4OpcodeName(e.first),
                   static_cast<unsigned>(e.second));
        }
    }
}

}  // namespace fl::hle
