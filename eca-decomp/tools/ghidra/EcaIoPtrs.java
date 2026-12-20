// Ghidra post-analysis script (before EcaExport): clear data that analysis typed as a pointer into
// the hardware register blocks (io_c0, io_f0, created by EcaSetup.java). Those are float constants
// whose bit patterns fall in the I/O ranges (-2.0 is 0xC0000000, -32.0 is 0xC2000000); as pointers
// the drafts converted them as addresses (PTR_DAT_ names, 471 -> 1310 drafts). The blocks are now
// created after analysis (EcaIoBlocks.java), so this should find none; it stays as a guard.
// (Retyping cleared constants as float by their lfs uses spread float types into integer code.)
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.data.*;
import ghidra.program.model.symbol.*;
import java.util.*;

public class EcaIoPtrs extends GhidraScript {
    @Override
    public void run() throws Exception {
        Memory mem = currentProgram.getMemory();
        AddressSet io = new AddressSet();
        for (String n : new String[] { "io_c0", "io_f0" }) {
            MemoryBlock b = mem.getBlock(n);
            if (b != null) io.add(b.getStart(), b.getEnd());
        }
        Listing listing = currentProgram.getListing();
        List<Data> clear = new ArrayList<>();
        DataIterator it = listing.getDefinedData(true);
        while (it.hasNext() && !monitor.isCancelled()) {
            Data d = it.next();
            if (!d.isPointer()) continue;
            Object v = d.getValue();
            if (v instanceof Address && io.contains((Address) v)) clear.add(d);
        }
        for (Data d : clear) {
            listing.clearCodeUnits(d.getMinAddress(), d.getMaxAddress(), false);
        }
        println("EcaIoPtrs: cleared " + clear.size() + " pointers into the I/O blocks");
    }
}
