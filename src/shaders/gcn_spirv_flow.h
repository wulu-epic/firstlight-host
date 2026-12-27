// G12-153: the structured control-flow plan for the producer shader
// streams that carry branches (the atlas chain's #11 menu shader:
// a 100-iteration sampling loop with early-outs). Fail-closed: only
// the shapes below are planned, everything else rejects the
// translation:
// - the forward conditional branches (SOPP 5-8): a skip-selection
//   whose then-arm is the merge target;
// - at most one loop: an s_branch or SCC back-edge to an earlier dword; the
//   loop's exits are the conditionals inside the body targeting the
//   dword right after the back-edge;
// - no entries into a loop body from outside, no nested loops.
// All indices are CODE-DWORD offsets (the SOPP simm16 counts dwords),
// not instruction ordinals.
#pragma once

#include <cstdint>
#include <vector>

#include "shaders/gcn_inst.h"

namespace fl::shaders {

struct FlowBranch {
    uint32_t at;      // the dword offset of the branch instruction
    uint32_t target;  // the dword offset of the target instruction
    uint32_t opcode;  // the SOPP opcode (2 = branch, 5-8 = conditional)
};

struct FlowLoop {
    uint32_t head;       // the back-edge target (the loop top dword)
    uint32_t backEdge;   // the branch dword closing the body
    uint32_t exitTarget; // the post-loop dword (backEdge + 1)
};

struct FlowPlan {
    std::vector<FlowBranch> branches;
    std::vector<FlowLoop> loops;
    std::vector<uint32_t> blockStarts;  // sorted, unique
};

// Walks the decoded instruction list and plans the CFG. dwords[i] =
// the code-dword offset of instruction i (monotone). Returns false
// when the stream uses an unsupported shape.
bool PlanFlow(const GcnInst* insts, const uint32_t* dwords, uint32_t count,
              FlowPlan* plan);

bool IsBlockStart(const FlowPlan& plan, uint32_t at);

}  // namespace fl::shaders
