// Ghidra post-analysis script (before EcaExport): give Ghidra the switch tables tools/ppc2c.py found
// (build/jumptables.txt: "<bctr address> <target> <target> ..." in hex, one computed jump per line).
// Ghidra left 49 switches unrecovered (UNRECOVERED_JUMPTABLE in the drafts, which the converter
// cannot use); with an override on the jump it decompiles them as switch statements.
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.JumpTable;
import java.nio.file.*;
import java.util.*;

public class EcaJumpTables extends GhidraScript {
    @Override
    public void run() throws Exception {
        String root = System.getenv("ECA_ROOT");
        Path p = Paths.get(root, "build", "jumptables.txt");
        if (!Files.exists(p)) { println("EcaJumpTables: no build/jumptables.txt"); return; }
        int done = 0, skipped = 0;
        for (String line : Files.readAllLines(p)) {
            String[] f = line.trim().split("\\s+");
            if (f.length < 2) continue;
            Address site = toAddr(Long.parseLong(f[0], 16));
            Function fn = getFunctionContaining(site);
            if (fn == null) { skipped++; continue; }
            ArrayList<Address> dests = new ArrayList<>();
            for (int k = 1; k < f.length; k++) {
                Address t = toAddr(Long.parseLong(f[k], 16));
                if (getInstructionAt(t) == null) {   // make sure the case code is disassembled
                    new DisassembleCommand(t, null, true).applyTo(currentProgram, monitor);
                }
                dests.add(t);
            }
            new JumpTable(site, dests, true, 0).writeOverride(fn);   /* as Ghidra's SwitchOverride.java */
            done++;
        }
        println("EcaJumpTables: " + done + " switch tables given to Ghidra (" + skipped + " outside functions)");
    }
}
