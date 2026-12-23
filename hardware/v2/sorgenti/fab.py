# Lista componenti (BOM) e posizioni (CPL) nel formato JLCPCB
import pcbnew, sys, csv, collections
b = pcbnew.LoadBoard(sys.argv[1]); out = sys.argv[2]
LCSC = {  # (valore, footprint) -> codice LCSC
 ("WS2812B-B/W", "LED_WS2812B_PLCC4_5.0x5.0mm_P3.2mm"): "C114586",
 ("100nF", "C_0603_1608Metric"): "C14663",
 ("4.7k", "R_0603_1608Metric"): "C23162",
 ("10k", "R_0603_1608Metric"): "C25804",
 ("330", "R_0603_1608Metric"): "C23138",
 ("0R", "R_0805_2012Metric"): "C17477",
 ("DS3231SN#", "SOIC-16W_7.5x10.3mm_P1.27mm"): "C722469",
 ("SN74AHCT1G125DBVR", "SOT-23-5"): "C7484",
 ("SS34", "D_SMA"): "C8678",
 ("PTC 4A hold", "Fuse_2920_7451Metric"): "C495360",
 ("Female 1x19 2.54", "PinSocket_1x19_P2.54mm_Vertical"): "C319202",
 ("Mic INMP441", "PinSocket_1x06_P2.54mm_Vertical"): "C40877",
 ("KF301-5.0-2P", "TerminalBlock_Phoenix_MKDS-1,5-2_1x02_P5.00mm_Horizontal"): "C474881",
 ("Sensori I2C", "PinSocket_1x04_P2.54mm_Vertical"): "C2718488",
 ("Sensore presenza", "PinSocket_1x03_P2.54mm_Vertical"): "C146243",
 ("1000uF 10V", "CP_Radial_D10.0mm_P5.00mm"): "C2841499",
 ("CR2032 holder", "BatteryHolder_Keystone_103_1x20mm"): "C238065",
 ("GL5537", "R_LDR_5.2x5.2mm_P3.5mm_Horizontal"): "C10080",
}
groups = collections.OrderedDict(); rows = []
for fp in sorted(b.GetFootprints(), key=lambda f: f.GetReference()):
    ref = fp.GetReference(); fpn = fp.GetFPID().GetLibItemName().wx_str()
    if ref.startswith("H"): continue
    key = (fp.GetValue(), fpn)
    if key not in LCSC: raise SystemExit("manca codice LCSC: %s %s" % (ref, key))
    groups.setdefault(key, []).append(ref)
    p = fp.GetPosition()
    rows.append([ref, "%.3fmm" % pcbnew.ToMM(p.x), "%.3fmm" % -pcbnew.ToMM(p.y),
                 "Bottom" if fp.IsFlipped() else "Top", "%.1f" % (fp.GetOrientationDegrees() % 360)])
with open(out + "/wordclock2_BOM_JLCPCB.csv", "w", newline="") as f:
    w = csv.writer(f); w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #", "Qty"])
    for (val, fpn), refs in groups.items():
        w.writerow([val, ",".join(refs), fpn, LCSC[(val, fpn)], len(refs)])
with open(out + "/wordclock2_CPL_JLCPCB.csv", "w", newline="") as f:
    w = csv.writer(f); w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"]); w.writerows(rows)
for (val, fpn), refs in groups.items(): print(len(refs), val, LCSC[(val, fpn)])
