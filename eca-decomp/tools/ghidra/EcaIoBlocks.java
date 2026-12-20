// Ghidra post-analysis script (before EcaIoPtrs / EcaExport): map the hardware register ranges as
// volatile blocks, so the decompiler keeps every access to them (it dropped "dead" stores and merged
// repeated reads of I/O ports, e.g. 0xCDBEC on 0xFE040000). Added after analysis, not in EcaSetup:
// with the blocks present during analysis, float constants whose bits fall in these ranges (-2.0 is
// 0xC0000000) became pointers, and retyping them afterwards changed other functions' types.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;

public class EcaIoBlocks extends GhidraScript {
    @Override
    public void run() throws Exception {
        Memory mem = currentProgram.getMemory();
        AddressSpace sp = currentProgram.getAddressFactory().getDefaultAddressSpace();
        if (mem.getBlock("io_c0") != null) { println("EcaIoBlocks: already present"); return; }
        MemoryBlock io1 = mem.createUninitializedBlock("io_c0", sp.getAddress(0xC0000000L), 0x03000000L, false);
        MemoryBlock io2 = mem.createUninitializedBlock("io_f0", sp.getAddress(0xF0000000L), 0x0F800000L, false);
        for (MemoryBlock io : new MemoryBlock[] { io1, io2 }) {
            io.setRead(true); io.setWrite(true); io.setVolatile(true);
        }
        println("EcaIoBlocks: added the volatile I/O blocks");
    }
}
