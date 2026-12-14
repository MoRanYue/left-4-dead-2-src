//@category L4D2
import java.io.File;

import ghidra.app.script.GhidraScript;
import ghidra.feature.fid.db.FidFileManager;

public class ApplyFid extends GhidraScript {
	public void run() throws Exception {
		File dbFile = new File(getScriptArgs()[0]);
		FidFileManager.getInstance().addUserFidFile(dbFile);
		println("ATTACHED " + dbFile);
	}
}
