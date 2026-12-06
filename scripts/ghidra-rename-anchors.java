// Script: one-shot durable renames of fully-verified anchor functions.
// Addresses + names sourced from PROGRESS.md ledger rows (FACT entries only).
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

public class GhidraRenames extends GhidraScript {
    private void rn(String addrStr, String name) throws Exception {
        Address a = currentProgram.getAddressFactory().getAddress(addrStr);
        Function f = getFunctionAt(a);
        if (f == null) { println("MISS " + addrStr + " (no function)"); return; }
        String old = f.getName();
        f.setName(name, ghidra.program.model.symbol.SourceType.USER_DEFINED);
        println("OK " + addrStr + ": " + old + " -> " + name);
    }
    // Durable decompiler comment for a FUNCTION ENTRY plate (L136 worklist:
    // pin the decoded field contracts where the decompiler shows them).
    private void cm(String addrStr, String comment) throws Exception {
        Address a = currentProgram.getAddressFactory().getAddress(addrStr);
        Function f = getFunctionAt(a);
        if (f == null) { println("CMISS " + addrStr); return; }
        String base = f.getComment() == null ? "" : f.getComment() + "\n";
        // Idempotent: skip if this round's marker text is already present.
        if (f.getComment() != null && f.getComment().contains(comment.split("\n")[0])) {
            println("CSKIP " + addrStr);
            return;
        }
        String merged = base + comment;
        f.setComment(merged);
        println("CM " + addrStr + " lines=" + merged.split("\n").length);
    }
    @Override
    public void run() throws Exception {
        // L133/L135: fence-wait contract, gn125 decompile + MCP cross-validated
        rn("002388c0", "GNM_FenceWait_002388c0");
        rn("0060bb40", "GNM_Delay50us_0060bb40");
        rn("00709840", "GNM_FenceEmit_00709840");
        // L131: NAL read pump, full contract verified
        rn("002ff9f0", "NAL_ReadPump_002ff9f0");
        // L129: slicing driver + request ctor
        rn("002ffc70", "NAL_SlicingDriver_002ffc70");
        rn("002fa260", "NAL_RequestCtor_002fa260");
        // L102/L118: movie submit flow entry
        rn("002f4e40", "NAL_MovieSubmit_002f4e40");
        // NAL scanner ( Investigation 9 chain)
        rn("002ff5c0", "NAL_Scanner_002ff5c0");
        rn("002f6020", "NAL_DecodeKick_002f6020");

        // ---- L136 worklist round 2 (2026-12-06) ----
        // L63 + decompile: the (B)-op query contract (+0x7c==0 && +0x80<2
        // -> 1 in-progress; else +0x7c); param_3 != 0 additionally runs the
        // op's state executor under the +0x10 lock.
        rn("00201bf0", "OP_QueryExec_00201bf0");
        // L63: the same query without the execute option.
        rn("00201c50", "OP_QuerySync_00201c50");
        // L63/L64 + decompile: the op STATE executor (switch on op+0x80,
        // cases 0..3 handlers, gate flags at +0xf0, +0x84 result code).
        rn("00201a10", "OP_StateExec_00201a10");
        // L64: THE (B)-op phase machine (session, op, x, NEWPHASE, ctx):
        // -1 reset, 0 queued (builds the read request), 2 reading, 6 error.
        rn("00201810", "OP_PhaseMachine_00201810");
        // L78/L82 + decompile: the work-unit stage machine (switch on
        // work+0x10c, cases 0..3; counters +0x10/+0x114; stage-1 gate =
        // req+0x13d bit0 -> stage 2).
        rn("00216270", "WORK_StageMachine_00216270");
        // L104(a): the work-unit ctor (624 bytes, pool).
        rn("002140e0", "WORK_Ctor_002140e0");
        // L104(c): the work completion predicate (stage==1 -> the child
        // chunk list at work+0x18 against +0xf8 total; else stage<1).
        rn("00215080", "WORK_CompletionCheck_00215080");
        // L131: the read pump's read call (its out-param = the bytes
        // actually read; req+0x25a8 accumulates it).
        rn("002168d0", "NAL_ReadExec_002168d0");
        // Ledger line 155 + L142: the videodec pump (the MovieDecoder
        // thread's loop; its body calls the decode kick at 0x2f7d08).
        rn("002f7bb0", "NAL_VideoPump_002f7bb0");
        // L104(d): the movie registry pump (req+0x38 state switch, cases
        // 0/3/4/5/6/7; case 0 -> the state transitioner).
        rn("002f97b0", "REQ_RegistryPump_002f97b0");
        // L104(e): THE request state transitioner (unlink from the
        // per-state list at registry+0xa8+state*0x10, re-set req+0x38,
        // re-link; state 1 = priority-ordered via FUN_002f4e20).
        rn("002f9160", "REQ_Transitioner_002f9160");
        // L104: the 1->2 stepper (the create flow; also ledger line 155).
        rn("002f7f00", "REQ_Stepper12_002f7f00");
        // L104: the movie worker's pop (the priority-bucket scan).
        rn("002faa40", "WORKER_Pop_002faa40");
        // L104: the dedicated movie worker thread.
        rn("002f7a80", "WORKER_Thread_002f7a80");
        // L62 + decompile: the item's workload-completion comparator
        // (item+0x74 = the mirror; success = workload+0x88 == item+0x70
        // (wanted); the bound item at workload+0xe0 gates the run).
        rn("00386e90", "OP_CompletionCmp_00386e90");
        // L137: the frame submitter (spins at 0x18dc3a until the GPU ring
        // read pointer *(obj+0x1ba0) comes within 7 dwords of the write
        // cursor; the management ring = base +0x1bb0, cap +0x1be8).
        rn("0018da50", "GNM_FrameSubmitter_0018da50");

        // ---- L136 worklist round 2: decoded field contracts as comments ----
        // L131/L142: the read pump's request layout.
        cm("002ff9f0", "NAL_READ PUMP CONTRACT (L131, L142):\n"
            + "req+0x008 = STREAM BUFFER BASE (reads fill req+0x8 + cursor)\n"
            + "req+0x01c (int) = the read cursor\n"
            + "req+0x25a0 = the scan buffer (AUTO-SET = the first read's dest)\n"
            + "req+0x25a8 = accumulated bytes read (FUN_002168d0 out-param)\n"
            + "read chunk = min(0x40000, remaining); done when < 0x8000 left\n"
            + "req+0x1bb8 (u64, +0x4b4 dwords in) = the scan-buffer back-pointer\n"
            + "(L142) the decode AU it feeds = {u32 size@+0, u64 ptr@+8}.");
        // Investigation 9: the slicing driver's sub-queue.
        cm("002ffc70", "NAL_SLICING DRIVER (Investigation 9): 200-slot queue at\n"
            + "req+0x28, stride 0x30; counters req+0x25b0 (filled) / req+0x25b4\n"
            + "(consumed); pumped from the frame loop at frame rate.");
        // L133/L137: the fence-wait contract.
        cm("002388c0", "GNM FENCE WAIT (L133, L137): while (tbl[slot] < target)\n"
            + "spin(0x32); table = *(void**)(kLoadBias+0xF2E0B0); slot at\n"
            + "obj+0x124; target at obj+0x130; the instant-GPU advances the\n"
            + "table cell kGnmFenceTableCellGuestVa=0xF2E0B0 by executing the\n"
            + "queue's management ring (base obj+0x1bb0, cursor +0x1bc0,\n"
            + "cap +0x1be8; frame writer at obj+0x1dca0).");
        // L62/L141: the completion comparator.
        cm("00386e90", "OP COMPLETION COMPARATOR (L62, L141): item+0x74 = the\n"
            + "workload-completion mirror; success = workload+0x88 == item+0x70\n"
            + "(wanted); the bound item sits at workload+0xe0; the loader FSM\n"
            + "(FUN_00386e90's caller context) advances only when this says 0.");
        // L78/L82: the stage machine.
        cm("00216270", "WORK STAGE MACHINE (L78, L82): stage = work+0x10c (-1 at\n"
            + "birth); counters work+0x10 / work+0x114; stage 0 = FUN_00219090\n"
            + "(branches on req+0x13d bit0); stage 1 = the flag gate (bit0 set\n"
            + "-> stage 2, clears +0xf8/+0x128); stage 2 = FUN_002191d0;\n"
            + "stage 3 = FUN_002195f0.");
        // L64: the (B)-op phase machine.
        cm("00201810", "OP PHASE MACHINE (L64): (session, op, x, NEWPHASE, ctx).\n"
            + "phase -1 = reset; 0 = queued (builds the read request via\n"
            + "FUN_001fee60 + FUN_001ffa20 dispatch); 2 = reading (FUN_00202070\n"
            + "I/O issue); 6 = error (auto-ret 7); op+0x7c = the status the\n"
            + "queries read; op+0x80 = the phase.");
        // L137: the frame submitter.
        cm("0018da50", "GNM FRAME SUBMITTER (L137): spins at 0x18dc3a until the GPU\n"
            + "ring read pointer *(int*)(obj+0x1ba0) comes within 7 dwords of\n"
            + "the write cursor, then writes the frame's command buffers into\n"
            + "the ring; the instant-GPU consumes them (L137/L138).");
    }
}
