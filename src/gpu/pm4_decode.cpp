// G1 (Phase 3 goal ladder): the PM4 stream decoder. Turns a command
// buffer's dwords into typed Pm4Packet deliveries on an ICommandSink.
// ALIGNMENT LAW (measured live, g203 cb[1] hand-decode: ~25 consecutive
// packets landed on headers; E67/L133/L138's validated packet set): a
// type-3 packet's PAYLOAD is count+1 dwords - the header's count field
// (bits 27:16) = payload-1. A count-0 packet (the 0xC0001000 NOP shape,
// opcode 0x10) still carries ONE pad dword. Type-0 packets: reg offset
// in bits 15:0 (dword units), the same count field, payload = count+1.
// A packet whose payload overruns the buffer ends the walk cleanly
// (truncated tail, e.g. the 0xcbe82000 pred packet some CBs end with).
#include "gpu/pm4_decode.h"

#include <cstdio>

#include "base/log.h"
#include <cstring>

namespace fl::gpu {
namespace {

struct NameEntry {
    uint32_t opcode;
    const char* name;
};
// The live-validated set (libgnm_queue's measured contracts) plus the
// census families whose payload SHAPE matched the conventional GFX PM4
// table (0x2A one-dword index type, 0x79 {reg, val}). Names come from
// the AMD PM4 opcode table (shadPS4 AmdGpu::PM4ItOpcode) - E127 fixed
// the 0x69/0x76 swap and the 0x40/0x47/0x48/0x49/0x50/0x58 names.
constexpr NameEntry kNames[] = {
    {0x10, "NOP"},              // count-0 shape = the platform NOP pad
    {0x11, "SET_BASE"},
    {0x15, "DISPATCH_DIRECT"},  // compute group dimensions and initiator
    {0x20, "unk-0x20"},         // the pred CB-tail packet (g203)
    {0x24, "DRAW_INDIRECT"},
    {0x27, "DRAW_INDEX_2"},
    {0x2A, "INDEX_TYPE"},       // (census: 1 payload dword)
    {0x2D, "DRAW_INDEX_AUTO"},  // E-G5.3: {index_count, initiator=2}
    {0x37, "WRITE_DATA"},
    {0x3C, "WAIT_REG_MEM"},     // validated live
    {0x3F, "INDIRECT_BUFFER"},  // (census: {lo, hi, size})
    {0x40, "COPY_DATA"},
    {0x46, "EVENT_WRITE"},
    {0x47, "EVENT_WRITE_EOP"},  // validated live (the fence burst)
    {0x48, "EVENT_WRITE_EOS"},
    {0x49, "RELEASE_MEM"},      // validated live (PS4 wrapper 0x4902)
    {0x50, "DMA_DATA"},
    {0x58, "ACQUIRE_MEM"},
    {0x69, "SET_CONTEXT_REG"},  // E127: rel+0xA000, the CB0-family
    {0x76, "SET_SH_REG"},       // E127: rel+0x2C00, the user-data family
    {0x79, "SET_UCONFIG_REG"},  // (census: {reg, val})
};

bool Type3(uint32_t h) { return (h >> 30) == 3; }
uint32_t Count3(uint32_t h) { return (h >> 16) & 0x3FFF; }
uint32_t Opcode3(uint32_t h) { return (h >> 8) & 0xFF; }
uint32_t Pred3(uint32_t h) { return (h >> 29) & 1; }

// A dword is a plausible packet header when its type/opcode/count fit
// the measured shapes - the resync's acceptance test (bounded, logged).
// TYPE-3 WITH A KNOWN OPCODE ONLY: desync regions are full of data
// dwords that mimic type-0 headers (zeros, small ints - g213's garbage
// cascade came from exactly that), so type-0 candidates are excluded.
bool PlausibleHeader(uint32_t h, size_t remain) {
    if ((h >> 30) != 3) return false;
    const size_t payload = static_cast<size_t>((h >> 16) & 0x3FFF) + 1;
    if (payload > 0x40 || payload + 1 > remain) return false;
    const uint32_t op = (h >> 8) & 0xFF;
    for (const auto& e : kNames) {
        if (e.opcode == op) return true;
    }
    return false;
}

}  // namespace

const char* Pm4OpcodeName(uint32_t opcode) {
    for (const auto& e : kNames) {
        if (e.opcode == opcode) return e.name;
    }
    static char buf[16];
    std::snprintf(buf, sizeof buf, "unk-0x%02x", opcode & 0xFFu);
    return buf;
}

bool Pm4PlausibleHeader(uint32_t header, size_t remain) {
    return PlausibleHeader(header, remain);
}

int Pm4DecodeBuffer(const uint32_t* words, size_t nWords, ICommandSink& sink) {
    if (words == nullptr || nWords == 0) return 0;
    size_t i = 0;
    int delivered = 0;
    while (i < nWords) {
        const uint32_t h = words[i];
        const uint32_t type = h >> 30;
        if (type == 0) {
            // Type-0: direct register write. Same count law (the only
            // live candidate, 0x04380780-class, is still unconfirmed -
            // deliver structurally so the recorder surfaces real ones).
            const uint32_t count = (h >> 16) & 0x3FFF;
            const size_t payload = static_cast<size_t>(count) + 1;
            if (i + 1 + payload > nWords) break;  // truncated tail
            Pm4Packet p{};
            p.header = h;
            p.opcode = 0;
            p.type = 0;
            p.dwords = words + i + 1;
            p.count = static_cast<uint32_t>(payload);
            sink.Packet(p);
            ++delivered;
            i += 1 + payload;
            continue;
        }
        if (type != 3) {
            // Type 1/2 have no observed live shape - skip one dword so
            // the walk never stalls.
            ++i;
            continue;
        }
        // The bare platform NOP (0xC0001000): deliverable under the
        // count law (payload = 1), BUT the engine's own writer also
        // stamps bare NOPs over consumed fence slots whose payload
        // stays intact (g208/g210) - after such a NOP the walk would
        // land mid-payload. So: deliver the NOP, then if the landing
        // dword is implausible, RESYNC - scan ahead (<= 8 dwords) for
        // a plausible header (type-3, known opcode, small count, fits
        // the buffer). Logged so the heuristic is never silent.
        if (h == 0xC0001000u) {
            if (nWords - i < 2) break;
            Pm4Packet np{};
            np.header = h;
            np.opcode = Opcode3(h);
            np.type = 3;
            np.dwords = words + i + 1;
            np.count = 1;
            sink.Packet(np);
            ++delivered;
            i += 2;
            if (i < nWords && !PlausibleHeader(words[i], nWords - i)) {
                for (size_t look = 1; look <= 8 && i + look < nWords; ++look) {
                    if (PlausibleHeader(words[i + look],
                                        nWords - (i + look))) {
                        std::fprintf(
                            stderr,
                            "[fl] [g1-resync] skipped %zu noise dwords\n",
                            look);
                        i += look;
                        break;
                    }
                }
            }
            continue;
        }
        const size_t payload = static_cast<size_t>(Count3(h)) + 1;
        if (i + 1 + payload > nWords) break;  // truncated tail
        Pm4Packet p{};
        p.header = h;
        p.opcode = Opcode3(h);
        p.type = 3;
        p.dwords = words + i + 1;
        p.count = static_cast<uint32_t>(payload);
        // (void)Pred3 - the pred bit stays in p.header for sinks that
        // need it; recorded here so the field is not silently lost.
        (void)Pred3(h);
        sink.Packet(p);
        ++delivered;
        i += 1 + payload;
    }
    return delivered;
}

}  // namespace fl::gpu
