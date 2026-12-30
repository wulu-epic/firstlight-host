#include "gpu/vertex_memo.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>

#include "base/fl_timer.h"
#include "base/log.h"

namespace fl::gpu {
namespace {

constexpr size_t kMaxEntriesPerSite = 128;
// Entries whose recorded input set is huge are not memoized: a vertex
// replay that re-reads megabytes per lookup is cheaper to just run.
constexpr size_t kMaxRecordedBytesPerEntry = 2u << 20;
// A recorded read classifies into identity word i when its address
// falls inside [identity[i], identity[i] + kRemapSpan). The per-frame
// descriptor tables measured well under this bound.
constexpr uint64_t kRemapSpan = 4096;
// The guest address range descriptor words live in (MappedGuestRange's
// own law): words outside it are content, not addresses.
constexpr uint64_t kGuestAddrLow = 0x1000000;
constexpr uint64_t kGuestAddrHigh = 0x1c4000000;

bool IsGuestAddress(uint32_t word) {
    const uint64_t value = word;
    return value >= kGuestAddrLow && value < kGuestAddrHigh;
}

std::unordered_map<uint64_t, std::vector<VertexMemoEntry>>& MemoSites() {
    static std::unordered_map<uint64_t, std::vector<VertexMemoEntry>> sites;
    return sites;
}

uint64_t& UseTick() {
    static uint64_t tick = 0;
    return tick;
}

bool SameWords(std::span<const uint32_t> a, const std::vector<uint32_t>& b) {
    return a.size() == b.size() &&
           (a.empty() || std::memcmp(a.data(), b.data(), a.size() * 4) == 0);
}

// Which identity word does this read derive from? The smallest word
// position whose stored value is a guest address covering the read.
uint32_t ClassifyRead(uint64_t address, std::span<const uint32_t> identity) {
    for (uint32_t i = 0; i < identity.size(); ++i) {
        const uint64_t base = identity[i];
        if (!IsGuestAddress(identity[i])) continue;
        if (address >= base && address < base + kRemapSpan) return i;
    }
    return UINT32_MAX;
}

// Coalesce same-class records into verification units. Records arrive
// in read order; a unit extends while the class holds and the records
// are exactly contiguous (the recorder already merges small gaps with
// TRUE hole bytes - units never zero-fill, so every compared byte is
// one the replay could have consumed).
std::vector<MemoVerifyUnit> BuildVerifyUnits(
    const std::vector<GuestReadRecord>& reads,
    std::span<const uint32_t> identity) {
    std::vector<MemoVerifyUnit> units;
    for (const auto& record : reads) {
        const uint32_t wordIndex = ClassifyRead(record.address, identity);
        if (!units.empty()) {
            auto& last = units.back();
            const uint64_t end =
                last.address + last.data.size() * 4;
            if (last.wordIndex == wordIndex && record.address == end) {
                last.data.insert(last.data.end(), record.data.begin(),
                                 record.data.end());
                continue;
            }
        }
        units.push_back({wordIndex, record.address,
                         {record.data.begin(), record.data.end()}});
    }
    return units;
}

}  // namespace

VertexMemoEntry* LookupVertexMemo(uint64_t site, std::span<const uint32_t> code,
                                  std::span<const uint32_t> identity,
                                  shaders::ComputeMemory& verify) {
    auto& entries = MemoSites()[site];
    ++UseTick();
    for (auto& entry : entries) {
        if (!SameWords(code, entry.codeWords)) continue;
        // The key: non-address identity words must match exactly.
        // Address-valued positions (either side) are excluded - the
        // engine re-homes its per-frame tables every flip; the verify
        // units re-read their CONTENT at the current address instead.
        bool keyMatch = entry.identityWords.size() == identity.size();
        if (keyMatch) {
            for (size_t i = 0; i < identity.size(); ++i) {
                if (IsGuestAddress(entry.identityWords[i]) ||
                    IsGuestAddress(identity[i]))
                    continue;
                if (entry.identityWords[i] != identity[i]) {
                    keyMatch = false;
                    break;
                }
            }
        }
        if (!keyMatch) continue;
        fl::diag::Count(fl::diag::kCountMemoHit);
        bool fresh = true;
        for (const auto& unit : entry.verifyUnits) {
            uint64_t address = unit.address;
            if (unit.wordIndex != UINT32_MAX) {
                const uint64_t storedBase = entry.identityWords[unit.wordIndex];
                const uint64_t currentBase = identity[unit.wordIndex];
                if (IsGuestAddress(identity[unit.wordIndex]) &&
                    currentBase != storedBase) {
                    address = currentBase + (unit.address - storedBase);
                }
            }
            std::vector<uint32_t> current(unit.data.size());
            if (!verify.Read(address, current) ||
                std::memcmp(current.data(), unit.data.data(),
                            unit.data.size() * 4) != 0) {
                // Bounded diagnostic: WHICH verify unit went stale (the
                // remap design's failure evidence - a unit that should
                // have remapped but did not, or genuinely changed data).
                static unsigned staleLogged = 0;
                if (staleLogged++ < 12) {
                    const bool readOk = !verify.Read(address, current);
                    FL_LOG("[vertex-memo] stale site=%llu unit=%u/%zu word=%u addr=%llx->%llx "
                           "read=%d head=%08x exp=%08x words=%zu",
                           static_cast<unsigned long long>(site),
                           static_cast<unsigned>(&unit - entry.verifyUnits.data()),
                           entry.verifyUnits.size(), unit.wordIndex,
                           static_cast<unsigned long long>(unit.address),
                           static_cast<unsigned long long>(address),
                           readOk ? 0 : 1,
                           current.empty() ? 0 : current[0],
                           unit.data.empty() ? 0 : unit.data[0],
                           unit.data.size());
                }
                fresh = false;
                break;
            }
        }
        if (!fresh) break;  // stale: the caller re-runs and re-stores
        fl::diag::Count(fl::diag::kCountMemoFresh);
        entry.lastUse = UseTick();
        return &entry;
    }
    fl::diag::Count(fl::diag::kCountMemoMiss);
    return nullptr;
}

void StoreVertexMemo(uint64_t site, std::span<const uint32_t> code,
                     std::span<const uint32_t> identity,
                     std::vector<GuestReadRecord> reads,
                     VertexMemoResult result) {
    size_t totalBytes = 0;
    for (const auto& record : reads) totalBytes += record.data.size() * 4;
    if (totalBytes > kMaxRecordedBytesPerEntry) return;
    auto& entries = MemoSites()[site];
    for (auto& entry : entries) {
        if (SameWords(code, entry.codeWords) &&
            SameWords(identity, entry.identityWords)) {
            entry.verifyUnits = BuildVerifyUnits(reads, identity);
            entry.result = std::move(result);
            entry.lastUse = UseTick();
            return;
        }
    }
    if (entries.size() >= kMaxEntriesPerSite) {
        const auto victim = std::min_element(
            entries.begin(), entries.end(),
            [](const VertexMemoEntry& a, const VertexMemoEntry& b) {
                return a.lastUse < b.lastUse;
            });
        entries.erase(victim);
    }
    VertexMemoEntry entry;
    entry.codeWords.assign(code.begin(), code.end());
    entry.identityWords.assign(identity.begin(), identity.end());
    entry.verifyUnits = BuildVerifyUnits(reads, identity);
    entry.result = std::move(result);
    entry.lastUse = UseTick();
    entries.push_back(std::move(entry));
}

}  // namespace fl::gpu
