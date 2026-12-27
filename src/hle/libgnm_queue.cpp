// libSceGnmDriver queue-kick stub - the "instant GPU" fence executor.
// See libgnm_queue.h for the pinned anatomy (PROGRESS.md E66).
// SIZE JUSTIFICATION (AGENTS.md rule 2): this file holds the kick,
// ring, and counter-execution contracts as ONE measured unit (>400
// lines pre-dates G1; the G1 stream recorder lives in its own module
// libgnm_stream_record.cpp).
#include "libgnm_pm4_census.h"
#include "libgnm_regs.h"
#include "libgnm_queue.h"
#include "libvideodec.h"

#include "../base/fl_timer.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "base/log.h"
#include "base/sysv.h"
#include "gpu/compute_packet_trace.h"
#include "gpu/pm4_decode.h"
#include "libgnm_stream_record.h"
#include "nids/nid_derive.h"
#include "nids/trap_map.h"

namespace fl::hle {
namespace {

uint64_t g_writerRuntime = 0;
uint64_t g_tableCellRuntime = 0;

// A fence may write four or eight bytes. Check the whole store.
bool WritableCounterAddr(uint64_t addr, size_t bytes) {
    if (addr < 0x10000 || (addr & 3) != 0) return false;
#ifdef _WIN32
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi) == 0)
        return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_GUARD) != 0) return false;
    const uint64_t offset = addr - reinterpret_cast<uint64_t>(mbi.BaseAddress);
    if (mbi.RegionSize - offset < bytes) return false;
    const DWORD prot = mbi.Protect & 0xFF;
    return prot == PAGE_READWRITE || prot == PAGE_EXECUTE_READWRITE ||
           prot == PAGE_WRITECOPY || prot == PAGE_EXECUTE_WRITECOPY;
#else
    (void)bytes;
    return true;
#endif
}

size_t FenceDataWidth(uint32_t control) {
    switch (control >> 29) {
    case 1: return sizeof(uint32_t);
    case 2: return sizeof(uint64_t);
    default: return 0;
    }
}

}  // namespace

bool ReadableRange(uint64_t addr, uint64_t bytes) {
    if (addr == 0 || bytes == 0) return false;
#ifdef _WIN32
    uint64_t a = addr;
    const uint64_t end = addr + bytes;
    while (a < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<const void*>(a), &mbi, sizeof mbi) ==
            0)
            return false;
        if (mbi.State != MEM_COMMIT) return false;
        const DWORD prot = mbi.Protect & 0xFF;
        if (prot == PAGE_NOACCESS || prot == PAGE_EXECUTE) return false;
        a = reinterpret_cast<uint64_t>(mbi.BaseAddress) + mbi.RegionSize;
    }
    return true;
#else
    (void)addr;
    (void)bytes;
    return true;
#endif
}

int ExecuteFencePackets(uint32_t* begin, uint32_t* end) {
    return ExecuteCounterPackets(begin, end);
}

