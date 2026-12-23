#!/usr/bin/python3
# Genera la scheda WordClock 2 (KiCad 7). Sorgente di verita' per footprint, reti e tracce della griglia LED.
import pcbnew, math, sys, os
from pcbnew import VECTOR2I, FromMM as MM, ToMM

FPL = "/usr/share/kicad/footprints/"
X0, Y0, W, H = 13.6, 7.6, 236.4, 246.0      # bordi della scheda: 222,8 x 238,4 mm
CUTX, CUTY = 167.2, 231.5     # angolo in basso a destra tolto: li' passa lo spinotto USB-C
PITCH = 20.0
GX0, GY0 = 25.0, 25.0           # centro LED colonna 0 / riga 0
COLS, ROWS = 11, 10

b = pcbnew.BOARD()
ds = b.GetDesignSettings()
ds.SetCopperLayerCount(2)
nets = {}
def net(name):
    if name not in nets:
        n = pcbnew.NETINFO_ITEM(b, name); b.Add(n); nets[name] = n
    return nets[name]

def P(x, y): return VECTOR2I(MM(x), MM(y))

LOCAL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "wc2.pretty")
def place(lib, name, ref, x, y, rot=0, back=False, value=""):
    fp = pcbnew.FootprintLoad(LOCAL if lib == "wc2" else FPL + lib + ".pretty", name)
    fp.SetReference(ref); fp.SetValue(value or name)
    fp.SetPosition(P(x, y))
    fp.SetOrientationDegrees(rot)
    b.Add(fp)
    if back:
        fp.Flip(P(x, y), False)
    return fp

def pad(fp, num):
    for p in fp.Pads():
        if p.GetNumber() == str(num): return p
    raise KeyError((fp.GetReference(), num))

def padxy(fp, num):
    v = pad(fp, num).GetPosition(); return (ToMM(v.x), ToMM(v.y))

def setnet(fp, num, n):
    for p in fp.Pads():
        if p.GetNumber() == str(num): p.SetNet(net(n))

def track(pts, n, w=0.3, layer=pcbnew.F_Cu, lock=True):
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(b); t.SetStart(P(x1, y1)); t.SetEnd(P(x2, y2))
        t.SetWidth(MM(w)); t.SetLayer(layer); t.SetNet(net(n)); t.SetLocked(lock); b.Add(t)

def via(x, y, n, lock=True):
    v = pcbnew.PCB_VIA(b); v.SetPosition(P(x, y)); v.SetDrill(MM(0.3)); v.SetWidth(MM(0.6))
    v.SetNet(net(n)); v.SetLocked(lock); b.Add(v)

def rot(lx, ly, deg):
    a = math.radians(deg); c, s = round(math.cos(a)), round(math.sin(a))
    # KiCad: orientamento positivo = antiorario a schermo (y verso il basso)
    return (lx * c + ly * s, -lx * s + ly * c)

def gnd_via_to(x, y, px, py):
    via(x, y, "GND"); track([(px, py), (x, y)], "GND", 0.4)

# ---------------- LED ----------------
# Il firmware per esp32dev usa LightSensorPosition::Bottom (clockfaces.h, wordclock.cpp):
#  - angoli: 4 mini schede staccabili col LED, in fondo alla catena: basso-sx, alto-sx, alto-dx, basso-dx (J7..J10)
#  - griglia: ColumnMajorAlternating270Layout  ->  parte dalla riga in basso, da sinistra, a serpentina
# Cioe' esattamente la disposizione "Top" ruotata di 180 gradi attorno al centro delle lettere.
leds = []   # (x, y, rot)
top = []
for idx in range(COLS * ROWS):
    y = idx // COLS
    x = (idx % COLS) if (y & 1) else (COLS - 1 - (idx % COLS))   # ColumnMajorAlternating90Layout
    top.append((GX0 + x * PITCH, GY0 + y * PITCH, 180 if (y & 1) else 0))
CX, CY = GX0 + 5 * PITCH, GY0 + 4.5 * PITCH
for (x, y, r) in top:
    leds.append((2 * CX - x, 2 * CY - y, (r + 180) % 360))

