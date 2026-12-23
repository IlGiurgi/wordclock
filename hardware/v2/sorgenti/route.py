import pcbnew, sys
b = pcbnew.LoadBoard(sys.argv[1])
for z in list(b.Zones()):
    if z.GetIsRuleArea(): b.Remove(z)     # l'area antenna vieta solo il rame pieno, non le tracce
print("dsn", pcbnew.ExportSpecctraDSN(b, sys.argv[2]))
