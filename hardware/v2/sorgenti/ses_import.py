# Importa le tracce di un file .ses di Freerouting in una scheda KiCad (KiCad 7 non lo fa senza GUI)
import pcbnew, sys, re
b = pcbnew.LoadBoard(sys.argv[1])
s = open(sys.argv[2]).read()
res = float(re.search(r"\(resolution um (\d+)\)", s).group(1))
def mm(v): return v / res / 1000.0
netmap = {n: b.FindNet(n) for n in []}
toks = re.findall(r'\(|\)|"[^"]*"|[^\s()]+', s[s.find("network_out"):])
i = 0; cur = None; stack = []
layers = {"F.Cu": pcbnew.F_Cu, "B.Cu": pcbnew.B_Cu}
nt = nv = 0
while i < len(toks):
    t = toks[i]
    if t == "(":
        kw = toks[i + 1]
        if kw == "net":
            cur = b.FindNet(toks[i + 2].strip('"')); i += 3; continue
        if kw == "path":
            layer = layers[toks[i + 2]]; w = mm(float(toks[i + 3])); j = i + 4; pts = []
            while toks[j] != ")": pts.append(float(toks[j])); j += 1
            xy = [(mm(pts[k]), -mm(pts[k + 1])) for k in range(0, len(pts), 2)]
            for (x1, y1), (x2, y2) in zip(xy, xy[1:]):
                tr = pcbnew.PCB_TRACK(b); tr.SetStart(pcbnew.VECTOR2I(pcbnew.FromMM(x1), pcbnew.FromMM(y1)))
                tr.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(x2), pcbnew.FromMM(y2))); tr.SetWidth(pcbnew.FromMM(w))
                tr.SetLayer(layer); tr.SetNet(cur); b.Add(tr); nt += 1
            i = j; continue
        if kw == "via":
            x, y = mm(float(toks[i + 3])), -mm(float(toks[i + 4]))
            v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y)))
            v.SetDrill(pcbnew.FromMM(0.3)); v.SetWidth(pcbnew.FromMM(0.6)); v.SetNet(cur); b.Add(v); nv += 1
            i += 5; continue
    i += 1
pcbnew.SaveBoard(sys.argv[3], b); print("tracce", nt, "via", nv)