ledfp = []
for k, (x, y, r) in enumerate(leds):
    n = k + 1
    fp = place("LED_SMD", "LED_WS2812B_PLCC4_5.0x5.0mm_P3.2mm", f"LED{n}", x, y, r, value="XL-5050RGBC-2812B")
    setnet(fp, 1, "+5V"); setnet(fp, 3, "GND")
    setnet(fp, 4, "DATA0" if k == 0 else f"D{k}")
    setnet(fp, 2, f"D{k+1}")
    ledfp.append(fp)
    # via di massa accanto a VSS
    dx, dy = rot(4.2, 1.65, r); px, py = padxy(fp, 3)
    gnd_via_to(x + dx, y + dy, px, py)
    # condensatore 100 nF
    cx, cy = rot(0, -4.3, r)
    c = place("Capacitor_SMD", "C_0603_1608Metric", f"C{100+n}", x + cx, y + cy, r, value="100nF")
    setnet(c, 1, "+5V"); setnet(c, 2, "GND")
    vx, vy = rot(0.775, -5.6, r); px, py = padxy(c, 2)
    gnd_via_to(x + vx, y + vy, px, py)

# tracce dati della griglia (indici 0..109)
for k in range(len(leds) - 1):
    a, bfp = ledfp[k], ledfp[k + 1]
    (x1, y1), (x2, y2) = padxy(a, 2), padxy(bfp, 4)
    n = f"D{k+1}"
    if abs(y1 - y2) < 1:          # non succede con questo layout
        track([(x1, y1), (x2, y2)], n)
    elif abs(leds[k][1] - leds[k + 1][1]) < 1:   # stessa riga
        s = -1 if x2 < x1 else 1
        xa = x1 + 3 * s; xb = xa + 3.3 * s
        track([(x1, y1), (xa, y1), (xb, y2), (x2, y2)], n)
    else:                         # cambio riga, all'estremita'
        s = -1 if x1 < 125 else 1
        xe = x1 + 3.55 * s
        track([(x1, y1), (xe, y1), (xe, y2), (x2, y2)], n)

def smd(kind, ref, x, y, r, value, n1, n2):
    lib, name = {"C": ("Capacitor_SMD", "C_0603_1608Metric"), "R": ("Resistor_SMD", "R_0603_1608Metric"),
                 "C8": ("Capacitor_SMD", "C_0805_2012Metric"), "CE": ("Capacitor_SMD", "CP_Elec_6.3x5.4")}[kind]
    fp = place(lib, name, ref, x, y, r, value=value)
    setnet(fp, 1, n1); setnet(fp, 2, n2); return fp

def gnd_out(fp, num, d=1.5):
    # via sulla prosecuzione centro-componente -> pad
    px, py = padxy(fp, num); c = fp.GetPosition(); cx, cy = ToMM(c.x), ToMM(c.y)
    vx, vy = px - cx, py - cy; L = math.hypot(vx, vy) or 1
    gnd_via_to(px + vx / L * d, py + vy / L * d, px, py)

# ---------------- angoli dei minuti ----------------
# Quattro presine JST-SH: 1 GND, 2 +5V, 3 dati verso il LED, 4 dati di ritorno. Cavetti Qwiic / STEMMA QT da 10 cm.
# Sono in fondo alla catena: se un cavetto si stacca, lettere e ore funzionano lo stesso.
def presa(ref, x, y, r, names, value="SM04B-SRSS-TB"):
    fp = place("Connector_JST", "JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal", ref, x, y, r, value=value)
    for k, nm in enumerate(names): setnet(fp, k + 1, nm)
    pad(fp, 2).SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
    return fp
