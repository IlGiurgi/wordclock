#!/usr/bin/python3
# Genera la scheda WordClock 2 (KiCad 7). Sorgente di verita' per footprint, reti e tracce della griglia LED.
import pcbnew, math, sys, os
from pcbnew import VECTOR2I, FromMM as MM, ToMM

FPL = "/usr/share/kicad/footprints/"
W, H = 250.0, 250.0
PITCH = 20.0
GX0, GY0 = 25.0, 25.0           # centro LED colonna 0 / riga 0
COLS, ROWS = 11, 10
CORNERS = [(10, 10), (10, 220), (240, 220), (240, 10)]   # TL, BL, BR, TR (ordine "Top"; poi ruotato di 180 gradi)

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
#  - angoli: indice = (angolo + 2) % 4  ->  catena BR, TR, TL, BL
#  - griglia: ColumnMajorAlternating270Layout  ->  parte dalla riga in basso, da sinistra, a serpentina
# Cioe' esattamente la disposizione "Top" ruotata di 180 gradi attorno al centro delle lettere.
leds = []   # (x, y, rot)
top = [(x, y, 0) for (x, y) in CORNERS]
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
    fp = place("LED_SMD", "LED_WS2812B_PLCC4_5.0x5.0mm_P3.2mm", f"LED{n}", x, y, r, value="WS2812B-B/W")
    setnet(fp, 1, "+5V"); setnet(fp, 3, "GND")
    setnet(fp, 4, "DATA0" if k == 0 else f"D{k}")
    if k < len(leds) - 1: setnet(fp, 2, f"D{k+1}")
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

# tracce dati della griglia (indici 4..113)
for k in range(4, len(leds) - 1):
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

# ---------------- ESP32 DevKitC (retro, su zoccoli) ----------------
ROWL = ["3V3","EN","VP","VN","IO34","IO35","IO32","IO33","IO25","IO26","IO27","IO14","IO12","GND","IO13","SD2","SD3","CMD","5V"]
ROWR = ["GND","IO23","IO22","TXD","RXD","IO21","GND","IO19","IO18","IO5","IO17","IO16","IO4","IO0","IO2","IO15","SD1","SD0","CLK"]
NETMAP = {"IO27":"GPIO27", "3V3":"+3V3","GND":"GND","IO32":"GPIO32","IO33":"GPIO33","IO25":"MIC_WS","IO26":"MIC_SCK",
          "IO35":"MIC_SD","IO21":"SDA","IO22":"SCL","5V":"ESP5V"}
ESP_X1 = 130.0          # pin 1 (lato antenna)
def socket(ref, y, names):
    # pin 1 a (ESP_X1, y), pin successivi verso x decrescente
    fp = place("Connector_PinSocket_2.54mm", "PinSocket_1x19_P2.54mm_Vertical", ref, ESP_X1, y, 0, back=True, value="Female 1x19 2.54")
    for r in (0, 90, 180, 270):
        fp.SetOrientationDegrees(r)
        x2, y2 = padxy(fp, 2)
        if abs(x2 - (ESP_X1 - 2.54)) < 0.01 and abs(y2 - y) < 0.01: break
    else: raise SystemExit("orientamento zoccolo")
    for i, nm in enumerate(names):
        if nm in NETMAP: setnet(fp, i + 1, NETMAP[nm])
    return fp
J2 = socket("J2", 241.0, ROWL)
J3 = socket("J3", 241.0 - 25.4, ROWR)
J4 = socket("J4", 241.0 - 27.94, ROWR)

