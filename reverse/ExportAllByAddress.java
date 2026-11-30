import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.listing.Function;
import java.io.FileWriter;

public class ExportAllByAddress extends GhidraScript {
  @Override
  public void run() throws Exception {
    String dir = "/Users/Simon.Pilepich/repos/stuff/ha-lyfco-mower/reverse/source-tree/src";
    DecompInterface decomp = new DecompInterface();
    decomp.openProgram(currentProgram);
    int count = 0;
    for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
      DecompileResults r = decomp.decompileFunction(f,60,monitor);
      String addr=f.getEntryPoint().toString().replace(" ","").replaceFirst(".*:","");
      FileWriter w=new FileWriter(dir+"/fun_"+addr+".cpp");
      w.write("// GENERATED GHIDRA PSEUDO-C; NOT ORIGINAL SOURCE\n");
      w.write("// Address: "+addr+"\n// Ghidra name: "+f.getName()+"\n\n");
      w.write("#include \"firmware_types.hpp\"\n#include \"firmware_globals.hpp\"\n#include \"firmware_functions.hpp\"\n\n");
      if(r==null||r.getDecompiledFunction()==null) w.write("/* decompilation unavailable */\n");
      else w.write(r.getDecompiledFunction().getC()+"\n");
      w.close(); count++;
    }
    println("Wrote "+count+" function pseudo-C fragments");
  }
}