N = len(leds)
def MT(fp, c, j, g, v, di, do):      # tracce di una mini scheda
    p1, p2, p3, p4 = (padxy(fp, t) for t in (1, 2, 3, 4)); j1, j3, j4 = (padxy(j, t) for t in (1, 3, 4))
    cx = (p1[0] + p4[0]) / 2
    track([p4, (j3[0] - 1.65 - (j3[1] - p4[1]), p4[1]), (j3[0] - 1.65, j3[1]), j3], di, 0.25)
    track([p2, (cx - 0.6, p2[1]), (cx, p2[1] - 0.6), (cx, p1[1] - 1.4), (j4[0] - 0.95, p1[1] - 1.4), j4], do, 0.25)
    for x in (cx - 1.2, cx + 1.2): via(x, p1[1] + 1.6, v)       # i 5 V passano sotto la traccia dati
    track([(cx - 1.2, p1[1] + 1.6), (cx + 1.2, p1[1] + 1.6)], v, 0.5, layer=pcbnew.B_Cu)
    via(p3[0], p3[1] + 1.7, g); track([p3, (p3[0], p3[1] + 1.7)], g, 0.4)
    c2 = padxy(c, 2); via(c2[0] + 1.5, c2[1], g); track([c2, (c2[0] + 1.5, c2[1])], g, 0.4)
    via(j1[0] - 1.6, j1[1] + 0.4, g); track([j1, (j1[0] - 1.6, j1[1] + 0.4)], g, 0.4)
J7 = presa("J7", 16.9, 222, 270, ["GND", "+5V", f"D{N}", f"D{N+1}"])       # basso a sinistra
J8 = presa("J8", 22, 10.9, 180, ["GND", "+5V", f"D{N+1}", f"D{N+2}"])      # alto a sinistra
J9 = presa("J9", 228, 10.9, 180, ["GND", "+5V", f"D{N+2}", f"D{N+3}"])     # alto a destra
J10 = presa("J10", 233.1, 222, 90, ["GND", "+5V", f"D{N+3}", f"D{N+4}"])   # basso a destra
for fp, dx, dy in ((J7, 1.9, 0), (J8, 0, 1.9), (J9, 0, 1.9), (J10, -1.9, 0)):
    px, py = padxy(fp, 1); gnd_via_to(px + dx, py + dy, px, py)
TW = 0.25
q = padxy(ledfp[-1], 2); p3 = padxy(J7, 3)
track([q, (16.3, q[1]), (16.3, 215.7), (17.1, 216.5), (17.1, p3[1]), p3], f"D{N}", TW)
p4, p3 = padxy(J7, 4), padxy(J8, 3)
track([p4, (16.35, p4[1]), (16.35, 217.8), (15.3, 216.75), (15.3, 14.2), (p3[0], 14.2), p3], f"D{N+1}", TW)
p4, p3 = padxy(J8, 4), padxy(J9, 3)
track([p4, (p4[0], 11.2), (26, 11.2), (26, 14.2), (p3[0], 14.2), p3], f"D{N+2}", TW)
p4, p3 = padxy(J9, 4), padxy(J10, 3)
track([p4, (p4[0], 11.2), (232.5, 11.2), (234.7, 13.4), (234.7, 215.8), (233, 217.5), (233, p3[1]), p3], f"D{N+3}", TW)

# ---------------- ESP32-S3 saldato, attacco antenna verso il basso ----------------
EX, EY = 98.0, 233.25
U1 = place("RF_Module", "ESP32-S3-WROOM-1", "U1", EX, EY, 180, value="ESP32-S3-WROOM-1U-N8R2")
PINS = {1: "GND", 2: "+3V3", 3: "EN", 25: "LED_33", 5: "SCL", 6: "SDA", 13: "USB_DN", 14: "USB_DP",       # IO48, IO5, IO6, IO19, IO20
        27: "BOOT", 31: "RAD_OUT", 32: "RAD_TX", 33: "RAD_RX",                      # IO0, IO38, IO39, IO40
        34: "MIC_SCK", 35: "MIC_WS", 38: "MIC_SD", 40: "GND", 41: "GND"}             # IO41, IO42, IO2
for n, nm in PINS.items(): setnet(U1, n, nm)
for p in U1.Pads():
    if p.GetNumber() == "41" and p.GetDrillSize().x: p.SetDrillSize(VECTOR2I(MM(0.3), MM(0.3))); p.SetSize(VECTOR2I(MM(0.6), MM(0.6)))
