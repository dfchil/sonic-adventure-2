// Decompile the named functions of Battle's image to OUT/<name>.c.
// args: OUT NAME... (or OUT @listfile)
//@category Battle
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.Symbol;
import java.io.File;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;

public class BattleDecompile extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        File out = new File(args[0]);
        out.mkdirs();
        List<String> names = new ArrayList<>();
        for (int i = 1; i < args.length; i++) {
            if (args[i].startsWith("@")) names.addAll(Files.readAllLines(new File(args[i].substring(1)).toPath()));
            else names.add(args[i]);
        }
        DecompInterface d = new DecompInterface();
        d.openProgram(currentProgram);
        for (String name : names) {
            name = name.trim();
            if (name.isEmpty()) continue;
            Function fn = null;
            for (Symbol s : currentProgram.getSymbolTable().getSymbols(name)) {
                fn = getFunctionAt(s.getAddress());
                if (fn != null) break;
            }
            if (fn == null) { println("no function " + name); continue; }
            DecompileResults r = d.decompileFunction(fn, 120, monitor);
            try (PrintWriter w = new PrintWriter(new File(out, name + ".c"))) {
                w.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "/* failed: " + r.getErrorMessage() + " */");
            }
        }
        d.dispose();
    }
}
