//@category L4D2
import ghidra.app.script.GhidraScript;
import ghidra.feature.fid.db.FidFile;
import ghidra.feature.fid.db.FidFileManager;
import ghidra.framework.model.DomainFile;
import ghidra.framework.model.ProjectData;

public class ProbeFid extends GhidraScript {
	public void run() throws Exception {
		DomainFile df = currentProgram.getDomainFile();
		println("df=" + df);
		if (df != null) {
			println("df.class=" + df.getClass().getName());
			println("df.fileID=" + df.getFileID());
			println("df.path=" + df.getPathname());
			println("df.version=" + df.getVersion());
			println("df.isReadOnly=" + df.isReadOnly());
			println("df.isVersioned=" + df.isVersioned());
		}
		ProjectData pd = state.getProject().getProjectData();
		println("pd.root=" + pd.getRootFolder().getName());
		for (DomainFile f : pd.getRootFolder().getFiles()) {
			println("  root file: " + f.getPathname() + " id=" + f.getFileID());
		}
		println("user fid files=" + FidFileManager.getInstance().getUserAddedFiles());
	}
}
