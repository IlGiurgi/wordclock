# Lista componenti (BOM) e posizioni (CPL) nel formato JLCPCB
import math, pcbnew, sys, csv, collections
b = pcbnew.LoadBoard(sys.argv[1]); out = sys.argv[2]
LCSC = {  # (valore, footprint) -> codice LCSC
 ("XL-5050RGBC-2812B", "LED_WS2812B_PLCC4_5.0x5.0mm_P3.2mm"): "C2843785",
 ("ESP32-S3-WROOM-1U-N8R2", "ESP32-S3-WROOM-1"): "C3013944",
 ("TYPE-C-31-M-12", "USB_C_Receptacle_HRO_TYPE-C-31-M-12"): "C165948",
 ("AMS1117-3.3", "SOT-223-3_TabPin2"): "C6186",
 ("SN74AHCT1G125DBVR", "SOT-23-5"): "C7484",
 ("S3B-PH-SM4-TB", "JST_PH_S3B-PH-SM4-TB_1x03-1MP_P2.00mm_Horizontal"): "C265101",
 ("SN74AHCT125PWR", "TSSOP-14_4.4x5mm_P0.65mm"): "C36365",
 ("SM04B-SRSS-TB", "JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal"): "C160404",
 ("100nF", "C_0603_1608Metric"): "C14663",
 ("1uF", "C_0603_1608Metric"): "C15849",
 ("10uF", "C_0805_2012Metric"): "C15850",
 ("100uF 16V", "CP_Elec_6.3x5.4"): "C2887276",
 ("4.7k", "R_0603_1608Metric"): "C23162",
 ("5.1k", "R_0603_1608Metric"): "C23186",
 ("10k", "R_0603_1608Metric"): "C25804",
 ("330", "R_0603_1608Metric"): "C23138",
}
# Differenze fra il verso/centro del modello KiCad e quello della libreria JLCPCB,
# controllate nell'anteprima JLCPCB: footprint -> (gradi, dx, dy) con dx, dy in mm
# nel sistema del footprint non ruotato (x a destra, y in alto).
CORR = {
 "LED_WS2812B_PLCC4_5.0x5.0mm_P3.2mm": (-90, 0, 0),
 "SOT-23-5": (180, 0, 0),
 "SOT-223-3_TabPin2": (180, 0, 0),
 "Lite-On_LTR-303ALS-01": (-90, 0, 0),
 "TSSOP-14_4.4x5mm_P0.65mm": (-90, 0, 0),
 "JST_PH_S3B-PH-SM4-TB_1x03-1MP_P2.00mm_Horizontal": (180, 0, 0),
 "ESP32-S3-WROOM-1": (0, 0, -3.15),                       # il -1U e' piu' corto del -1
 "USB_C_Receptacle_HRO_TYPE-C-31-M-12": (0, 0, 1.45),
}
groups = collections.OrderedDict(); rows = []
for fp in sorted(b.GetFootprints(), key=lambda f: f.GetReference()):
    ref = fp.GetReference(); fpn = fp.GetFPID().GetLibItemName().wx_str()
    if ref.startswith("H") or ref in ("J3", "J4", "J5"): continue   # fori facoltativi, non montati
    key = (fp.GetValue(), fpn)
    if key not in LCSC: raise SystemExit("manca codice LCSC: %s %s" % (ref, key))
    groups.setdefault(key, []).append(ref)
    p = fp.GetPosition(); ang = fp.GetOrientationDegrees()
    drot, dx, dy = CORR.get(fpn, (0, 0, 0)); a = math.radians(ang)
    x = pcbnew.ToMM(p.x) + dx * math.cos(a) - dy * math.sin(a)
    y = -pcbnew.ToMM(p.y) + dx * math.sin(a) + dy * math.cos(a)
    rows.append([ref, "%.3fmm" % x, "%.3fmm" % y,
                 "Bottom" if fp.IsFlipped() else "Top", "%.1f" % ((ang + drot) % 360)])
with open(out + "/wordclock2_BOM_JLCPCB.csv", "w", newline="") as f:
    w = csv.writer(f); w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #", "Qty"])
    for (val, fpn), refs in groups.items():
        w.writerow([val, ",".join(refs), fpn, LCSC[(val, fpn)], len(refs)])
with open(out + "/wordclock2_CPL_JLCPCB.csv", "w", newline="") as f:
    w = csv.writer(f); w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"]); w.writerows(rows)
for (val, fpn), refs in groups.items(): print(len(refs), val, LCSC[(val, fpn)])
