// G12-153: the flow-plan computation. See gcn_spirv_flow.h for the
// contract. The branch targets derive from the SOPP simm16
// (target = dword + 1 + signed(simm16)); the exit convention for the
// one supported loop shape comes from the #11 menu shader's measured
// stream (the exec &= (i < N) shrink before the execnz exit).

#include "shaders/gcn_spirv_flow.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace fl::shaders {
namespace {

constexpr uint32_t kSoppBranch = 2;

void TraceBranchFail(uint32_t at, uint32_t op, const char* what, int64_t v) {
    if (std::getenv("FL_FLOW_TRACE") == nullptr) return;
    std::fprintf(stderr, "flow: branch d%u op %u %s %lld\n", at, op, what,
                 static_cast<long long>(v));
}

}  // namespace

bool PlanFlow(const GcnInst* insts, const uint32_t* dwords, uint32_t count,
              FlowPlan* plan) {
    if (insts == nullptr || dwords == nullptr || plan == nullptr) return false;
    plan->branches.clear();
    plan->loops.clear();
    plan->blockStarts.clear();    for (uint32_t i = 0; i < count; ++i) {
        const GcnInst& inst = insts[i];
        if (inst.encoding != InstEncoding::SOPP) continue;
        switch (inst.opcode) {
        case 0:  // s_nop
        case 1:  // s_endpgm
        case 12: // s_waitcnt
        case 22: // s_ttracedata: a profiling trace emission, no-op for
                 // rendering (the LDR display copy opens with it,
                 // G12-347)
            continue;
        case 5:
        case 6:
        case 7:
        case 8:
        case kSoppBranch:
            break;
        default:
            // The scc branches (3/4), the hazard/cdbgpriority family
            // (9) and the setprio-group (23-26) stay fail-closed.
            if (std::getenv("FL_FLOW_TRACE") != nullptr)
                std::fprintf(stderr, "flow: unsupported SOPP op %u at d%u\n",
                             inst.opcode, dwords[i]);
            return false;
        }
        FlowBranch b{};
        b.at = dwords[i];
        b.opcode = inst.opcode;
        const int32_t simm =
            static_cast<int32_t>(static_cast<int16_t>(inst.hex & 0xFFFFu));
        const int64_t target =
            static_cast<int64_t>(b.at) + 1 + static_cast<int64_t>(simm);
        if (target <= 0 || target >= dwords[count]) {
            TraceBranchFail(b.at, inst.opcode, "target out of range", target);
            return false;
        }
        // The target must be an instruction boundary.
        bool boundary = false;
        for (uint32_t k = 0; k < count; ++k) {
            if (dwords[k] == static_cast<uint32_t>(target)) {
                boundary = true;
                break;
            }
        }
        if (!boundary) {
            TraceBranchFail(b.at, inst.opcode, "target not an inst boundary",
                            target);
            return false;
        }
        b.target = static_cast<uint32_t>(target);
        plan->branches.push_back(b);
    }
    // The loop shape: every s_branch is a back-edge; at most one loop.
    for (const FlowBranch& b : plan->branches) {
        if (b.opcode != kSoppBranch) {
            // The conditional branches jump forward only.
            if (b.target <= b.at) {
                TraceBranchFail(b.at, b.opcode, "conditional not forward",
                                b.target);
                return false;
            }
            continue;
        }
        if (b.target >= b.at) {
            TraceBranchFail(b.at, b.opcode, "s_branch not a back-edge",
                            b.target);
            return false;
        }
        if (!plan->loops.empty()) return false;  // no nested loops
        FlowLoop l{};
        l.head = b.target;
        l.backEdge = b.at;
        l.exitTarget = b.at + 1;
        plan->loops.push_back(l);
    }
    if (!plan->loops.empty()) {
        const FlowLoop& l = plan->loops[0];
        for (const FlowBranch& b : plan->branches) {
            if (b.opcode == kSoppBranch) continue;
            const bool inside = b.at >= l.head && b.at < l.backEdge;
            if (inside) {
                // The loop's interior conditionals are exits to the
                // one shared post-loop dword.
                if (b.target != l.exitTarget) {
                    TraceBranchFail(b.at, b.opcode, "in-loop exit != exitTarget",
                                    b.target);
                    return false;
                }
            } else if (b.target > l.head && b.target <= l.backEdge) {
                TraceBranchFail(b.at, b.opcode, "outside entry into loop",
                                b.target);
                return false;  // no entry into the loop's middle
            }
        }
    }
    // A branch-free stream stays on the straight-line path: the
    // SSA-tracking translator is the proven bit-identical route, and
    // the flow mode only earns its keep once branches exist.
    if (plan->branches.empty()) {
        plan->blockStarts.clear();
        return false;
    }
    plan->blockStarts.push_back(0);
    for (const FlowBranch& b : plan->branches) {
        plan->blockStarts.push_back(b.at + 1);
        plan->blockStarts.push_back(b.target);
    }
    for (const FlowLoop& l : plan->loops) {
        plan->blockStarts.push_back(l.head);
        plan->blockStarts.push_back(l.head + 1);
        plan->blockStarts.push_back(l.exitTarget);
    }
    std::sort(plan->blockStarts.begin(), plan->blockStarts.end());
    plan->blockStarts.erase(
        std::unique(plan->blockStarts.begin(), plan->blockStarts.end()),
        plan->blockStarts.end());
    return true;
}

bool IsBlockStart(const FlowPlan& plan, uint32_t at) {
    return std::binary_search(plan.blockStarts.begin(),
                              plan.blockStarts.end(), at);
}

}  // namespace fl::shaders
