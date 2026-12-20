// Ghidra post-analysis script: decompile every function to build/decomp/raw/<addr>.c, and write
// build/decomp/meta/<addr>.txt with what tools/decomp2c.py needs to make the draft compilable:
//   SIG <return type> <return storage>            the function's signature, then one line per parameter
//   PARAM <index> <name> <type> <size> <storage>
//   GLOBAL <name> <address> <size> <type>          globals referenced by the decompiled code
//   LOCAL <name> <stack offset> <size> <type>      stack locals (offset from the entry stack pointer)
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.*;
import ghidra.program.model.data.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

public class EcaExport extends GhidraScript {
    @Override
    public void run() throws Exception {
        String root = System.getenv("ECA_ROOT");
        Path out = Paths.get(root, "build", "decomp", "raw");
        Path meta = Paths.get(root, "build", "decomp", "meta");
        Files.createDirectories(out);
        Files.createDirectories(meta);
        DecompInterface d = new DecompInterface();
        DecompileOptions opts = new DecompileOptions();
        // keep blocks Ghidra proves unreachable: it "proved" some from values it cannot know (flags an
        // interrupt changes), and drafts with removed blocks cannot be converted
        opts.setEliminateUnreachable(false);
        d.setOptions(opts);
        d.toggleCCode(true);
        d.toggleSyntaxTree(true);
        d.openProgram(currentProgram);
        int ok = 0, bad = 0;
        FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
        while (it.hasNext() && !monitor.isCancelled()) {
            Function f = it.next();
            String base = String.format("%08X", f.getEntryPoint().getOffset());
            DecompileResults r = d.decompileFunction(f, 120, monitor);
            if (r == null || !r.decompileCompleted()) {
                Files.writeString(out.resolve(base + ".c"), "/* decompile failed */\n");
                bad++;
                continue;
            }
            Files.writeString(out.resolve(base + ".c"), r.getDecompiledFunction().getC());
            StringBuilder m = new StringBuilder();
            HighFunction hf = r.getHighFunction();
            FunctionPrototype pr = hf.getFunctionPrototype();
            m.append("SIG ").append(pr.getReturnType().getName().replace(' ', '_')).append(' ')
             .append(pr.getReturnStorage() == null ? "-" : pr.getReturnStorage().toString().replace(' ', '_')).append('\n');
            for (int i = 0; i < pr.getNumParams(); i++) {
                HighSymbol p = pr.getParam(i);
                m.append("PARAM ").append(i).append(' ').append(p.getName()).append(' ')
                 .append(p.getDataType().getName().replace(' ', '_')).append(' ').append(p.getSize()).append(' ')
                 .append(p.getStorage().toString().replace(' ', '_')).append('\n');
            }
            Iterator<HighSymbol> gs = hf.getGlobalSymbolMap().getSymbols();
            while (gs.hasNext()) {
                HighSymbol s = gs.next();
                if (s.getStorage() == null || !s.getStorage().isMemoryStorage()) continue;
                m.append("GLOBAL ").append(s.getName()).append(' ')
                 .append(String.format("%08X", s.getStorage().getMinAddress().getOffset())).append(' ')
                 .append(s.getSize()).append(' ').append(s.getDataType().getName().replace(' ', '_')).append('\n');
            }
            Iterator<HighSymbol> ls = hf.getLocalSymbolMap().getSymbols();
            while (ls.hasNext()) {
                HighSymbol s = ls.next();
                if (s.getStorage() == null || !s.getStorage().isStackStorage()) continue;
                m.append("LOCAL ").append(s.getName()).append(' ').append(s.getStorage().getStackOffset()).append(' ')
                 .append(s.getSize()).append(' ').append(s.getDataType().getName().replace(' ', '_')).append('\n');
            }
            Files.writeString(meta.resolve(base + ".txt"), m.toString());
            ok++;
        }
        println("EcaExport: " + ok + " decompiled, " + bad + " failed");
    }
}
