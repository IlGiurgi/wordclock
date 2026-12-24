set -e
cd "$(dirname "$0")"; mkdir -p out
/usr/bin/python3 gen_pcb.py out/wordclock2.kicad_pcb
/usr/bin/python3 route.py out/wordclock2.kicad_pcb out/wc2.dsn
/usr/bin/python3 strip_dsn.py out/wc2.dsn out/wc2r.dsn ${TOPONLY}
(cd out && rm -f wc2.ses && timeout 900 xvfb-run -a java -jar ../fr.jar -de wc2r.dsn -do wc2.ses -mp ${MP:-12} -da -oit 3 -mt 1 > fr.log 2>&1)
/usr/bin/python3 ses_import.py out/wordclock2.kicad_pcb out/wc2.ses out/wc2_routed.kicad_pcb
/usr/bin/python3 drc.py out/wc2_routed.kicad_pcb out/drc2.rpt out/wc2_filled.kicad_pcb
