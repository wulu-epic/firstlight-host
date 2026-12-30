#include "gpu/ui_compute_guest.h"

#include <cstring>

#include "gpu/vertex_memo.h"

#include "hle/libgnm_queue.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fl::gpu {
namespace {

bool MappedGuestRange(uint64_t address, size_t size, bool write) {
    if (!size || address < 0x1000000 || address >= 0x1c4000000ull ||
        size > 0x1c4000000ull - address) return false;
#ifdef _WIN32
    const uint64_t end = address + size;
    while (address < end) {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region)) ||
            region.State != MEM_COMMIT || (region.Protect & PAGE_GUARD)) return false;
        const DWORD protection = region.Protect & 0xff;
        const bool writable = protection == PAGE_READWRITE || protection == PAGE_WRITECOPY;
        const bool readable = writable || protection == PAGE_READONLY ||
            protection == PAGE_EXECUTE_READ || protection == PAGE_EXECUTE_READWRITE;
        if (!(write ? writable : readable)) return false;
        const uint64_t regionEnd = reinterpret_cast<uint64_t>(region.BaseAddress) + region.RegionSize;
        if (regionEnd <= address) return false;
        address = regionEnd;
    }
    return true;
#else
    return !write && fl::hle::ReadableRange(address, size);
#endif
}

}  // namespace

bool GuestComputeMemory::Read(uint64_t address, std::span<uint32_t> words) {
    if (!MappedGuestRange(address, words.size_bytes(), false)) {
        rejectedAddress = address;
        return false;
    }
    std::memcpy(words.data(), reinterpret_cast<const void*>(address), words.size_bytes());
    // Record AFTER the copy: the record must carry the bytes as read,
    // not the caller's (possibly uninitialized) buffer state. Gap
    // tolerance: a read landing within 256 bytes of the previous
    // record extends it - with the hole's TRUE bytes copied from guest
    // memory (zero-filled holes would never verify: any nonzero real
    // byte makes the unit permanently stale and the mesh re-stores
    // every frame). An unmapped hole is not merged across.
    if (readRecord != nullptr && !words.empty()) {
        constexpr uint64_t kRecordGapBytes = 256;
        if (!readRecord->empty()) {
            auto& last = readRecord->back();
            const uint64_t end = last.address + last.data.size() * 4;
            const uint64_t gapBytes = address - end;
            bool extended = false;
            if (address >= end && gapBytes <= kRecordGapBytes &&
                gapBytes % 4 == 0 &&
                (gapBytes == 0 || MappedGuestRange(end, gapBytes, false))) {
                    last.data.resize(last.data.size() + gapBytes / 4);
                    std::memcpy(last.data.data() + last.data.size() - gapBytes / 4,
                                reinterpret_cast<const void*>(end), gapBytes);
                    last.data.insert(last.data.end(), words.begin(), words.end());
                    extended = true;
            }
            if (!extended) {
                readRecord->push_back(
                    {address, {words.begin(), words.end()}});
            }
        } else {
            readRecord->push_back({address, {words.begin(), words.end()}});
        }
    }
    return true;
}

bool GuestComputeMemory::Commit(std::span<const shaders::ComputeWrite> writes) {
    for (const auto& write : writes) {
        if (!MappedGuestRange(write.address, sizeof(uint32_t), true)) {
            rejectedAddress = write.address;
            return false;
        }
    }
    for (const auto& write : writes)
        std::memcpy(reinterpret_cast<void*>(write.address), &write.value, sizeof(write.value));
    return true;
}

std::span<const uint32_t> GuestShader(uint64_t address) {
    constexpr uint32_t capacity = 2048;
    if (!MappedGuestRange(address, capacity * sizeof(uint32_t), false)) return {};
    const auto* code = reinterpret_cast<const uint32_t*>(address);
    const uint32_t tail = fl::shaders::BinaryInfoOffset(code, capacity);
    if (tail == fl::shaders::kBinaryInfoNotFound) return {};
    const uint32_t end = fl::shaders::WalkInstructionsToEndpgm(code, tail, true);
    if (end >= tail) return {};
    return {code, end + 1};
}

std::vector<uint32_t> InlineUiVertexFetch(std::span<const uint32_t> program,
                                          uint64_t fetchAddress, GuestComputeMemory& memory,
                                          bool extendedFetch) {
    if (program.size() < 4 || program[2] != 0xbe802100u) return {};
    std::array<uint32_t, 32> words{};
    const auto fetch = std::span(words).first(extendedFetch ? 32 : 16);
    if (!memory.Read(fetchAddress, fetch)) return {};
    for (size_t i = 0; i < fetch.size();) {
        if (fetch[i] == 0xbe802000u) {
            // S_SWAPPC uses s0:s1 to return from the fetch routine.
            std::vector<uint32_t> inlined(program.begin(), program.begin() + 2);
            inlined.insert(inlined.end(), fetch.begin(), fetch.begin() + i);
            inlined.insert(inlined.end(), program.begin() + 3, program.end());
            return inlined;
        }
        const auto inst = shaders::DecodeInstruction(fetch.data() + i, static_cast<uint32_t>(fetch.size() - i));
        if (!inst.lengthDwords || i + inst.lengthDwords > fetch.size() ||
            (inst.encoding != shaders::InstEncoding::SMRD && inst.encoding != shaders::InstEncoding::MUBUF &&
             (inst.encoding != shaders::InstEncoding::SOPP || inst.opcode != 12))) return {};
        i += inst.lengthDwords;
    }
    return {};
}

}  // namespace fl::gpu
