// args: OUT ADDR:COUNT ... dumps COUNT dwords at ADDR with the function/symbol at each target
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import java.io.*;

public class DumpWords extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        try (PrintWriter w = new PrintWriter(new FileWriter(args[0]))) {
            for (int i = 1; i < args.length; i++) {
                String[] p = args[i].split(":");
                Address a = toAddr(p[0]);
                int n = Integer.parseInt(p[1]);
                Symbol s0 = getSymbolAt(a);
                w.println("// ==== " + p[0] + " " + (s0 != null ? s0.getName(true) : ""));
                for (int k = 0; k < n; k++) {
                    Address x = a.add(4L * k);
                    int v = getInt(x);
                    Address t = toAddr(Integer.toUnsignedLong(v));
                    String nm = "";
                    Function f = getFunctionAt(t);
                    if (f != null) {
                        nm = f.getName(true);
                        Instruction first = getInstructionAt(f.getEntryPoint());
                        if (first != null && first.getMnemonicString().equals("JMP") && first.getFlows().length == 1) {
                            Function b = getFunctionAt(first.getFlows()[0]);
                            if (b != null) nm += " -> " + b.getName(true) + " " + b.getEntryPoint();
                        }
                    } else {
                        Symbol s = getSymbolAt(t);
                        if (s != null) nm = s.getName(true);
                        Data d = getDataAt(t);
                        if (d != null && d.hasStringValue()) nm += " \"" + d.getValue() + "\"";
                    }
                    w.println(x + " +0x" + Integer.toHexString(4 * k) + " " + String.format("%08x", v) + " " + nm);
                }
            }
        }
    }
}