px, py = padxy(U1, 1); gnd_via_to(px + 1.7, py, px, py)
px, py = padxy(U1, 40); gnd_via_to(px - 1.7, py, px, py)
C5 = smd("C", "C5", EX + 13.5, 236.6, 0, "100nF", "+3V3", "GND"); gnd_out(C5, 2)
C6 = smd("C8", "C6", EX + 13.8, 234.2, 0, "10uF", "+3V3", "GND"); gnd_out(C6, 2)
R4 = smd("R", "R4", EX + 13.5, 231.8, 0, "10k", "EN", "+3V3")
C7 = smd("C", "C7", EX + 13.5, 229.4, 0, "1uF", "EN", "GND"); gnd_out(C7, 2)

# ---------------- USB-C: alimentazione 5 V e programmazione ----------------
J1 = place("Connector_USB", "USB_C_Receptacle_HRO_TYPE-C-31-M-12", "J1", CUTX - 3.2, 238.5, 90, value="TYPE-C-31-M-12")
for n in ("A1", "A12", "B1", "B12", "S1"): setnet(J1, n, "GND")
for n in ("A4", "A9", "B4", "B9"): setnet(J1, n, "+5V")
setnet(J1, "A5", "CC1"); setnet(J1, "B5", "CC2")
for n in ("A6", "B6"): setnet(J1, n, "USB_DP")
for n in ("A7", "B7"): setnet(J1, n, "USB_DN")
sh = sorted([(ToMM(p.GetPosition().x), ToMM(p.GetPosition().y)) for p in J1.Pads() if p.GetNumber() == "S1"])
for n in ("A1", "A12"):
    px, py = padxy(J1, n); sx, sy = min(sh[:2], key=lambda q: abs(q[1] - py))
    track([(px, py), (sx, sy)], "GND", 0.5)
    gnd_via_to(px - 1.5, py, px, py)
R5 = smd("R", "R5", 154.2, 239.75, 0, "5.1k", "GND", "CC1"); gnd_out(R5, 1)
R6 = smd("R", "R6", 154.2, 236.75, 0, "5.1k", "GND", "CC2"); gnd_out(R6, 1)
track([padxy(J1, "A5"), padxy(R5, 2)], "CC1", 0.2)
track([padxy(J1, "B5"), padxy(R6, 2)], "CC2", 0.2)
ux, uy = padxy(J1, "A6"); ty = padxy(J1, "B6")[1]
track([(ux, uy), (158.7, uy), (158.7, ty)], "USB_DP", 0.2); track([(ux, ty), (152.5, ty)], "USB_DP", 0.2)
ny, ny2 = padxy(J1, "B7")[1], padxy(J1, "A7")[1]
track([(ux, ny), (161.1, ny), (161.1, ny2), (ux, ny2)], "USB_DN", 0.2)
track([(ux, ny), (158.0, ny), (157.1, ny - 0.9), (152.5, ny - 0.9)], "USB_DN", 0.2)
# i due lati del 5 V del connettore uniti sul retro, sotto le linee dati
for y in (padxy(J1, "A4")[1], padxy(J1, "A9")[1]):
    track([(ux, y), (157.0, y)], "+5V", 0.6)
    for x in (157.85, 157.0): via(x, y, "+5V")
track([(157.4, padxy(J1, "A4")[1]), (157.4, padxy(J1, "A9")[1])], "+5V", 1.2, layer=pcbnew.B_Cu)
C3 = smd("CE", "C3", 158.5, 226.5, 0, "100uF 16V", "+5V", "GND"); gnd_out(C3, 2, 2.6)

cx, cy = padxy(C3, 1)
track([(cx, cy), (cx, 229), (156.7, 230), (156.7, 235.6)], "+5V", 1.2)

(x14, y14), (x13, y13) = padxy(U1, 14), padxy(U1, 13)
track([(152.5, ty), (148.6, ty), (148.6 - (ty - y14), y14), (x14, y14)], "USB_DP", 0.25)
track([(152.5, ny - 0.9), (146.5, ny - 0.9), (146.5 - (ny - 0.9 - y13), y13), (x13, y13)], "USB_DN", 0.25)

