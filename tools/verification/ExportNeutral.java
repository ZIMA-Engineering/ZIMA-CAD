// Optional, standalone PTC J-Link export for an isolated Wildfire working
// directory. Compile against the user's own asynchronous PTC bindings.
import java.io.File;
import com.ptc.pfc.pfcAsyncConnection.AsyncConnection;
import com.ptc.pfc.pfcAsyncConnection.pfcAsyncConnection;
import com.ptc.pfc.pfcExport.pfcExport;
import com.ptc.pfc.pfcModel.Model;
import com.ptc.pfc.pfcModel.ModelType;
import com.ptc.pfc.pfcModel.pfcModel;
import com.ptc.pfc.pfcSession.Session;

public final class ExportNeutral {
    public static void main(String[] args) throws Throwable {
        if (args.length != 2 || !args[1].matches("(?i)[a-z0-9_-]+\\.(prt|asm)(\\.[0-9]+)?"))
            throw new IllegalArgumentException("Expected a PTC startup command and a model filename");
        File work = new File(".").getCanonicalFile();
        File input = new File(work, args[1]);
        if (!input.isFile() || !input.getCanonicalFile().getParentFile().equals(work))
            throw new IllegalArgumentException("Model must be a local copy");
        String[] parts = args[1].split("\\.");
        String filename = parts[0] + "." + parts[1];
        // RetrieveModel takes a logical filename. Require unambiguous copies
        // for the root and every sibling dependency, including numbered files.
        java.util.HashSet<String> seen = new java.util.HashSet<String>();
        for (File file : work.listFiles()) {
            String name = file.getName().toLowerCase(java.util.Locale.ENGLISH);
            if (!file.isFile() || !file.getCanonicalFile().getParentFile().equals(work) ||
                !name.matches("[a-z0-9_-]+\\.(prt|asm)(\\.[0-9]+)?") ||
                !seen.add(name.replaceFirst("\\.[0-9]+$", "")))
                throw new IllegalArgumentException("Use an isolated folder with one copy per model");
        }
        System.loadLibrary("pfcasyncmt");
        AsyncConnection connection = pfcAsyncConnection.AsyncConnection_Start(args[0], null);
        try {
            Session session = connection.GetSession();
            session.ChangeDirectory(work.getPath());
            if (!work.equals(new File(session.GetCurrentDirectory()).getCanonicalFile()))
                throw new IllegalStateException("Unexpected working directory");
            ModelType type = parts[1].equalsIgnoreCase("asm") ? ModelType.MDL_ASSEMBLY : ModelType.MDL_PART;
            Model model = session.RetrieveModel(pfcModel.ModelDescriptor_Create(type, parts[0], null));
            if (model == null || !filename.equalsIgnoreCase(model.GetFileName()))
                throw new IllegalStateException("Unexpected model");
            model.Export(parts[0], pfcExport.NEUTRALFileExportInstructions_Create());
        } finally {
            connection.End();
        }
    }
}
