#include "loader/bootstrap.h"

#include <cstring>

namespace fl::loader {
namespace {

bool IsPowerOfTwo(uint64_t v) {
    return v != 0 && (v & (v - 1)) == 0;
}

uint64_t RoundUp(uint64_t v, uint64_t a) {
    return (v + a - 1) & ~(a - 1);
}

}  // namespace

bool BuildTlsBlock(mem::AddressSpace& as, uint64_t blockVaddr, uint64_t blockSize,
                   std::span<const uint8_t> templateBytes, uint64_t memSize, uint64_t align,
                   TlsBlock* out, std::string* err) {
    *out = TlsBlock{};
    if (blockSize == 0 || !IsPowerOfTwo(align) || align > 0x10000) {
        *err = "TLS block: bad size/alignment";
        return false;
    }
    if (memSize < templateBytes.size()) {
        *err = "TLS template larger than memory size";
        return false;
    }
    const uint64_t dataSize = RoundUp(memSize, align);
    if (dataSize < memSize) {  // overflow
        *err = "TLS size overflow";
        return false;
    }
    const uint64_t tp = RoundUp(blockVaddr + dataSize, 16);
    if (tp < blockVaddr || tp + sizeof(Tcb) < tp || tp + sizeof(Tcb) > blockVaddr + blockSize) {
        *err = "TLS block too small for image + TCB";
        return false;
    }
    if (!as.Commit(blockVaddr, blockSize, mem::Prot::ReadWrite)) {
        *err = "TLS block: cannot commit address range";
        return false;
    }
    if (!templateBytes.empty() &&
        !as.WriteBytes(blockVaddr, templateBytes)) {
        *err = "TLS template write failed";
        return false;
    }
    Tcb* tcb = reinterpret_cast<Tcb*>(as.Translate(tp));
    if (tcb == nullptr) {
        *err = "TLS TCB translate failed";
        return false;
    }
    std::memset(tcb, 0, sizeof(Tcb));
    tcb->self = tcb;  // fs:[0x0] self-pointer (host address)
    out->tpVaddr = tp;
    out->tcbHost = tcb;
    return true;
}

bool SupportsEntryInvocation() {
#if defined(__x86_64__) && (defined(__clang__) || defined(__GNUC__))
    return true;
#else
    return false;
#endif
}

bool InvokeEntry(uint64_t entryHost, EntryParams* params, void (FL_SYSV_ABI* exitFn)()) {
#if defined(__x86_64__) && (defined(__clang__) || defined(__GNUC__))
    // Kernel-style transfer (shadPS4 GPL RunMainEntry, adapted): the two
    // leading qwords of EntryParams are pushed like the kernel does, then
    // the entry is JMPped to. The synthetic return label lets fixture
    // entries (`add rsp, 16; ret`) come back; the 128-byte offset keeps
    // pushes out of the caller's red zone.
    // andq $-16, %rsp aligns; the three pushes below (synthetic return,
    // argv[0], argc) then leave rsp = 8 (mod 16) at the guest's entry — the
    // standard called-function convention Sony's codegen assumes. (The
    // inherited shadPS4 snippet had one EXTRA subq $8 that left entry rsp
    // 0 (mod 16); every game->HLE call then arrived misaligned and stub
    // locals spilled with movaps #GP'd. Found at the instruction level in
    // the first real-eboot smoke: crash at `movaps %xmm0, -0x40(%rbp)`.)
    asm volatile(
        "subq $128, %%rsp\n\t"
        "pushq %%rbp\n\t"
        "movq %%rsp, %%rbp\n\t"
        "andq $-16, %%rsp\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"  // synthetic return address
        "pushq 8(%[p])\n\t"  // params->argv[0] (second qword)
        "pushq 0(%[p])\n\t"  // params->argc (first qword)
        "movq %[p], %%rdi\n\t"
        "movq %[x], %%rsi\n\t"
        "jmpq *%[e]\n\t"
        "1:\n\t"
        "movq %%rbp, %%rsp\n\t"
        "popq %%rbp\n\t"
        "addq $128, %%rsp\n\t"
        :
        : [p] "r"(params), [x] "r"(exitFn), [e] "r"(entryHost)
        : "rax", "rdi", "rsi", "memory");
    return true;
#else
    (void)entryHost;
    (void)params;
    (void)exitFn;
    return false;  // entry invocation needs clang-cl/gcc (ADR-003)
#endif
}

}  // namespace fl::loader