# regolatore 3,3 V
U4 = place("Package_TO_SOT_SMD", "SOT-223-3_TabPin2", "U4", 147, 225.5, 180, value="AMS1117-3.3")
setnet(U4, 1, "GND"); setnet(U4, 2, "+3V3"); setnet(U4, 3, "+5V")
px, py = padxy(U4, 1); gnd_via_to(px, py + 1.9, px, py)
C8 = smd("C8", "C8", 147, 220.4, 0, "10uF", "GND", "+5V"); gnd_out(C8, 1)
C9 = smd("C8", "C9", 145, 231, 0, "10uF", "+3V3", "GND"); gnd_out(C9, 2)

# 5 V del regolatore preso direttamente dall'area LED, sopra le linee dati
cx, cy = padxy(C8, 2); x3, y3 = padxy(U4, 3)
track([(x3, y3), (x3, cy + 0.6), (cx, cy), (cx, 215)], "+5V", 0.8)
# dorsale 3,3 V sul retro verso i sensori
px, py = padxy(U1, 2)
track([(px, py), (EX + 11.2, py), padxy(C5, 1)], "+3V3", 0.5); via(EX + 11.2, py, "+3V3")
track([(EX + 11.2, py), (EX + 10.3, 236.4), (40, 236.4), (40, 242.5)], "+3V3", 0.6, layer=pcbnew.B_Cu)

# ---------------- dati LED a 5 V (vicino al primo LED) ----------------
U2 = place("Package_TO_SOT_SMD", "SOT-23-5", "U2", 47, 217.5, 180, value="SN74AHCT1G125DBVR")
setnet(U2, 1, "GND"); setnet(U2, 2, "LED_33"); setnet(U2, 3, "GND"); setnet(U2, 4, "DATA_SH"); setnet(U2, 5, "+5V")
for num in (1, 3):
    px, py = padxy(U2, num); gnd_via_to(px + 1.6, py, px, py)
C2 = smd("C", "C2", 47, 213.2, 180, "100nF", "GND", "+5V"); gnd_out(C2, 1)
R3 = smd("R", "R3", 40, 216.5, 180, "330", "DATA_SH", "DATA0")
for ref, x, y, r in (("C4", 189.5, 227, 0), ("C10", 201.5, 227, 0), ("C11", 28, 230, 90)):
    c = smd("CE", ref, x, y, r, "100uF 16V", "+5V", "GND"); gnd_out(c, 2, 2.2)
    for p in c.Pads():
        if p.GetNumber() == "1": p.SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)

# ---------------- sensori ----------------
# luce ambiente, sul davanti dietro l'acrilico
U3 = place("OptoDevice", "Lite-On_LTR-303ALS-01", "U3", 125, 234, 0, value="LTR-303ALS-01")
setnet(U3, 1, "+3V3"); setnet(U3, 3, "GND"); setnet(U3, 4, "SCL"); setnet(U3, 6, "SDA")
px, py = padxy(U3, 3); gnd_via_to(px - 1.5, py + 0.6, px, py)
C12 = smd("C", "C12", 121, 231.4, 0, "100nF", "GND", "+3V3"); gnd_out(C12, 1)
R1 = smd("R", "R1", 130, 229, 90, "4.7k", "SDA", "+3V3")
R2 = smd("R", "R2", 133, 229, 90, "4.7k", "SCL", "+3V3")
# I2C esterno: piedinatura Qwiic / STEMMA QT
J2 = place("Connector_JST", "JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal", "J2", 138.5, 242.4, 0, value="SM04B-SRSS-TB")
for n, nm in ((1, "GND"), (2, "+3V3"), (3, "SDA"), (4, "SCL"), ("MP", "GND")): setnet(J2, n, nm)
px, py = padxy(J2, 1); gnd_via_to(px, py - 1.6, px, py)
for p in J2.Pads():
    if p.GetNumber() == "MP":
        x, y = ToMM(p.GetPosition().x), ToMM(p.GetPosition().y); gnd_via_to(x + (1.5 if x > 138.5 else -1.5), y, x, y)
# fori facoltativi (non montati): microfono, radar di presenza, ripristino
def holes(ref, n, x, y, value, names):
    fp = place("Connector_PinHeader_2.54mm", f"PinHeader_1x{n:02d}_P2.54mm_Vertical", ref, x, y, 90, value=value)
    for k, nm in enumerate(names): setnet(fp, k + 1, nm)
    return fp
