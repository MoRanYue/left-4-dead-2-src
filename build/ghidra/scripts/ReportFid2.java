//@category L4D2
import java.util.HashMap;
import java.util.Map;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Bookmark;
import ghidra.program.model.listing.BookmarkManager;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

public class ReportFid2 extends GhidraScript {
	public void run() throws Exception {
		int total = 0;
		int named = 0;
		int conflict = 0;
		int fidBookmarks = 0;
		int otherBookmarks = 0;
		Map<String, Integer> prefixes = new HashMap<>();
		FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
		while (it.hasNext()) {
			Function f = it.next();
			total++;
			String n = f.getName();
			if (n.startsWith("FID_conflict:")) {
				conflict++;
			}
			if (!n.startsWith("FUN_") && !n.startsWith("thunk_FUN_")) {
				named++;
				int idx = n.indexOf('<');
				String p = idx > 0 ? n.substring(0, idx) : n;
				if (p.length() > 24) {
					p = p.substring(0, 24);
				}
				prefixes.merge(p, 1, Integer::sum);
			}
		}
		BookmarkManager bm = currentProgram.getBookmarkManager();
		java.util.Iterator<Bookmark> bi = bm.getBookmarksIterator();
		while (bi.hasNext()) {
			Bookmark b = bi.next();
			if (b.getTypeString().contains("FID") || b.getTypeString().contains("Function ID")) {
				fidBookmarks++;
			}
			else {
				otherBookmarks++;
			}
		}
		println("TOTAL=" + total + " NAMED=" + named + " CONFLICT_PREFIXED=" + conflict);
		println("BOOKMARKS_FID=" + fidBookmarks + " BOOKMARKS_OTHER=" + otherBookmarks);
		int shown = 0;
		for (Map.Entry<String, Integer> e : prefixes.entrySet()) {
			if (shown++ < 25) {
				println("  name-prefix " + e.getKey() + " x" + e.getValue());
			}
		}
	}
}
