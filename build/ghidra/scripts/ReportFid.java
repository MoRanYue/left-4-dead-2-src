//@category L4D2
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

public class ReportFid extends GhidraScript {
	public void run() throws Exception {
		int total = 0;
		int named = 0;
		int mangled = 0;
		int shown = 0;
		FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
		while (it.hasNext()) {
			Function f = it.next();
			total++;
			String n = f.getName();
			if (!n.startsWith("FUN_") && !n.startsWith("thunk_FUN_")) {
				named++;
				if (n.contains("::")) {
					mangled++;
				}
				if (shown < 30) {
					println("  " + f.getEntryPoint() + "  " + n);
					shown++;
				}
			}
		}
		println("TOTAL=" + total + " NAMED=" + named + " CXX_NAMES=" + mangled);
	}
}
