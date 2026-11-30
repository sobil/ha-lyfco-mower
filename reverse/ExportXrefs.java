import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class ExportXrefs extends GhidraScript {
  @Override
  public void run() throws Exception {
    long[] targets = {
      0x080017c0L,0x08002984L,0x080029f4L,0x080034a0L,0x08007530L,
      0x080076fcL,0x08007accL,0x0800bff8L,0x0800f528L,0x080109f4L,
      0x08010a44L,0x08010ae8L,0x08010b24L,0x080118a8L,0x080118b4L
    };
    String outPath = "/Users/Simon.Pilepich/.copilot/session-state/88b113c8-adb8-4ddc-8d75-e1ea9e0ae56f/files/SmartMowerPlusV3.0.7.xrefs.txt";
    FileWriter w = new FileWriter(outPath);
    ReferenceManager rm = currentProgram.getReferenceManager();
    for (long targetValue : targets) {
      Address target = toAddr(targetValue);
      Function targetFunction = getFunctionAt(target);
      w.write("TARGET " + target + " " + (targetFunction == null ? "VECTOR_OR_DATA" : targetFunction.getName()) + "\n");
      ReferenceIterator refs = rm.getReferencesTo(target);
      while (refs.hasNext()) {
        Reference ref = refs.next();
        Address from = ref.getFromAddress();
        Function caller = getFunctionContaining(from);
        w.write("  FROM " + from + " " + (caller == null ? "NO_FUNCTION" : caller.getName()) + " " + ref.getReferenceType() + "\n");
      }
      w.write("\n");
    }
    w.close();
    println("Wrote " + outPath);
  }
}
