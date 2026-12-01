// Apply decomp-toolkit's names to Battle's linked image (tools/battle/image.py),
// make each named function, and set the small-data bases r2 and r13.
//@category Battle
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.lang.Register;
import ghidra.program.model.symbol.SourceType;
import java.io.File;
import java.math.BigInteger;
import java.nio.file.Files;

public class BattleSymbols extends GhidraScript {
    @Override
    public void run() throws Exception {
        String path = getScriptArgs()[0];
        int made = 0;
        for (String line : Files.readAllLines(new File(path).toPath())) {
            String[] f = line.trim().split(" ");
            if (f.length < 3) continue;
            Address a = toAddr(Long.parseLong(f[0], 16));
            if (a.getOffset() < 0x80000000L) continue;
            try {
                createLabel(a, f[1], true, SourceType.IMPORTED);
                if (f[2].equals("f") && getFunctionAt(a) == null) {
                    disassemble(a);
                    if (createFunction(a, f[1]) != null) made++;
                }
            } catch (Exception e) {
                // a clash of names or a bad start: skip it
            }
        }
        Register r2 = currentProgram.getRegister("r2");
        Register r13 = currentProgram.getRegister("r13");
        Address lo = toAddr(0x80000000L), hi = toAddr(0x81ffffffL);
        currentProgram.getProgramContext().setValue(r2, lo, hi, BigInteger.valueOf(0x803B6120L));
        currentProgram.getProgramContext().setValue(r13, lo, hi, BigInteger.valueOf(0x803B4EC0L));
        println("functions made: " + made);
    }
}
