// writes every function of the program to the file given as the first script argument, one
// instruction a line with its addresses taken out: an operand that refers to the image becomes
// @address (the compare, tools/ghidra/dllpair.py, maps those through matched pairs, never by
// name), any other scalar in the image's range is masked the same way. a function starts with
// "F entry name thunk-target"; the exports follow as "E name entry"
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.scalar.Scalar;
import java.io.*;

public class DumpNormalized extends GhidraScript {
    private String operand(Instruction ins, int i, long lo, long hi) {
        StringBuilder b = new StringBuilder();
        for (Reference r : ins.getOperandReferences(i)) {
            Address to = r.getToAddress();
            if (to.isMemoryAddress()) return "@" + to;
        }
        for (Object o : ins.getOpObjects(i)) {
            if (b.length() > 0) b.append(',');
            if (o instanceof Scalar) {
                long v = ((Scalar) o).getUnsignedValue();
                if (v >= lo && v < hi) b.append("@").append(Long.toHexString(v));
                else b.append(((Scalar) o).toString());
            } else if (o instanceof Address) {
                b.append("@").append(o.toString());
            } else {
                b.append(o.toString());
            }
        }
        return b.toString();
    }

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        long lo = currentProgram.getMinAddress().getOffset(), hi = currentProgram.getMaxAddress().getOffset() + 1;
        try (PrintWriter w = new PrintWriter(new BufferedWriter(new FileWriter(args[0])))) {
            FunctionIterator fit = currentProgram.getFunctionManager().getFunctions(true);
            while (fit.hasNext()) {
                Function f = fit.next();
                Function t = f.isThunk() ? f.getThunkedFunction(false) : null;
                w.println("F " + f.getEntryPoint() + " " + f.getName() + " " + (t != null ? t.getEntryPoint() : "-"));
                InstructionIterator it = currentProgram.getListing().getInstructions(f.getBody(), true);
                while (it.hasNext()) {
                    Instruction ins = it.next();
                    StringBuilder s = new StringBuilder(ins.getMnemonicString());
                    for (int i = 0; i < ins.getNumOperands(); i++) s.append(i == 0 ? " " : " | ").append(operand(ins, i, lo, hi));
                    w.println(s);
                }
            }
            AddressIterator ai = currentProgram.getSymbolTable().getExternalEntryPointIterator();
            while (ai.hasNext()) {
                Address a = ai.next();
                for (Symbol s : currentProgram.getSymbolTable().getSymbols(a)) w.println("E " + s.getName() + " " + a);
            }
        }
    }
}
