//@category L4D2
import java.util.HashMap;
import java.util.Map;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

public class RefineReport extends GhidraScript {
	public void run() throws Exception {
		Map<String, Integer> counts = new HashMap<>();
		int named = 0;
		FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
		while (it.hasNext()) {
			Function f = it.next();
			String n = f.getName();
			if (n.startsWith("FID_conflict:")) {
				n = n.substring("FID_conflict:".length());
			}
			if (!n.startsWith("FUN_") && !n.startsWith("thunk_FUN_")) {
				named++;
				counts.merge(n, 1, Integer::sum);
			}
		}
		int uniqueNames = 0;
		int funcsWithUniqueName = 0;
		int funcsWithDupName = 0;
		int funcsWithHeavyDup = 0;
		for (Map.Entry<String, Integer> e : counts.entrySet()) {
			uniqueNames++;
			if (e.getValue() == 1) {
				funcsWithUniqueName += 1;
			}
			else {
				funcsWithDupName += e.getValue();
			}
			if (e.getValue() >= 5) {
				funcsWithHeavyDup += e.getValue();
			}
		}
		println("NAMED=" + named + " UNIQUE_NAMES=" + uniqueNames);
		println("FUNCS_UNIQUE_NAME=" + funcsWithUniqueName + " FUNCS_DUP_NAME=" + funcsWithDupName +
			" FUNCS_HEAVY_DUP(>=5)=" + funcsWithHeavyDup);
		int shown = 0;
		for (Map.Entry<String, Integer> e : counts.entrySet()) {
			if (e.getValue() >= 5 && shown++ < 15) {
				println("  dup " + e.getKey() + " x" + e.getValue());
			}
		}
	}
}
