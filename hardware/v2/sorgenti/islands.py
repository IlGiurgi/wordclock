import pcbnew, sys
b=pcbnew.LoadBoard(sys.argv[1])
for z in b.Zones():
  if z.GetIsRuleArea(): continue
  L = z.GetLayer(); fp=z.GetFilledPolysList(L)
  for i in range(fp.OutlineCount()):
    bb=fp.Outline(i).BBox()
    if i: print(z.GetNetname(), i, [round(pcbnew.ToMM(v),1) for v in (bb.GetX(),bb.GetY(),bb.GetWidth(),bb.GetHeight())])
