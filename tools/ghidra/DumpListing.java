// writes ghidra's instruction listing of the functions at the given addresses (thunks are
// followed to their body) to the file given as the first script argument
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import java.io.*;

public class DumpListing extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        try (PrintWriter w = new PrintWriter(new FileWriter(args[0]))) {
            for (int i = 1; i < args.length; i++) {
                Address a = toAddr(args[i]);
                Function f = getFunctionAt(a);
                if (f == null) f = getFunctionContaining(a);
                if (f == null) { w.println("// ==== " + args[i] + " no function"); continue; }
                if (f.isThunk() && f.getThunkedFunction(true) != null) f = f.getThunkedFunction(true);
                // an incremental-link thunk: one JMP to the body
                Instruction first = getInstructionAt(f.getEntryPoint());
                if (first != null && first.getMnemonicString().equals("JMP") && first.getFlows().length == 1) {
                    Function t = getFunctionAt(first.getFlows()[0]);
                    if (t == null) t = getFunctionContaining(first.getFlows()[0]);
                    if (t != null) f = t;
                }
                w.println("// ==== " + args[i] + " " + f.getName() + " body " + f.getEntryPoint());
                InstructionIterator it = currentProgram.getListing().getInstructions(f.getBody(), true);
                while (it.hasNext()) {
                    Instruction ins = it.next();
                    w.println(ins.getAddress() + "  " + ins.toString());
                }
            }
        }
    }
}