int ExecuteCounterPackets(uint32_t* begin, uint32_t* end) {
    if (begin == nullptr || end == nullptr || end <= begin) return 0;
    static const bool wantDump = std::getenv("FL_G12_CBDUMP") != nullptr;
    static const bool wantWalkTrace =
        std::getenv("FL_G12_WALKTRACE") != nullptr;
    static unsigned indirectProbeCalls = 0;
    static unsigned indirectWriteSamples = 0;
    const bool compareIndirect = wantDump &&
                                 fl::hle::VideodecDecoderDeleted() &&
                                 indirectProbeCalls < 64;
    const unsigned indirectSample = compareIndirect
                                        ? ++indirectProbeCalls
                                        : 0;
    static bool historyDumped = false;
    static bool firstAnomalyDumped = false;
    const size_t cbDwords = static_cast<size_t>(end - begin);
    fl::gpu::TraceMenuEntryPackets(begin, cbDwords);
    static unsigned directProbeSamples = 0;
    // Bound both probes. The direct buffer is captured at the function
    // entry, before the stream recorder or counter walk touches it.
    const bool captureThisCb = wantDump && fl::hle::VideodecDecoderDeleted() &&
                               cbDwords == 68 && begin[0] == 0xC0055000u &&
                               directProbeSamples < 8;
    const unsigned directSample = captureThisCb ? ++directProbeSamples : 0;
    std::vector<uint32_t> entryWords;
    if (captureThisCb) {
        entryWords.assign(begin, end);
        FL_LOG("[g12-cb-entry] sample=%u cb=%p dwords=%zu first=%08x",
               directSample, static_cast<void*>(begin), cbDwords, begin[0]);
    }
    std::vector<fl::hle::GnmIndirectBufferSnapshot> indirectEntry;
    fl::hle::RecordGnmStream(begin, end,
                             compareIndirect ? &indirectEntry : nullptr);
    if (compareIndirect) {
        FL_LOG("[g12-ibscan] sample=%u parent=%p dwords=%zu nested68=%zu",
               indirectSample, static_cast<void*>(begin), cbDwords,
               indirectEntry.size());
        for (const auto& snapshot : indirectEntry) {
            FL_LOG("[g12-ibentry] sample=%u parent=%p ib=%llx dwords=%u "
                   "first=%08x second=%08x",
                   indirectSample, static_cast<void*>(begin),
                   static_cast<unsigned long long>(snapshot.address),
                   snapshot.dwords,
                   snapshot.words.empty() ? 0 : snapshot.words[0],
                   snapshot.words.size() < 2 ? 0 : snapshot.words[1]);
        }
    }
    // Keep the last four post-video buffers as a breadcrumb if the first
    // unknown is not local to the cb that the earlier probe selected.
    {
        static std::vector<std::vector<uint32_t>> lastCbs(4);
        static size_t cbCursor = 0;
        if (wantDump && !fl::hle::VideodecDecoderDeleted()) {
            cbCursor %= 4;
        } else if (wantDump) {
            lastCbs[cbCursor % 4].assign(begin, end);
            ++cbCursor;
            if (!historyDumped) {
                historyDumped = true;
                for (size_t cb = 0; cb < lastCbs.size(); ++cb) {
                    const auto& c = lastCbs[cb];
                    if (c.empty()) continue;
                    FL_LOG("[g12-cbdump] cb#%zu dwords=%zu", cb, c.size());
                    for (size_t i = 0; i + 7 < c.size(); i += 8) {
                        FL_LOG("[g12-cbdump] %04zx %08x %08x %08x %08x "
                               "%08x %08x %08x %08x", i, c[i], c[i+1],
                               c[i+2], c[i+3], c[i+4], c[i+5], c[i+6],
                               c[i+7]);
                    }
                }
            }
        }
    }
    int executed = 0;
    bool wroteIntoIndirect = false;
    for (uint32_t* p = begin; p < end; ++p) {
        uint64_t addr = 0;
        uint64_t value = 0;
        int size = 0;
        size_t writeBytes = sizeof(value);
        if (((p[0] >> 8) & 0xFFu) == 0x10 && (p[0] >> 30) == 3) {
            // CONTEXT_CONTROL class, incl. the count-preserving NOPs the
            // executor leaves behind (G1): skip count+1 payload dwords
            // (the platform's alignment law) - never a census hit.
            const int n = static_cast<int>((p[0] >> 16) & 0x3FFFu);
            if (p + n + 1 > end) break;
            p += n + 1;
            continue;
        }
        if (p[0] == kPm4FenceHeader && p + 7 <= end) {
            // d1 carries the 0x500/0x600 selector above the 6-bit type
            // (live ring dump E67: 0x62f = 0x600 | type 0x2f).
            if ((p[1] & 0xF00) != 0x500 && (p[1] & 0xF00) != 0x600) {
                // A boundary dword matching the fence header without the
                // selector is still a 7-dword packet shape: advance by its
                // span, never by one dword (the G7-40 desync class).
                p += 6;
                continue;
            }
            addr = static_cast<uint64_t>(p[3]) |
                   (static_cast<uint64_t>(p[4]) << 32);
            value = static_cast<uint64_t>(p[5]) |
                    (static_cast<uint64_t>(p[6]) << 32);
            writeBytes = FenceDataWidth(p[2]);
            size = 7;
            static unsigned fenceLogs;
            if (LogSample(fenceLogs, 32, 512))
                FL_LOG("fl: gnm fence kFence addr=%llx val=%llx",
                       static_cast<unsigned long long>(addr),
                       static_cast<unsigned long long>(value));
        } else if (p[0] == 0xC0044700u && p + 6 <= end) {
            // Event-write (6d).  d3's top 16 bits are flag bits; the
            // address high dword is its low 16 bits (live frame cb:
            // d2=0x48000000 d3=0x40000001 -> addr 0x148000000).
            addr = static_cast<uint64_t>(p[2]) |
                   ((static_cast<uint64_t>(p[3]) & 0xFFFFu) << 32);
            value = static_cast<uint64_t>(p[4]) |
                    (static_cast<uint64_t>(p[5]) << 32);
            writeBytes = FenceDataWidth(p[3]);
            size = 6;
            static unsigned evtLogs;
            if (LogSample(evtLogs, 32, 512))
                FL_LOG("fl: gnm fence evt-write addr=%llx val=%llx",
                       static_cast<unsigned long long>(addr),
                       static_cast<unsigned long long>(value));
        } else if ((p[0] & 0xFFFFu) == 0x6900u && (p[0] >> 30) == 3 && p + 2 <= end) {
 // SET_x_REG (0xC00x6900, count = (h>>16)): {base, values...}
 // burst-write into the register file (libgnm_regs).
 const int n = static_cast<int>((p[0] >> 16) & 0x3FFFu);
 if (n < 1 || p + n + 1 > end) continue;
 const uint32_t base = p[1];
 for (int r = 0; r < n; ++r) GnmRegWrite(base + r, p[2 + r]);
 p += n + 1;  // span = header + base + n values (count field = n)
 continue;
 } else if ((p[0] & 0xFFFFu) == 0x7600u && (p[0] >> 30) == 3) {
 // SET_CONTEXT_REG (0xC00x7600): same burst contract.
 const int n = static_cast<int>((p[0] >> 16) & 0x3FFFu);
 if (n < 1 || p + n + 1 > end) continue;
 const uint32_t base = p[1];
 for (int r = 0; r < n; ++r) GnmRegWrite(base + r, p[2 + r]);
 p += n + 1;  // span = header + base + n values (count field = n)
 continue;
 } else if (p[0] == 0xC0034800u && p + 5 <= end) {
 // REG-WRITE (4d: {ctrl, addr, flags, value}) - the census pair
 // shows this feeding the register key the next WAIT_REG_MEM
 // polls (chapter 33: the writer of the boot wait).
 GnmRegWrite(p[2], p[4]);
 p += 4;
 continue;
 } else if (p[0] == 0xC0055800u && p + 7 <= end) {
 // RELEASE_MEM (7d, same layout as EOP): d2:d3 = addr, d4:d5 =
 // value, d6 = ctrl. addr != 0 is the GPU counter write the flow
 // waits on; addr == 0 is an event-only signal.
 addr = static_cast<uint64_t>(p[2]) |
 (static_cast<uint64_t>(p[3]) << 32);
 value = static_cast<uint64_t>(p[4]) |
 (static_cast<uint64_t>(p[5]) << 32);
 size = 7;
 if (addr == 0) {
 FL_LOG("fl: gnm RELEASE_MEM event-only ctrl=%x - not a counter",
 p[1]);
 p += size - 1;  // event-only is still a 7-dword packet: span, not 1
 continue;
 }
 } else if (p[0] == 0xC0053C00u && p + 7 <= end) {
 // WAIT_REG_MEM (7d): d2:d3 = addr (register-space), d4:d5 =
 // ref, d6 = mask. The instant-GPU world completes all prior work
 // in order; a register file model is Phase 3. Log, do not block.
 if (GnmRegWaitSatisfied(p[2], p[4], 0xFFFFFFFFu)) {
 static unsigned waitRegLogs;
 if (LogSample(waitRegLogs, 32, 1024))
 FL_LOG("fl: gnm WAIT_REG_MEM addr=%x satisfied by register file",
 p[2]);
 } else {
 static unsigned waitSpamLogs;
 if (LogSample(waitSpamLogs, 32, 1024))
 FL_LOG("fl: gnm WAIT_REG_MEM addr=%x ref=%x treated complete",
 p[2], p[4]);
 }
 p += 6;  // 7-dword packet: advance by its span, never by one
 continue;
 } else {
            const bool malformedType3 = (p[0] >> 30) == 3 &&
                !fl::gpu::Pm4PlausibleHeader(
                    p[0], static_cast<size_t>(end - p));
            const uint64_t cbBegin = reinterpret_cast<uint64_t>(begin);
            const uint64_t cbEnd = cbBegin + entryWords.size() * sizeof(uint32_t);
            // Ignore the initial EOP and its payload. The earlier live
            // desync signature was a fence address being consumed as a
            // type-3 header, so wait for a malformed dword that points back
            // into this command buffer.
            const bool cbPointerHeader =
                static_cast<uint64_t>(p[0]) >= cbBegin &&
                static_cast<uint64_t>(p[0]) < cbEnd;
            if (captureThisCb && !firstAnomalyDumped && p != begin &&
                malformedType3 && cbPointerHeader) {
                firstAnomalyDumped = true;
                const size_t unknownOffset = static_cast<size_t>(p - begin);
                std::vector<uint32_t> liveWords(begin, end);
                FL_LOG("[g12-double] cb=%p dwords=%zu first-unknown=%zu "
                       "word=%08x", static_cast<void*>(begin),
                       entryWords.size(), unknownOffset, p[0]);
                for (size_t i = 0; i < entryWords.size(); i += 8) {
                    FL_LOG("[g12-entry] %04zx %08x %08x %08x %08x "
                           "%08x %08x %08x %08x", i,
                           i < entryWords.size() ? entryWords[i] : 0,
                           i + 1 < entryWords.size() ? entryWords[i + 1] : 0,
                           i + 2 < entryWords.size() ? entryWords[i + 2] : 0,
                           i + 3 < entryWords.size() ? entryWords[i + 3] : 0,
                           i + 4 < entryWords.size() ? entryWords[i + 4] : 0,
                           i + 5 < entryWords.size() ? entryWords[i + 5] : 0,
                           i + 6 < entryWords.size() ? entryWords[i + 6] : 0,
                           i + 7 < entryWords.size() ? entryWords[i + 7] : 0);
                }
                for (size_t i = 0; i < liveWords.size(); i += 8) {
                    FL_LOG("[g12-live]  %04zx %08x %08x %08x %08x "
                           "%08x %08x %08x %08x", i,
                           i < liveWords.size() ? liveWords[i] : 0,
                           i + 1 < liveWords.size() ? liveWords[i + 1] : 0,
                           i + 2 < liveWords.size() ? liveWords[i + 2] : 0,
                           i + 3 < liveWords.size() ? liveWords[i + 3] : 0,
                           i + 4 < liveWords.size() ? liveWords[i + 4] : 0,
                           i + 5 < liveWords.size() ? liveWords[i + 5] : 0,
                           i + 6 < liveWords.size() ? liveWords[i + 6] : 0,
                           i + 7 < liveWords.size() ? liveWords[i + 7] : 0);
                }
                const size_t common = entryWords.size() < liveWords.size()
                                          ? entryWords.size()
                                          : liveWords.size();
                size_t differences = 0;
                // Earlier packet headers are rewritten to count-preserving
                // NOPs by this executor. Only compare at and after the
                // anomaly cursor, where differences can represent a producer
                // mutation the walker has not itself caused yet.
                for (size_t i = unknownOffset; i < common; ++i) {
                    if (entryWords[i] != liveWords[i]) {
                        if (differences < 64)
                            FL_LOG("[g12-diff] +%04zx %08x -> %08x", i,
                                   entryWords[i], liveWords[i]);
                        ++differences;
                    }
                }
                FL_LOG("[g12-diff] changed=%zu entry=%zu live=%zu", differences,
                       entryWords.size(), liveWords.size());
            }
            // ADR-006: an unhandled PM4 type-3 family is a hole in the
            // instant-GPU, never silence. Census it (log on first
            // sight) so tools and boot logs can surface it.
            static unsigned hotHits = 0;
 const bool hot = (p[0] == 0xC0055800u || p[0] == 0xC0053C00u) &&
 hotHits++ < 4;
 if (hot || Pm4CensusRecord(p[0])) {
                FL_LOG("fl: gnm unknown PM4 family 0x%x - not executed"
                       " (instant GPU)",
                       p[0]);
                if (p + 8 <= end) {
                    FL_LOG("fl: gnm unknown family words: %x %x %x %x %x %x %x",
                           p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
                }
                // G12-152 walk trace: WHICH buffer, WHERE in it, and what
                // precedes the unhandled header. The park's walk hit the
                // frame-completion table address 0xed558000 as a "family"
                // (g12_thdump2_run1); this names the enclosing packet.
                if (wantWalkTrace) {
                    const size_t off = static_cast<size_t>(p - begin);
                    FL_LOG("[g12-walk] cb=%p dwords=%zu offset=%zu "
                           "header=%08x",
                           static_cast<void*>(begin), cbDwords, off, p[0]);
                    const size_t ctx0 = off >= 16 ? off - 16 : 0;
                    for (size_t i = ctx0; i + 8 <= off + 8 && i + 8 <= cbDwords;
                         i += 8) {
                        FL_LOG("[g12-walk]   %s%04zx %08x %08x %08x %08x "
                               "%08x %08x %08x %08x",
                               i == off ? ">" : " ", i, begin[i],
                               begin[i + 1], begin[i + 2], begin[i + 3],
                               begin[i + 4], begin[i + 5], begin[i + 6],
                               begin[i + 7]);
                    }
                }
            }
            // Advance by the packet's TRUE span when the dword is a
            // plausible type-3 header (the decoder's own acceptance
            // test: known opcode, bounded count, fits the buffer) - a
            // one-dword advance desyncs the walk and lets payload
            // dwords execute as (addr,value) writes (G7-40: measured
            // live as small integers written into command buffers and
            // shader addresses). Non-header dwords are stream filler:
            // step one dword, exactly like the decoder's noise rule.
            if (fl::gpu::Pm4PlausibleHeader(
                    p[0], static_cast<size_t>(end - p))) {
                p += static_cast<int>((p[0] >> 16) & 0x3FFFu) + 1;
            }
            continue;
        }
        if (writeBytes == 0) {
            p += size - 1;
            continue;
        }
        if (!WritableCounterAddr(addr, writeBytes)) {
            static unsigned skipLogs;
            if (LogSample(skipLogs, 32, 1024)) {
                FL_LOG("fl: gnm counter SKIP *%llx (not writable) - packet "
                       "left as-is",
                       static_cast<unsigned long long>(addr));
            }
            // The packet shape matched and occupies |size| dwords: skip
            // its span, never one dword (G7-40: a 6-dword desync here
            // fabricates fence matches out of payload dwords - measured
            // live as small integers written into command buffers and
            // shader addresses).
            p += size - 1;
            continue;
        }
        if (compareIndirect) {
            const uint64_t writeEnd = addr + writeBytes;
            for (const auto& snapshot : indirectEntry) {
                const uint64_t ibEnd = snapshot.address +
                    snapshot.words.size() * sizeof(uint32_t);
                if (addr >= ibEnd || writeEnd <= snapshot.address) continue;
                uint64_t oldValue = 0;
                std::memcpy(&oldValue, reinterpret_cast<const void*>(addr),
                            writeBytes);
                FL_LOG("[g12-ibwrite] parent=%p ib=%llx offset=%llx "
                       "width=%zu old=%llx new=%llx",
                       static_cast<void*>(begin),
                       static_cast<unsigned long long>(snapshot.address),
                       static_cast<unsigned long long>(addr - snapshot.address),
                       writeBytes, static_cast<unsigned long long>(oldValue),
                       static_cast<unsigned long long>(value));
                wroteIntoIndirect = true;
            }
        }
        std::memcpy(reinterpret_cast<void*>(addr), &value, writeBytes);
        // Consumed: idempotent rescans. The NOP PRESERVES the count
        // field (G1, g207): a bare 0xC0001000 desyncs any later stream
        // walk (the payload of the consumed packet then reads as packet
        // headers), while a count-preserving NOP keeps the packet's
        // true length decodable - opcode 0x10 (CONTEXT_CONTROL) is the
        // platform's skip-class, so both walkers pass over it cleanly.
        p[0] = (p[0] & 0x3FFF0000u) | kPm4NopHeader;
        static unsigned execLogs;
        if (LogSample(execLogs, 32, 512)) {
            FL_LOG("fl: gnm counter EXEC *%llx = %llx (instant GPU)",
                   static_cast<unsigned long long>(addr),
                   static_cast<unsigned long long>(value));
        }
        ++executed;
        p += size - 1;  // the loop's ++p steps the last dword
    }
    if (wroteIntoIndirect) ++indirectWriteSamples;
    for (const auto& snapshot : indirectEntry) {
        const uint64_t snapshotBytes =
            static_cast<uint64_t>(snapshot.words.size()) * sizeof(uint32_t);
        if (!ReadableRange(snapshot.address, snapshotBytes)) {
            FL_LOG("[g12-ibwalk] parent=%p ib=%llx dwords=%u unreadable-after-walk",
                   static_cast<void*>(begin),
                   static_cast<unsigned long long>(snapshot.address),
                   snapshot.dwords);
            continue;
        }
        const auto* live = reinterpret_cast<const uint32_t*>(snapshot.address);
        size_t changed = 0;
        for (size_t i = 0; i < snapshot.words.size(); ++i) {
            if (snapshot.words[i] == live[i]) continue;
            if (changed < 64) {
                FL_LOG("[g12-ibdiff] ib=%llx +%04zx %08x -> %08x",
                       static_cast<unsigned long long>(snapshot.address),
                       i * sizeof(uint32_t), snapshot.words[i], live[i]);
            }
            ++changed;
        }
        FL_LOG("[g12-ibwalk] sample=%u parent=%p ib=%llx dwords=%u "
               "changed=%zu stores=%u write-samples=%u",
               indirectSample, static_cast<void*>(begin),
               static_cast<unsigned long long>(snapshot.address),
               snapshot.dwords, changed, wroteIntoIndirect ? 1u : 0u,
               indirectWriteSamples);
    }
    if (captureThisCb) {
        size_t changed = 0;
        for (size_t i = 0; i < entryWords.size(); ++i) {
            if (entryWords[i] == begin[i]) continue;
            if (changed < 64) {
                FL_LOG("[g12-cb-diff] sample=%u cb=%p +%04zx %08x -> %08x",
                       directSample, static_cast<void*>(begin),
                       i * sizeof(uint32_t), entryWords[i], begin[i]);
            }
            ++changed;
        }
        FL_LOG("[g12-cb-walk] sample=%u cb=%p dwords=%zu changed=%zu",
               directSample, static_cast<void*>(begin), entryWords.size(),
               changed);
    }
    return executed;
}

int GnmExecuteCommandBuffers(const uint64_t* cbPtrs, const uint32_t* cbSizes,
                             int count) {
    fl::diag::ScopedPhase phaseTimer(fl::diag::kPhaseExecCounters);
    if (cbPtrs == nullptr || count <= 0) return 0;
    if (!ReadableRange(reinterpret_cast<uint64_t>(cbPtrs),
                       static_cast<uint64_t>(count) * 8)) {
        FL_LOG("fl: gnm submit cb array %p unreadable - skipped",
               static_cast<const void*>(cbPtrs));
        return 0;
    }
    int executed = 0;
    for (int i = 0; i < count; ++i) {
        const uint64_t cbHost = cbPtrs[i];
        // Sizes are BYTES (verified against the live frame buffer: the
        // writer cursor span 2104 bytes for the same cbSizes value).
        // Bound the scan defensively.
        const uint32_t sizeBytes = cbSizes != nullptr ? cbSizes[i] : 0;
        if (cbHost == 0 || sizeBytes == 0 || sizeBytes > 0x100000 ||
            !ReadableRange(cbHost, sizeBytes)) {
            FL_LOG("fl: gnm submit cb[%d] SKIP ptr=%llx size=%u bytes",
                   i, static_cast<unsigned long long>(cbHost), sizeBytes);
            continue;
        }
        auto* b = reinterpret_cast<uint32_t*>(cbHost);
        const int n =
            ExecuteCounterPackets(b, b + (sizeBytes / sizeof(uint32_t)));
        if (n > 0) {
            FL_LOG("fl: gnm submit cb[%d] %llx +%u bytes -> %d counters "
                   "executed",
                   i, static_cast<unsigned long long>(cbHost), sizeBytes, n);
        }
        executed += n;
    }
    return executed;
}

void SetGnmQueueWriterRuntime(uint64_t writerRuntimeAddr) {
    g_writerRuntime = writerRuntimeAddr;
}

void SetGnmFenceTableCellRuntime(uint64_t tableCellRuntimeAddr) {
    g_tableCellRuntime = tableCellRuntimeAddr;
}

namespace {

// The queue object sits 0x10 below the writer (writer = obj+0x10, E66).
// Wait-contract fields (L133, FUN_002388c0 decode): slot@+0x124,
// wait-target@+0x130; the frame cmd-buffer writer pointer@+0x1dca0
// (its writer triplet lives at fobj+8, same {begin,end,cursor}).
constexpr uint64_t kQoSlot = 0x124;
constexpr uint64_t kQoTarget = 0x130;
constexpr uint64_t kQoFrameWriterPtr = 0x1dca0;

// G12-152: the queue-depth wait's field pair (runtime 0x19de50 decode,
// the 392-presents park): target = u32 at obj+0x1b88 (the engine's
// submitted-submission counter), slot = i32 at obj+0x1b8c, spin =
// `while (tbl32[slot] < target) spin(50)` - a 32-bit compare on the
// completion table. Distinct from the L133 pair: at the park these
// read 0x189 / <slot> while +0x124/+0x130 read 0/0.
constexpr uint64_t kQoDepthTarget = 0x1b88;
constexpr uint64_t kQoDepthSlot = 0x1b8c;

// Executes the frame writer's counter packets - the fence the wait fn
// emits lands there, targeting the completion table.  Returns true if
// a writer with a non-empty stream was found and scanned.
bool ExecuteFrameWriter(const uint8_t* obj) {
    uint64_t fobj = 0;
    std::memcpy(&fobj, obj + kQoFrameWriterPtr, sizeof fobj);
    if (fobj == 0) return false;
    const auto* w = reinterpret_cast<const uint64_t*>(fobj + 8);
    if (!ReadableRange(fobj + 8, 24)) return false;
    auto* begin = reinterpret_cast<uint32_t*>(w[0]);
    auto* end = reinterpret_cast<uint32_t*>(w[1]);
    auto* cursor = reinterpret_cast<uint32_t*>(w[2]);
    if (begin == nullptr || cursor <= begin || cursor > end) return false;
    if (static_cast<uint64_t>(cursor - begin) * 4 > 0x20000) return false;
    if (!ReadableRange(reinterpret_cast<uint64_t>(begin),
                       static_cast<uint64_t>(cursor - begin) * 4)) {
        return false;
    }
    ExecuteFencePackets(begin, cursor);
    return true;
}

// The L133 instant-GPU completion contract: a kicked queue's completion
// counter reaches the value the object wrote.  After the packet
// execution pass, if table[slot] is still below the wait target
// (obj+0x130), advance it there - the honest CPU-only equivalent of the
// GPU command processor finishing the queue's fences.
void SatisfyFenceWaitContract() {
    // The contract is only armed when the table-pointer cell anchor is
    // wired (flboot main.cpp).  Without it (bare-executor tests, other
    // hosts) the object below the writer is not a real queue object.
    if (g_writerRuntime == 0 || g_tableCellRuntime == 0) return;
    const uint64_t objAddr = g_writerRuntime - 0x10;
    if (!ReadableRange(objAddr + kQoTarget, 8)) return;
    auto* obj = reinterpret_cast<const uint8_t*>(objAddr);
    ExecuteFrameWriter(obj);

    // Ring-consumption contract (FUN_0018da50 decode, L137-L138): the
    // frame submitter's management ring lives at +0x1bb0 (base),
    // +0x1bb8 (end), +0x1bc0 (write cursor), capacity dwords at
    // +0x1be8 (g178 live: base=0x14bf84000, cap=0x2000 dwords,
    // cursor=base+0x3fe0).  Two duties:
    //   1. execute ring B's counter packets - its fences write the
    //      completion table the E66/E70 waits poll (live g178: table
    //      stayed 0 because ring B was never executed);
    //   2. advance the GPU fetch pointer **(int**)(obj+0x1ba0) to keep
    //      free = (fetch - written) mod cap in the proceed range
    //      [8, cap).  Max headroom: fetch = (written + cap - 8) mod
    //      cap.  Mod arithmetic, NOT absolute: the engine resets its
    //      cursors on wrap and a stale absolute pointer spins forever
    //      (g177 live-verified).
    uint64_t ringBBase = 0;
    uint64_t ringBCur = 0;
    std::memcpy(&ringBBase, obj + 0x1bb0, sizeof ringBBase);
    std::memcpy(&ringBCur, obj + 0x1bc0, sizeof ringBCur);
    uint32_t capDwords = 0x2000;
    std::memcpy(&capDwords, obj + 0x1be8, sizeof capDwords);
    if (ringBBase != 0 && ringBCur > ringBBase &&
        ringBCur - ringBBase < 0x100000 &&
        ReadableRange(ringBBase, ringBCur - ringBBase)) {
        fl::gpu::TraceUiComputeQueue(reinterpret_cast<const uint32_t*>(ringBBase),
                                     (ringBCur - ringBBase) / sizeof(uint32_t), true);
        ExecuteCounterPackets(reinterpret_cast<uint32_t*>(ringBBase),
                              reinterpret_cast<uint32_t*>(ringBCur));
    }
    uint64_t rpHolder = 0;
    std::memcpy(&rpHolder, obj + 0x1ba0, sizeof rpHolder);
    if (ringBBase != 0 && ringBCur >= ringBBase &&
        ringBCur - ringBBase < 0x100000 && rpHolder != 0 &&
        ReadableRange(rpHolder, 4) && capDwords > 8) {
        const uint32_t written =
            static_cast<uint32_t>((ringBCur - ringBBase) >> 2);
        const uint32_t fetch = (written + capDwords - 8) % capDwords;
        uint32_t cur = 0;
        std::memcpy(&cur, reinterpret_cast<const void*>(rpHolder),
                    sizeof cur);
        if (cur != fetch) {
            std::memcpy(reinterpret_cast<void*>(rpHolder), &fetch,
                        sizeof fetch);
            FL_LOG("fl: gnm ring fetch ptr %u -> %u (written %u/%u; "
                   "instant GPU consumed, L138)",
                   cur, fetch, written, capDwords);
        }
    }

    if (!ReadableRange(g_tableCellRuntime, 8)) {
        return;
    }
    uint64_t table = 0;
    std::memcpy(&table, reinterpret_cast<const void*>(g_tableCellRuntime),
                sizeof table);
    if (table == 0) return;
    int slot = 0;
    std::memcpy(&slot, obj + kQoSlot, sizeof slot);
    uint64_t target = 0;
    std::memcpy(&target, obj + kQoTarget, sizeof target);
    const uint64_t cell = table + static_cast<uint64_t>(slot) * 8;
    if (!WritableCounterAddr(cell, sizeof target)) return;
    uint64_t cur = 0;
    std::memcpy(&cur, reinterpret_cast<const void*>(cell), sizeof cur);
    if (cur < target) {
        std::memcpy(reinterpret_cast<void*>(cell), &target, sizeof target);
        FL_LOG("fl: gnm fence-wait table[%d] %lld -> %lld (instant GPU "
               "completion, L133)",
               slot, static_cast<long long>(cur),
               static_cast<long long>(target));
    }

    // G12-152: the queue-depth contract. The GPU CP advances the per-
    // slot completion counter as it finishes submissions; our instant
    // GPU finished this kick's stream above, so the counter reaches the
    // submitted count. 32-bit compare/write (the spin reads the dword;
    // the table stride is 8 bytes, rax*8).
    if (!ReadableRange(objAddr + kQoDepthTarget, 8)) return;
    uint32_t depthTarget = 0;
    std::memcpy(&depthTarget, obj + kQoDepthTarget, sizeof depthTarget);
    int depthSlot = 0;
    std::memcpy(&depthSlot, obj + kQoDepthSlot, sizeof depthSlot);
    if (depthSlot < 0) return;
    const uint64_t dcell =
        table + static_cast<uint64_t>(depthSlot) * 8;
    if (!WritableCounterAddr(dcell, sizeof depthTarget)) return;
    uint32_t dcur = 0;
    std::memcpy(&dcur, reinterpret_cast<const void*>(dcell),
                sizeof dcur);
    if (dcur < depthTarget) {
        std::memcpy(reinterpret_cast<void*>(dcell), &depthTarget,
                    sizeof depthTarget);
        FL_LOG("fl: gnm queue-depth table[%d] %u -> %u (instant GPU "
               "completion, G12-152)",
               depthSlot, dcur, depthTarget);
    }
}

}  // namespace

uint64_t FL_SYSV_ABI GnmDingDong(int64_t queueId, int64_t ringUsedDwords,
                                 int64_t mainUsedDwords, int64_t unused1,
                                 int64_t unused2, int64_t unused3) {
    (void)ringUsedDwords;
    (void)mainUsedDwords;
    (void)unused1;
    (void)unused2;
    (void)unused3;
    int fences = 0;
    if (g_writerRuntime != 0) {
        // Writer layout (probe-pinned): begin@+0, end@+8, cursor@+0x10.
        const auto* w = reinterpret_cast<const uint64_t*>(g_writerRuntime);
        auto* begin = reinterpret_cast<uint32_t*>(w[0]);
        auto* end = reinterpret_cast<uint32_t*>(w[1]);
        auto* cursor = reinterpret_cast<uint32_t*>(w[2]);
        if (begin != nullptr && cursor > begin && cursor <= end) {
            fl::gpu::TraceUiComputeQueue(begin, static_cast<size_t>(cursor - begin));
            fences = ExecuteFencePackets(begin, cursor);
        }
    }
    FL_LOG("fl: sceGnmDingDong queue=%lld kick -> %d fences executed "
           "(instant GPU)",
           static_cast<long long>(queueId), fences);
    SatisfyFenceWaitContract();
    return 0;  // kicked; the call-site return is not consumed (E66)
}

void GnmQueueProcessPending() {
    if (g_writerRuntime == 0) return;
    const auto* w = reinterpret_cast<const uint64_t*>(g_writerRuntime);
    auto* begin = reinterpret_cast<uint32_t*>(w[0]);
    auto* end = reinterpret_cast<uint32_t*>(w[1]);
    auto* cursor = reinterpret_cast<uint32_t*>(w[2]);
    if (begin != nullptr && cursor > begin && cursor <= end) {
        ExecuteFencePackets(begin, cursor);
    }
    SatisfyFenceWaitContract();
}

namespace {

void TrapHook(const char* module) {
    if (module != nullptr && std::strstr(module, "GnmDriver") != nullptr) {
        GnmQueueProcessPending();
    }
}

}  // namespace

void GnmQueueInstallTrapHook() {
    nids::TrapMap::SetPreRecordHook(&TrapHook);
}

void InstallLibgnmQueue(nids::Registry* reg) {
    // nid bX5IbRvECXk = the slot-0xe97ea8 import record (never guessed).
    uint64_t nid = 0;
    if (nids::NidValueFrom11("bX5IbRvECXk", &nid)) {
        reg->RegisterFn({"libSceGnmDriver", "libSceGnmDriver", nid},
                        &GnmDingDong);
    }
}

}  // namespace fl::hle
