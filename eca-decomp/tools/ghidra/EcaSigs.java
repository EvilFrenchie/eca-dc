// Ghidra script: apply corrected signatures from build/decomp/sigfix.txt (tools/sigfix.py) before
// EcaExport.java decompiles again. Each line: ADDR RET REG... (RET r3, f1 or '-'); the parameters
// get custom register storage, so callers' drafts pass every register the callee reads.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.*;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.SourceType;
import java.nio.file.*;
import java.util.*;

public class EcaSigs extends GhidraScript {
    @Override
    public void run() throws Exception {
        String root = System.getenv("ECA_ROOT");
        List<String> lines = Files.readAllLines(Paths.get(root, "build", "decomp", "sigfix.txt"));
        int n = 0, bad = 0;
        for (String line : lines) {
            String[] p = line.trim().split("\\s+");
            if (p.length < 2) continue;
            Address a = toAddr(Long.parseLong(p[0], 16));
            Function f = getFunctionAt(a);
            if (f == null) { bad++; continue; }
            try {
                List<Variable> params = new ArrayList<>();
                for (int i = 2; i < p.length; i++) {
                    Register r = currentProgram.getRegister(p[i]);
                    DataType dt = p[i].startsWith("f") ? DoubleDataType.dataType : Undefined4DataType.dataType;
                    params.add(new ParameterImpl("param_" + (i - 1), dt,
                        new VariableStorage(currentProgram, r), currentProgram));
                }
                ReturnParameterImpl ret;
                if (p[1].equals("-"))
                    ret = new ReturnParameterImpl(VoidDataType.dataType, VariableStorage.VOID_STORAGE, currentProgram);
                else {
                    DataType dt = p[1].startsWith("f") ? DoubleDataType.dataType : Undefined4DataType.dataType;
                    ret = new ReturnParameterImpl(dt, new VariableStorage(currentProgram, currentProgram.getRegister(p[1])), currentProgram);
                }
                // standard registers in order (r3.., f1..): keep the standard calling convention,
                // so Ghidra still decompiles the function itself normally; else custom storage
                boolean standard = true;
                int nextR = 3, nextF = 1;
                for (int i = 2; i < p.length; i++) {
                    String r = p[i];
                    if (r.startsWith("r") && Integer.parseInt(r.substring(1)) == nextR) nextR++;
                    else if (r.startsWith("f") && Integer.parseInt(r.substring(1)) == nextF) nextF++;
                    else { standard = false; break; }
                }
                if (!p[1].equals("-") && !p[1].equals("r3") && !p[1].equals("f1")) standard = false;
                if (standard) {
                    f.setCustomVariableStorage(false);
                    String cc = currentProgram.getCompilerSpec().getDefaultCallingConvention().getName();
                    f.updateFunction(cc, ret, params, Function.FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.USER_DEFINED);
                } else {
                    f.setCustomVariableStorage(true);
                    f.updateFunction(null, ret, params, Function.FunctionUpdateType.CUSTOM_STORAGE, true, SourceType.USER_DEFINED);
                }
                n++;
            } catch (Exception e) {
                println("EcaSigs: " + p[0] + ": " + e.getMessage());
                bad++;
            }
        }
        // Ghidra marks some functions as never returning (the matrix-stack pop 0xCB614 among them,
        // from its unusual exit) and drops all code after calls to them: every function returns
        int nr = 0;
        FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
        while (it.hasNext()) {
            Function f = it.next();
            if (f.hasNoReturn()) { f.setNoReturn(false); nr++; }
        }
        println("EcaSigs: " + n + " signatures applied, " + bad + " failed; " + nr + " no-return flags cleared");
    }
}
