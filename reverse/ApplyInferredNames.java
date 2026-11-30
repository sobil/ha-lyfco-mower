import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;
import java.io.*;

public class ApplyInferredNames extends GhidraScript {
  @Override
  public void run() throws Exception {
    String mapPath = "/Users/Simon.Pilepich/repos/stuff/ha-lyfco-mower/reverse/SmartMowerPlusV3.0.7.api-entry-name-map.txt";
    int applied = 0;
    BufferedReader r = new BufferedReader(new FileReader(mapPath));
    String line;
    while ((line = r.readLine()) != null) {
      line = line.trim();
      if (line.isEmpty() || line.startsWith("#") || !line.contains("|")) continue;
      String[] fields = line.split("\\|", 3);
      if (fields.length < 2) continue;
      String[] left = fields[0].trim().split("\\s+");
      if (left.length < 2) continue;
      String addrText = left[0];
      String name = left[1];
      if (addrText.equalsIgnoreCase("08006144")) continue;
      try {
        Address addr = toAddr(Long.parseLong(addrText, 16));
        Function f = getFunctionAt(addr);
        if (f != null) {
          f.setName("INFERRED_" + name, SourceType.USER_DEFINED);
          applied++;
        }
      } catch (Exception e) {
        println("Skip " + addrText + " " + name + ": " + e.getMessage());
      }
    }
    r.close();
    println("Applied " + applied + " inferred names");
  }

}