J3 = holes("J3", 6, 40, 242.5, "MIC INMP441", ["+3V3", "GND", "MIC_SCK", "MIC_WS", "MIC_SD", "GND"])
for n, k, xd in ((34, 3, 53), (35, 4, 56)):      # segnali del microfono, sul davanti
    (x1, y1), (x2, y2) = padxy(U1, n), padxy(J3, k)
    track([(x1, y1), (x2 + (xd - x2), y1), (x2, y1 + xd - x2), (x2, y2)], ["MIC_SCK", "MIC_WS"][n - 34], 0.25)
J4 = holes("J4", 5, 55, 224, "RADAR LD2410C", ["RAD_OUT", "RAD_TX", "RAD_RX", "GND", "+5V"])
J5 = holes("J5", 3, 76, 224, "RIPRISTINO", ["BOOT", "GND", "EN"])

x, y = padxy(J4, 5); track([(x, y), (x, 215.5)], "+5V", 0.8, layer=pcbnew.B_Cu); via(x, 215.5, "+5V")

for n in (4, 5): pad(J4, n).SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)

# scritte sul retro, dove si lavora a scheda montata
def label(txt, x, y, size=1.0, ang=0, layer=pcbnew.B_SilkS):
    t = pcbnew.PCB_TEXT(b); t.SetText(txt); t.SetPosition(P(x, y)); t.SetLayer(layer)
    t.SetTextSize(VECTOR2I(MM(size), MM(size))); t.SetTextThickness(MM(size * 0.15)); t.SetTextAngleDegrees(ang)
    t.SetMirrored(layer == pcbnew.B_SilkS); b.Add(t)
for fp, title, names, dy in ((J3, "MICROFONO INMP441", ["3V3", "GND", "SCK", "WS", "SD", "L/R"], -3.2),
                             (J4, "RADAR LD2410C", ["OUT", "TX", "RX", "GND", "5V"], 3.2),
                             (J5, "RIPRISTINO", ["BOOT", "GND", "EN"], 3.2)):
    for k, nm in enumerate(names):
        x, y = padxy(fp, k + 1); label(nm, x, y + dy, 0.8, 90)
    label(title, (padxy(fp, 1)[0] + x) / 2, y + dy * 1.75, 1.0)
label("I2C / QWIIC 3V3", 138.5, 236.5); label("USB-C 5V 3A", 158, 231.5)
label("WordClock 2  v3  ESP32-S3", 125, 213.5, 1.5)
for t, x, y, an in (("LED ANGOLO 5V", 27, 222, 90), ("LED ANGOLO 5V", 36, 11, 0), ("LED ANGOLO 5V", 214, 11, 0), ("LED ANGOLO 5V", 226, 222, 90)): label(t, x, y, 1.0, an)
label("GND", 135.6, 238.6, 0.8, 90, pcbnew.F_SilkS)

for i, (x, y) in enumerate([(35, 35), (215, 35), (35, 195), (215, 195), (115, 115)]):
    place("MountingHole", "MountingHole_3.2mm_M3", f"H{i+1}", x, y, value="M3")
for fp in (J1, C3, U4, C8):
    for p in fp.Pads():
        if p.GetNetname() == "+5V": p.SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)

# ---------------- bordo e zone ----------------
# Quattro mini schede (15 x 12,5 mm) nell'angolo che va comunque tolto per lo spinotto USB-C: si staccano a mano.
MINI = [169.2 + 17 * k for k in range(4)]; MW, MY = 15.0, 233.5
def linea(pts):
    for p, q in zip(pts, pts[1:]):
        e = pcbnew.PCB_SHAPE(b); e.SetShape(pcbnew.SHAPE_T_SEGMENT); e.SetStart(P(*p)); e.SetEnd(P(*q))
        e.SetLayer(pcbnew.Edge_Cuts); e.SetWidth(MM(0.1)); b.Add(e)
bordo = [(CUTX, H), (X0, H), (X0, Y0), (W, Y0), (W, CUTY)]
for mx in reversed(MINI):
    t0, t1 = mx + MW / 2 - 2, mx + MW / 2 + 2      # linguetta da 4 mm con i forellini
    bordo += [(t1, CUTY), (t1, MY), (mx + MW, MY), (mx + MW, H), (mx, H), (mx, MY), (t0, MY), (t0, CUTY)]
