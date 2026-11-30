import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class ExportCallGraph extends GhidraScript {
  @Override
  public void run() throws Exception {
    long[] seeds = {
      0x08002984L,0x080029f4L,0x080034a0L,0x08006144L,0x0800bff8L,
      0x0800bae8L,0x0800bb74L,0x0800b778L,0x0800f528L,0x080109f4L,
      0x08011718L,0x08011830L,0x080118a8L,0x080118b4L,0x080115eaL,
      0x08011634L,0x08010774L,0x0801044cL,0x08010924L,0x08010ae8L
    };
    String outPath = "/Users/Simon.Pilepich/.copilot/session-state/88b113c8-adb8-4ddc-8d75-e1ea9e0ae56f/files/SmartMowerPlusV3.0.7.callgraph.txt";
    FileWriter w = new FileWriter(outPath);
    LinkedHashSet<String> seen = new LinkedHashSet<>();
    ArrayDeque<String> queue = new ArrayDeque<>();
    for (long seed : seeds) queue.add(Long.toHexString(seed));
    ReferenceManager rm = currentProgram.getReferenceManager();
    while (!queue.isEmpty()) {
      String hex = queue.removeFirst();
      if (seen.contains(hex)) continue;
      seen.add(hex);
      Address addr = toAddr(Long.parseLong(hex,16));
      Function f = getFunctionAt(addr);
      w.write("FUNCTION " + hex + " " + (f == null ? "VECTOR_OR_NO_FUNCTION" : f.getName()) + "\n");
      if (f == null) continue;
      LinkedHashSet<String> calls = new LinkedHashSet<>();
      Address start = f.getEntryPoint();
      Address end = f.getBody().getMaxAddress();
      Address a = start;
      while (a.compareTo(end) <= 0) {
        Reference[] refs = rm.getReferencesFrom(a);
        for (Reference ref : refs) {
          if (ref.getReferenceType().isCall()) {
            Function callee = getFunctionAt(ref.getToAddress());
            if (callee == null) callee = getFunctionContaining(ref.getToAddress());
            if (callee != null) {
              String chex = callee.getEntryPoint().toString().replace("0800", "0800");
              calls.add(callee.getEntryPoint() + " " + callee.getName());
              String qhex = callee.getEntryPoint().toString().replace(" ","").replaceFirst(".*:","");
              if (!seen.contains(qhex)) queue.add(qhex);
            }
          }
        }
        Address next = a.add(1);
        if (next.compareTo(a) <= 0) break;
        a = next;
      }
      for (String call : calls) w.write("  CALLS " + call + "\n");
      w.write("\n");
    }
    w.close();
    println("Wrote " + outPath + " nodes=" + seen.size());
  }
}