# ---------------- elettronica ----------------
U1 = place("Package_SO", "SOIC-16W_7.5x10.3mm_P1.27mm", "U1", 68, 231, 0, value="DS3231SN#")
for p in range(5, 14): setnet(U1, p, "GND")
setnet(U1, 2, "+3V3"); setnet(U1, 14, "VBAT"); setnet(U1, 15, "SDA"); setnet(U1, 16, "SCL")
C1 = place("Capacitor_SMD", "C_0603_1608Metric", "C1", 58, 224, 90, value="100nF"); setnet(C1, 1, "+3V3"); setnet(C1, 2, "GND")
R1 = place("Resistor_SMD", "R_0603_1608Metric", "R1", 78, 224, 90, value="4.7k"); setnet(R1, 1, "+3V3"); setnet(R1, 2, "SDA")
R2 = place("Resistor_SMD", "R_0603_1608Metric", "R2", 81, 224, 90, value="4.7k"); setnet(R2, 1, "+3V3"); setnet(R2, 2, "SCL")
BT1 = place("Battery", "BatteryHolder_Keystone_103_1x20mm", "BT1", 32, 238, 0, back=True, value="CR2032 holder")
# pad 1 = +, pad 2 = - (verificato sul footprint Keystone 103)
setnet(BT1, 1, "VBAT"); setnet(BT1, 2, "GND")

U2 = place("Package_TO_SOT_SMD", "SOT-23-5", "U2", 110, 228, 0, value="SN74AHCT1G125DBVR")
setnet(U2, 1, "GND"); setnet(U2, 2, "GPIO32"); setnet(U2, 3, "GND"); setnet(U2, 4, "DATA_SH"); setnet(U2, 5, "+5V")
C2 = place("Capacitor_SMD", "C_0603_1608Metric", "C2", 114, 224, 90, value="100nF"); setnet(C2, 1, "+5V"); setnet(C2, 2, "GND")
R3 = place("Resistor_SMD", "R_0603_1608Metric", "R3", 104, 228, 0, value="330"); setnet(R3, 1, "DATA_SH"); setnet(R3, 2, "DATA0")

D1 = place("Diode_SMD", "D_SMA", "D1", 88, 234, 0, value="SS34")
setnet(D1, 1, "ESP5V"); setnet(D1, 2, "+5V")     # 1 = catodo

LDR1 = place("OptoDevice", "R_LDR_5.2x5.2mm_P3.5mm_Horizontal", "LDR1", 150, 247.5, 0, back=True, value="GL5537")
setnet(LDR1, 1, "+3V3"); setnet(LDR1, 2, "GPIO33")
R4 = place("Resistor_SMD", "R_0603_1608Metric", "R4", 152, 241, 0, value="10k"); setnet(R4, 1, "GPIO33"); setnet(R4, 2, "GND")

J5 = place("Connector_PinSocket_2.54mm", "PinSocket_1x06_P2.54mm_Vertical", "J5", 160, 237, 90, back=True, value="Mic INMP441")
for i, n in enumerate(["+3V3", "GND", "MIC_SCK", "MIC_WS", "MIC_SD", "GND"]): setnet(J5, i + 1, n)

# Ingresso 5 V: morsetto a vite. Ci si avvitano i due fili di una presa USB-C da pannello
# (montata sul fondo dell'orologio), alimentata da un caricatore USB 5 V 3 A.
J1 = place("TerminalBlock_Phoenix", "TerminalBlock_Phoenix_MKDS-1,5-2_1x02_P5.00mm_Horizontal", "J1", 197, 243, 180, back=True, value="KF301-5.0-2P")
setnet(J1, 1, "VIN"); setnet(J1, 2, "GND")
# Sensori esterni: I2C (temperatura/umidita' ecc.) e ingresso digitale (presenza PIR / radar)
J6 = place("Connector_PinSocket_2.54mm", "PinSocket_1x04_P2.54mm_Vertical", "J6", 158, 229, 90, back=True, value="Sensori I2C")
for k, n in enumerate(["+3V3", "GND", "SDA", "SCL"]): setnet(J6, k + 1, n)
J7 = place("Connector_PinSocket_2.54mm", "PinSocket_1x03_P2.54mm_Vertical", "J7", 170, 229, 90, back=True, value="Sensore presenza")
for k, n in enumerate(["+5V_S", "GND", "GPIO27"]): setnet(J7, k + 1, n)
F1 = place("Fuse", "Fuse_2920_7451Metric", "F1", 186, 236, 180, value="PTC 4A hold")
setnet(F1, 1, "VIN"); setnet(F1, 2, "+5V")
C3 = place("Capacitor_THT", "CP_Radial_D10.0mm_P5.00mm", "C3", 213, 232, 0, back=True, value="1000uF 10V")
setnet(C3, 1, "+5V"); setnet(C3, 2, "GND")
C4 = place("Capacitor_SMD", "C_0603_1608Metric", "C4", 190, 222, 0, value="100nF"); setnet(C4, 1, "+5V"); setnet(C4, 2, "GND")

