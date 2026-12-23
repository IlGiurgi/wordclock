# Lastra di alluminio con una piega sola in alto: STEP e DXF sviluppato. Fondo in compensato: DXF.
import re, sys, math, cadquery as cq, ezdxf
OUT, T, PIEGA, R = 320.0, float(sys.argv[3]) if len(sys.argv) > 3 else 1.0, 16.0, 1.0
LP, TG = 298.0, 1.0                    # larghezza della piega e dei taglietti di scarico (dietro hanno la struttura nera: non si vedono)
VZ, VX = 8.0, (-100, 100)              # viti: distanza dal retro della lastra, posizione
dest = sys.argv[2]; h = OUT / 2
polys = []
for chunk in re.findall(r"M ([^z]+)z", open(sys.argv[1]).read()):
    pts = [tuple(float(v) for v in p.split(",")) for p in re.split(r"\s*L\s*", chunk.strip()) if p.strip()]
    pts = [(x, -y) for x, y in pts]    # SVG ha y verso il basso
    if pts[0] == pts[-1]: pts.pop()
    polys.append(pts)
ro = R + T
# profilo laterale (y in alto, z all'indietro, z=0 sul davanti), estruso per tutta la larghezza
body = (cq.Workplane("YZ").moveTo(-h, 0).lineTo(h - ro, 0).radiusArc((h, ro), -ro).lineTo(h, PIEGA).lineTo(h - T, PIEGA)
        .lineTo(h - T, ro).radiusArc((h - ro, T), R).lineTo(-h, T).close().extrude(LP / 2, both=True))
for s in (-1, 1):                      # fasce laterali piane, staccate dalla piega dal taglietto
    body = body.union(cq.Workplane("XY").box(h - LP/2, OUT, T, centered=(True, True, False)).translate((s*(h + LP/2)/2, 0, 0)))
    body = body.cut(cq.Workplane("XY").box(TG, 3, 3*T).translate((s*(LP/2 + TG/2), h - 1.5 + .001, T/2)))
for x in VX:
    body = body.cut(cq.Workplane("XZ", origin=(x, h + 1, T + VZ)).circle(1.7).extrude(6))
sol = [cq.Workplane("XY", origin=(0, 0, -1)).polyline(p).close().extrude(T + 2).val() for p in polys]
body = body.cut(cq.Workplane(obj=cq.Compound.makeCompound(sol)))
body = body.mirror("XY")               # vista frontale vera: il davanti guarda verso z positivo, la piega va verso z negativo
bb = body.val().BoundingBox()
print("tagli", len(polys), "solidi", body.solids().size(), "ingombro %.1f x %.1f x %.1f" % (bb.xlen, bb.ylen, bb.zlen),
      "peso %.0f g" % (body.val().Volume() * 2.68e-3))
cq.exporters.export(body, dest + "/lastra_alluminio.step"); cq.exporters.export(body, dest + "/lastra_alluminio.stl", tolerance=0.05)
# sviluppo in piano: fattore neutro 0,42
svil = math.pi / 2 * (R + 0.42 * T); yb = h - ro; top = yb + svil + (PIEGA - ro)
d = ezdxf.new(units=4); m = d.modelspace(); d.layers.add("TAGLIO", color=7); d.layers.add("PIEGA", color=1)
a = {"layer": "TAGLIO"}
for p in polys: m.add_lwpolyline(p, close=True, dxfattribs=a)
q, u, y0 = LP/2, LP/2 + TG, h - 3
m.add_lwpolyline([(-h, -h), (h, -h), (h, h), (u, h), (u, y0), (q, y0), (q, top), (-q, top), (-q, y0), (-u, y0), (-u, h), (-h, h)], close=True, dxfattribs=a)
for x in VX: m.add_circle((x, yb + svil + (T + VZ - ro)), 1.7, dxfattribs=a)
m.add_line((-LP/2, yb + svil / 2), (LP/2, yb + svil / 2), dxfattribs={"layer": "PIEGA"})
d.saveas(dest + "/lastra_sviluppo_piano.dxf"); print("sviluppo 320 x %.2f" % (h + top))
# fondo in compensato 3 mm visto da DIETRO (x specchiata)
d = ezdxf.new(units=4); m = d.modelspace()
m.add_lwpolyline([(-147.8, -147.8), (147.8, -147.8), (147.8, 156.5), (-147.8, 156.5)], close=True)
for x in (-143, 143):
    for y in (-143, 151.5): m.add_circle((x, y), 1.7)
m.add_lwpolyline([(-126, -136), (-44, -136), (-44, -112), (-126, -112)], close=True)     # presa USB-C
for x in (-80, 80):                                                                    # asole per appendere
    m.add_circle((x, 126), 4.5); m.add_lwpolyline([(x-2.2, 126), (x+2.2, 126), (x+2.2, 138), (x-2.2, 138)], close=True)
d.saveas(dest + "/fondo_compensato.dxf")
