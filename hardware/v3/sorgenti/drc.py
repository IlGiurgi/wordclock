import pcbnew, sys, re, collections
b = pcbnew.LoadBoard(sys.argv[1])
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
if len(sys.argv) > 3: pcbnew.SaveBoard(sys.argv[3], b)
pcbnew.WriteDRCReport(b, sys.argv[2], pcbnew.EDA_UNITS_MILLIMETRES, True)
t = open(sys.argv[2]).read()
c = collections.Counter(re.findall(r"^\[(\w+)\]", t, re.M))
print(c)
m = re.search(r"\*\* Found (\d+) unconnected", t); print("unconnected:", m.group(1) if m else "?")