for i, (x, y) in enumerate([(35, 35), (215, 35), (35, 195), (215, 195), (115, 115)]):
    place("MountingHole", "MountingHole_3.2mm_M3", f"H{i+1}", x, y, value="M3")

# via di massa per i pad SMD GND dell'elettronica
def gnd_out(fp, num, d=1.5):
    # via sulla prosecuzione centro-componente -> pad
    px, py = padxy(fp, num); c = fp.GetPosition(); cx, cy = ToMM(c.x), ToMM(c.y)
    vx, vy = px - cx, py - cy; L = math.hypot(vx, vy) or 1
    gnd_via_to(px + vx / L * d, py + vy / L * d, px, py)
for fp in (C1, R4, C2, C4): gnd_out(fp, 2)
for num, dx in [(1, -1.8), (3, -1.8)]:
    px, py = padxy(U2, num); gnd_via_to(px + dx, py, px, py)
# DS3231: pin 5..13 lato destro/sinistro -> unisco con traccia e via
xs = [padxy(U1, p) for p in range(5, 9)]      # lato sinistro, pin 5-8
track([xs[0], xs[-1]], "GND", 0.4)
gnd_via_to(xs[-1][0] - 1.8, xs[-1][1], *xs[-1])
xs = [padxy(U1, p) for p in range(9, 14)]     # lato destro, pin 9-13
track([xs[0], xs[-1]], "GND", 0.4)
gnd_via_to(xs[0][0] + 1.8, xs[0][1], *xs[0])

# tracce di potenza fatte a mano
track([padxy(F1, 1), padxy(J1, 1)], "VIN", 1.5)
x1, y1 = padxy(D1, 1); x2, y2 = padxy(J2, 19)
track([(x1, y1), (x2, y1 + (x1 - x2)), (x2, y2)], "ESP5V", 0.6)
# 5 V principale: fusibile -> zona dei LED, condensatore grande accanto al fusibile
fx, fy = padxy(F1, 2)
track([(fx, fy), (fx, 212)], "+5V", 2.0)
cx, cy = padxy(C3, 1)
track([(cx, cy), (fx, cy), (fx, fy)], "+5V", 1.5)
# 5 V "di servizio" per ESP32 e traslatore: rete separata, unita al 5 V da una resistenza da 0 ohm
NT = place("Resistor_SMD", "R_0805_2012Metric", "R5", fx - 5, 218, 0, value="0R")
setnet(NT, 1, "+5V_S"); setnet(NT, 2, "+5V")
track([padxy(NT, 2), (fx, 218)], "+5V", 1.0)
for fp, num in [(D1, 2), (U2, 5), (C2, 1)]: setnet(fp, num, "+5V_S")
for fp, num in [(F1, 2), (C3, 1), (C3, 2), (J1, 2), (C4, 1), (NT, 2), (J5, 2), (J5, 6), (BT1, 2), (J6, 2), (J7, 2)]:
    pad(fp, num).SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)

# ---------------- bordo e zone ----------------
def rect_shape(x0, y0, x1, y1, layer):
    for (a, c) in [((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))]:
        s = pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetStart(P(*a)); s.SetEnd(P(*c))
        s.SetLayer(layer); s.SetWidth(MM(0.1)); b.Add(s)
rect_shape(0, 0, W, H, pcbnew.Edge_Cuts)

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
zone(pcbnew.F_Cu, "+5V", [(m, m), (W - m, m), (W - m, H - m), (m, H - m)])
zone(pcbnew.B_Cu, "GND", [(m, m), (W - m, m), (W - m, H - m), (m, H - m)])
zone(None, None, [(131.5, 208.5), (143, 208.5), (143, 249.5), (131.5, 249.5)], keepout=True)

ds.m_TrackMinWidth = MM(0.2)
ds.SetCustomTrackWidth(MM(0.3))
pcbnew.SaveBoard(sys.argv[1], b)
print("LED:", len(leds), "footprint:", len(b.GetFootprints()), "reti:", len(nets))
