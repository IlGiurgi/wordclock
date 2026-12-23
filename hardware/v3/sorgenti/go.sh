export TOPONLY=toponly ANY="LED_33 USB_DP USB_DN CC1 CC2 SDA SCL EN BOOT MIC_SD MIC_WS MIC_SCK RAD_RX RAD_TX RAD_OUT DATA0 DATA_SH +3V3 $EXTRA"
bash build.sh; grep -A1 "completed\|INFO.*fail" out/fr.log | tail -3
/usr/bin/python3 islands.py out/wc2_filled.kicad_pcb
grep -A3 -E "^\[(unconn|clear|short|starv|solder_mask_b|copper_edge|items_not|courtyards|hole|npth|track_d|via_d|edge)" out/drc2.rpt | cut -c1-150 | head -${1:-60}
