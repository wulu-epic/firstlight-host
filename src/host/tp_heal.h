// TP-heal policy: decides when a fault is a spurious thread-pointer loss.
// Windows destroys a wrfsbase-set FS.base on waitable transitions and async
// callbacks (see tests/host_tp_test.cpp, ADR-013); the guest's TLS accesses
// are FS-prefixed, so such a fault is healable by restoring the TP.
#pragma once

namespace fl::host {

// True when the instruction at `code` begins with an FS segment prefix
// (0x64), optionally preceded by REX / operand-size / rep prefixes.
// `maxScan` bounds the prefix look-ahead (4 is enough for real codegen).
bool IsFsPrefixedCode(const unsigned char* code, int maxScan = 4);

}  // namespace fl::host
