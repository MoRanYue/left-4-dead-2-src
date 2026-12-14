//@category L4D2
import java.io.File;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;

import ghidra.app.script.GhidraScript;
import ghidra.feature.fid.db.FidDB;
import ghidra.feature.fid.db.FidFile;
import ghidra.feature.fid.db.FidFileManager;
import ghidra.feature.fid.db.FidFilter;
import ghidra.feature.fid.service.FidPopulateResult;
import ghidra.feature.fid.service.FidService;
import ghidra.framework.model.DomainFile;
import ghidra.util.task.TaskMonitor;

public class CreateFid extends GhidraScript {
	public void run() throws Exception {
		String[] args = getScriptArgs();
		File dbFile = new File(args[0]);
		FidFileManager mgr = FidFileManager.getInstance();
		if (!dbFile.exists()) {
			mgr.createNewFidDatabase(dbFile);
			println("created empty fidb " + dbFile);
		}
		FidFile ff = mgr.addUserFidFile(dbFile);
		FidDB db = ff.getFidDB(true);
		FidService service = new FidService();
		String langId = currentProgram.getLanguage().getLanguageID().getIdAsString();
		FidFilter filter = new FidFilter(langId, "", "");
		List<DomainFile> programs = new ArrayList<>();
		programs.add(currentProgram.getDomainFile());
		FidPopulateResult res = service.createNewLibraryFromPrograms(db, "L4D2", "2026",
			"selfbuilt", programs, null, filter, null, null, TaskMonitor.DUMMY);
		println("FID attempted=" + res.getTotalAttempted() + " added=" + res.getTotalAdded() +
			" excluded=" + res.getTotalExcluded());
		for (Map.Entry<FidPopulateResult.Disposition, Integer> e : res.getFailures().entrySet()) {
			if (e.getKey() != FidPopulateResult.Disposition.INCLUDED) {
				println("  " + e.getKey() + "=" + e.getValue());
			}
		}
		db.saveDatabase("save", monitor);
		db.close();
		println("FID DB DONE " + dbFile);
	}
}