linea(bordo + [(CUTX, CUTY), (CUTX, H)])

def zone(layer, n, pts, prio=0, keepout=False):
    z = pcbnew.ZONE(b)
    if layer is not None: z.SetLayer(layer)
    if keepout:
        z.SetIsRuleArea(True); z.SetDoNotAllowCopperPour(True); z.SetDoNotAllowVias(False)
        z.SetDoNotAllowTracks(False); z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
        ls = pcbnew.LSET(); ls.AddLayer(pcbnew.F_Cu); ls.AddLayer(pcbnew.B_Cu); z.SetLayerSet(ls)
    else:
        z.SetNet(net(n)); z.SetAssignedPriority(prio)
        z.SetMinThickness(MM(0.25)); z.SetLocalClearance(MM(0.3)); z.SetThermalReliefGap(MM(0.4))
        z.SetThermalReliefSpokeWidth(MM(0.5))
    ol = z.Outline(); ol.NewOutline()
    for x, y in pts: ol.Append(MM(x), MM(y))
    b.Add(z); return z
m = 0.5
AREA = [(X0 + m, Y0 + m), (W - m, Y0 + m), (W - m, CUTY - m), (CUTX - m, CUTY - m), (CUTX - m, H - m), (X0 + m, H - m)]
zone(pcbnew.F_Cu, "+5V", AREA)
zone(pcbnew.B_Cu, "GND", AREA)
for k, mx in enumerate(MINI):
    n = N + 1 + k; g, v, di, do = (f"M{k+1}_{t}" for t in ("GND", "5V", "IN", "OUT"))     # reti proprie: niente rame nelle linguette
    lx, ly = mx + 4.2, (MY + H) / 2 + 0.6
    fp = place("LED_SMD", "LED_WS2812B_PLCC4_5.0x5.0mm_P3.2mm", f"LED{n}", lx, ly, 0, value="XL-5050RGBC-2812B")
    for a, nm in ((1, v), (2, do), (3, g), (4, di)): setnet(fp, a, nm)
    c = place("Capacitor_SMD", "C_0603_1608Metric", f"C{100+n}", lx, ly - 4.3, 0, value="100nF")
    setnet(c, 1, v); setnet(c, 2, g)
    j = presa(f"J{11+k}", mx + MW - 3.3, (MY + H) / 2, 90, [g, v, di, do])
    print("mini", k + 1, {t: padxy(j, t) for t in (1, 2, 3, 4)}, {t: padxy(fp, t) for t in (1, 2, 3, 4)}, padxy(c, 1), padxy(c, 2))
    MT(fp, c, j, g, v, di, do)
    R = [(mx + m, MY + m), (mx + MW - m, MY + m), (mx + MW - m, H - m), (mx + m, H - m)]
    zone(pcbnew.F_Cu, v, R, 2); zone(pcbnew.B_Cu, g, R, 2)
    label(f"{'ABCD'[k]}", mx + 4, ly, 2.0)
    for i in range(5):
        h = pcbnew.FOOTPRINT(b); h.SetReference(f"H{10+k}{i}"); h.Reference().SetVisible(False); h.Value().SetVisible(False)
        h.SetAttributes(pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_EXCLUDE_FROM_POS_FILES)
        pd = pcbnew.PAD(h); pd.SetAttribute(pcbnew.PAD_ATTRIB_NPTH); pd.SetShape(pcbnew.PAD_SHAPE_CIRCLE)
        pd.SetSize(VECTOR2I(MM(0.5), MM(0.5))); pd.SetDrillSize(VECTOR2I(MM(0.5), MM(0.5))); pd.SetLayerSet(pd.UnplatedHoleMask())
        h.Add(pd); b.Add(h); h.SetPosition(P(mx + MW / 2 + (i - 2) * 0.8, CUTY + 0.25))

ds.m_TrackMinWidth = MM(0.2)
ds.SetCustomTrackWidth(MM(0.3))
pcbnew.SaveBoard(sys.argv[1], b)
print("LED:", len(leds), "footprint:", len(b.GetFootprints()), "reti:", len(nets))
