#pragma once
#include <cstdint>
#include <map>
#include <span>
#include <string>

namespace fl::mem {

// Process address space for the game's native code. Guest vaddrs are recorded
// (riprelative layout inside a segment must be preserved), backed by host
// pages that can be made executable (the loader runs game code directly).

enum class Prot { ReadWrite, ReadWriteExecute };

class AddressSpace {
public:
    AddressSpace() = default;
    ~AddressSpace();
    AddressSpace(const AddressSpace&) = delete;
    AddressSpace& operator=(const AddressSpace&) = delete;

    // Commits [vaddr, vaddr+size) of host memory. Refuses overlaps and
    // zero-size requests. Size is rounded up to page granularity.
    bool Commit(uint64_t vaddr, uint64_t size, Prot prot, std::string* err = nullptr);

    // Host pointer for a guest vaddr, or nullptr when unmapped.
    uint8_t* Translate(uint64_t vaddr) const;

    // Copies bytes to a guest vaddr. False when the range is not fully mapped.
    bool WriteBytes(uint64_t vaddr, std::span<const uint8_t> src);

    // Changes host-page protection of a committed mapping (whole range must
    // lie inside one mapping).
    bool Protect(uint64_t vaddr, uint64_t size, Prot prot);

    // Reports the mapping containing vaddr. False when unmapped.
    bool Lookup(uint64_t vaddr, uint64_t* start, uint64_t* size, Prot* prot) const;

    // Total committed bytes (page granularity), for tests and accounting.
    uint64_t Size() const;

  private:
    struct Mapping {
        uint64_t vaddr = 0;
        uint64_t size = 0;  // page-rounded
        uint8_t* host = nullptr;
        Prot prot = Prot::ReadWrite;
    };
    std::map<uint64_t, Mapping> mappings_;  // keyed by vaddr
    uint64_t total_ = 0;
};

}  // namespace fl::mem
