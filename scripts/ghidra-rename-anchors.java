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
    }
}
