// G1 (Phase 3 goal ladder): the live PM4 stream recorder. Called at
// every instant-GPU packet-walk entry (kick + submit paths), BEFORE the
// counter executor consumes packets, so the decoded stream is pristine.
// Logging is NOVELTY-triggered (g208 lesson: the interesting packets -
// the draws - appear thousands of calls into the run; the first calls
// are only the boot fence chain): a call whose decode contains an
// opcode not seen in the recent window logs its full packet list.
// Hard-capped total logged calls keeps the run log bounded.
#include "libgnm_stream_record.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <utility>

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

// G12-543: execute WRITE_DATA (0x37) packets. The game uploads its
// constant buffers through them; skipping them left the display
// writer's scalar constants (c8f3b800-class pages) all-zero, which
// zeroed the scene layer's opacity and kept the title/menu background
// black. GCN PM4 WRITE_DATA payload: d0 = ctrl with bit 8 = 64-bit
// address, bit 20 = src select (0 = data follows inline), then the
// address (1-2 dwords), then the data dwords. The writes land in
// engine-visible memory at record time, in stream order.
void ExecuteWriteData(const fl::gpu::Pm4Recorder::Record& r) {
    if (r.opcode != 0x37 || r.type != 3 || r.payload.size() < 3) return;
    const uint32_t ctrl = r.payload[0];
    if (((ctrl >> 20) & 1u) != 0) return;  // non-inline source: unobserved
    const bool addr64 = ((ctrl >> 8) & 1u) != 0;
    const size_t addrWords = addr64 ? 2u : 1u;
    if (r.payload.size() < 1 + addrWords + 1) return;
    uint64_t dst = r.payload[1];
    if (addr64) dst |= static_cast<uint64_t>(r.payload[2]) << 32;
    const size_t dataWords = r.payload.size() - 1 - addrWords;
    const size_t bytes = dataWords * 4;
    if (!fl::hle::ReadableRange(dst, bytes)) {
        static unsigned badLogged = 0;
        if (badLogged++ < 8)
            FL_LOG("[g5-wd] skip unreadable dst=%llx bytes=%zu",
                   static_cast<unsigned long long>(dst), bytes);
        return;
    }
    std::memcpy(reinterpret_cast<void*>(dst),
                r.payload.data() + 1 + addrWords, bytes);
    static unsigned okLogged = 0;
    if (okLogged++ < 12)
        FL_LOG("[g5-wd] write dst=%llx n=%zu ctrl=%08x",
               static_cast<unsigned long long>(dst), dataWords, ctrl);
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

// G5 slice 1 round 3 (measurement): the stage-block base law. The
// four live shader programs' PAGE-FORM addresses (pgm >> 8) appear in
// SET_SH_REG bursts that write SPI_SHADER_PGM_LO_XX - the burst that
// carries one NAMES that stage's block base. Always logged (bounded
// count) - this pins which relative ids are each stage's user data.
void DumpPgmHit(const fl::gpu::Pm4Recorder::Record& r) {
    static const uint32_t kPgmPages[] = {
        0x16da9d2u,  // movie VS @16da9d200
        0x16da920u,  // movie PS @16da92000
        0x16da9e3u,  // VS e300
        0x16da9dcu,  // VS dc00
        0x16da98fu,  // PS 8f00
        0x16da9f1u,  // PS f100
        0x16da944u,  // PS 4400
    };
    static unsigned logged = 0;
    if (logged >= 32) return;
    for (size_t i = 1; i < r.payload.size(); ++i) {
        for (const uint32_t pgm : kPgmPages) {
            if (r.payload[i] != pgm) continue;
            ++logged;
            FL_LOG("[g5-ud] PGM-HIT base=%u slot=%zu pgm-page=%08x "
                   "(n=%u; burst dwords follow):",
                   r.payload[0], i - 1, pgm,
                   static_cast<uint32_t>(r.payload.size() - 1));
            for (size_t v = 1; v < r.payload.size(); ++v) {
                FL_LOG("[g5-ud]   rel[%u] = %08x",
                       r.payload[0] + static_cast<uint32_t>(v - 1),
                       r.payload[v]);
            }
            return;
        }
    }
}

// G5 slice 1 (measurement): the user-data contract. Every SET_SH_REG
// burst logs {base, values...} - bounded by the first 64 distinct
// (base,count) signatures, so the run log stays small while every
// distinct user-data SHAPE is captured once. The draws are HLE export
// calls (not PM4), so this is where the SGPR values flow past.
void DumpShBurst(const fl::gpu::Pm4Recorder::Record& r) {
    struct Sig { uint32_t base; uint32_t n; };
    // E121 probe: the boot-time flood was 1-dword bursts and filled the
    // 64-sig cap before any FRAME-time shape (n>=2) appeared - the
    // user-data carrier question never got a line. Log multi-dword
    // bursts only, deduped, bigger cap.
    static Sig seen[160] = {};
    static unsigned logged = 0;
    // E124 probe: the ud windows need their VALUES (the rel-12+ window
    // content changes per frame while its shape stays constant). Every
    // burst with base < 0x60 is logged whole; other shapes stay
    // signature-deduped. Both bounded by the line cap.
    if (r.payload.empty()) return;
    const uint32_t base = r.payload[0];
    const uint32_t n = static_cast<uint32_t>(r.payload.size() - 1);
    const bool lowBase = r.opcode == 0x76 && base < 0x60 && n >= 1;
    if (n < 2 && !lowBase) {
        return;  // the boot-time single-dword flood, still skipped
    }
    if (!lowBase) {
        for (unsigned k = 0; k < logged; ++k) {
            if (seen[k].base == base && seen[k].n == n) return;
        }
    }
    // lowBase burst log whole EVERY time (values change per frame);
    // the line cap bounds the total either way.
    if (logged >= 160) return;
    if (!lowBase && logged < 160) {
        seen[logged].base = base;
        seen[logged].n = n;
    }
    ++logged;
    static const char* kStageHint[] = {
        "ps-ud?", "ps-ud?", "ps-ud?", "ps-ud?", "ps-ud?", "ps-ud?",
        "ps-ud?", "ps-ud?",
        "ps-pgm/ri", "ps-pgm/ri", "ps-rsrc", "ps-rsrc"};
    FL_LOG("[g5-ud] %s base=%u n=%u:",
           r.opcode == 0x76 ? "SH" : "CTX", base, n);
    for (uint32_t i = 0; i + 1 < r.payload.size(); ++i) {
        const uint32_t v = r.payload[i + 1];
        const uint32_t rel = base + i;
        const char* hint = rel < 12 ? kStageHint[rel] : "";
        FL_LOG("[g5-ud]   s[%u]%s = %08x", rel, hint, v);
        // G5 round 4: a value that reads as a 256B-page GPU pointer
        // (direct map window) gets a 16-dword descriptor dump - the
        // T# (texture, PS slot 5) / V# (buffer, VS slots) shapes.
        const uint64_t page = static_cast<uint64_t>(v) << 8;
        if (v >= 0x10000 && page >= 0x1000000ull &&
            page <= 0x1c4000000ull && ReadableRange(page, 64)) {
            FL_LOG("[g5-ud]   deref page %llx:",
                   static_cast<unsigned long long>(page));
            for (int e = 0; e < 16; ++e) {
                uint32_t ev = 0;
                if (!ReadableRange(page + e * 4, 4)) break;
                ev = *reinterpret_cast<const uint32_t*>(page + e * 4);
                FL_LOG("[g5-ud]     +%x = %08x", e * 4, ev);
            }
        }
    }
}

// G5 round 5: the render-target law. The context-relative 0x318 =
// CB_COLOR0_BASE (0xA318): its burst carries the MRT base in page
// form. Always logged (bounded). Also: WRITE_DATA (0x40) packets
// carry {ctrl, addr, values...} - the descriptor fills the instant-
// GPU skips today; log their targets (bounded) to prove the fills.
void DumpRtAndWrites(const fl::gpu::Pm4Recorder::Record& r) {
    static unsigned cbLogged = 0;
    static unsigned wdLogged = 0;
    if (r.opcode == 0x69 && r.payload.size() > 1 &&
        r.payload[0] == 0x318u && cbLogged < 8) {
        ++cbLogged;
        FL_LOG("[g5-rt] CB0-SETUP n=%u:", r.payload.size() - 1);
        for (size_t i = 1; i < r.payload.size(); ++i) {
            FL_LOG("[g5-rt]   cb[%zu] = %08x", i - 1, r.payload[i]);
        }
    }
    if (r.opcode == 0x37 && r.payload.size() > 1 && wdLogged < 12) {
        ++wdLogged;
        // WRITE_DATA (0x37): d0 = ctrl (src/dst select), then addr(s)/
        // values. The pre-E127 probes watched 0x40 = COPY_DATA.
        FL_LOG("[g5-rt] WRITE_DATA ctrl=%08x n=%u first=%08x %08x %08x",
               r.payload[0], r.payload.size() - 1,
               r.payload.size() > 1 ? r.payload[1] : 0,
               r.payload.size() > 2 ? r.payload[2] : 0,
               r.payload.size() > 3 ? r.payload[3] : 0);
    }
}

}  // namespace

void RecordGnmStream(
    const uint32_t* begin, const uint32_t* end,
    std::vector<GnmIndirectBufferSnapshot>* indirectSnapshots) {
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
        if (r.opcode == 0x76) {
            DumpShBurst(r);
            DumpPgmHit(r);
        }
        DumpRtAndWrites(r);
        ExecuteWriteData(r);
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
        if (indirectSnapshots != nullptr && ibDwords == 68 &&
            indirectSnapshots->size() < 8) {
            const bool alreadyCaptured = std::any_of(
                indirectSnapshots->begin(), indirectSnapshots->end(),
                [ib](const GnmIndirectBufferSnapshot& snapshot) {
                    return snapshot.address == ib;
                });
            if (!alreadyCaptured) {
                GnmIndirectBufferSnapshot snapshot;
                snapshot.address = ib;
                snapshot.dwords = ibDwords;
                const auto* words = reinterpret_cast<const uint32_t*>(ib);
                snapshot.words.assign(words, words + ibDwords);
                indirectSnapshots->push_back(std::move(snapshot));
            }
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
            if (q.opcode == 0x76) {
                DumpShBurst(q);
                DumpPgmHit(q);
            }
            DumpRtAndWrites(q);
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
