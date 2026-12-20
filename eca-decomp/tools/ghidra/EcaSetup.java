// Ghidra pre-analysis script for the Emergency Call Ambulance program image (headless).
// The RAM image (build/ram.bin, imported at 0) is what the boot ROM copies from CROM 0x480000.
// Adds the CROM at 0xFF800000, sets the small-data base r13 = 0x1E8000 and creates every function
// tools/ppc2c.py found (build/funcs.txt), so analysis and decompilation use the same boundaries.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.lang.Register;
import ghidra.program.model.mem.*;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import java.io.*;
import java.math.BigInteger;
import java.nio.file.*;
import java.util.*;

public class EcaSetup extends GhidraScript {
    @Override
    public void run() throws Exception {
        String root = System.getenv("ECA_ROOT");
        // no guessing that functions never return: the analyzer marked the matrix-stack pop 0xCB614
        // non-returning, so 124 functions' bodies (and drafts) stopped at a call to it while the code
        // goes on (0xBA940 stores its transformed vectors after the pop). Clearing the flag after
        // analysis (EcaSigs) does not bring the cut code back.
        setAnalysisOption(currentProgram, "Non-Returning Functions - Discovered", "false");
        Memory mem = currentProgram.getMemory();
        AddressSpace sp = currentProgram.getAddressFactory().getDefaultAddressSpace();
        byte[] crom = Files.readAllBytes(Paths.get(root, "gamedata", "crom.bin"));
        MemoryBlock b = mem.createInitializedBlock("crom", sp.getAddress(0xFF800000L),
            new ByteArrayInputStream(crom), crom.length, monitor, false);
        b.setRead(true); b.setExecute(true); b.setWrite(false);
        MemoryBlock ram = mem.getBlock(sp.getAddress(0));
        ram.setRead(true); ram.setWrite(true); ram.setExecute(true);
        // the rest of the 8 MB RAM (BSS, heap, stack) as uninitialized memory
        mem.createUninitializedBlock("ram_bss", sp.getAddress(0x180000L), 0x800000L - 0x180000L, false);
        // the hardware register blocks (volatile) are added after analysis: EcaIoBlocks.java
        Register r13 = currentProgram.getRegister("r13");
        currentProgram.getProgramContext().setValue(r13, sp.getAddress(0), sp.getAddress(0x7FFFFFL),
            BigInteger.valueOf(0x1E8000L));
        currentProgram.getProgramContext().setValue(r13, sp.getAddress(0xFF800000L), sp.getAddress(0xFFFFFFFFL),
            BigInteger.valueOf(0x1E8000L));
        List<String> lines = Files.readAllLines(Paths.get(root, "build", "funcs.txt"));
        int made = 0;
        for (String l : lines) {
            long a = Long.parseLong(l.trim(), 16);
            Address ad = sp.getAddress(a);
            new DisassembleCommand(ad, null, true).applyTo(currentProgram, monitor);
            if (getFunctionAt(ad) == null) {
                CreateFunctionCmd cmd = new CreateFunctionCmd(String.format("f_%08X", a), ad, null,
                    ghidra.program.model.symbol.SourceType.USER_DEFINED);
                if (cmd.applyTo(currentProgram, monitor)) made++;
            } else {
                getFunctionAt(ad).setName(String.format("f_%08X", a), ghidra.program.model.symbol.SourceType.USER_DEFINED);
            }
        }
        println("EcaSetup: " + made + " functions created from " + lines.size());
    }
}
