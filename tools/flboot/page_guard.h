// tools/flboot/page_guard.h
//
// G7-52 one-shot page guard: arm PAGE_GUARD on the host page backing a
// guest VA so the FIRST access after arming logs its RIP and access kind.
// Used to name the writer that zeroes the GNM fence-table cell
// (guest 0xf2e0b0) in the death window.
#ifndef FL_TOOLS_FLBOOT_PAGE_GUARD_H_
#define FL_TOOLS_FLBOOT_PAGE_GUARD_H_

#include <cstdint>

namespace fl::diag {

// Arms a one-shot guard on the 4K page containing the given GUEST VA and
// installs the VEH handler.  Returns false when the page is not committed
// or the handler could not be installed.
bool ArmOneShotPageGuard(uint64_t guestVa);

// Disarms (restores the original protection) and removes the handler.
void DisarmOneShotPageGuard();

}  // namespace fl::diag

#endif  // FL_TOOLS_FLBOOT_PAGE_GUARD_H_
