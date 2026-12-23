# WordClock 2 — hardware

Scheda unica 250 x 250 mm con 114 LED WS2812B, DS3231, traslatore di livello e zoccoli per un ESP32 DevKitC (38 pin).
Ordine dei LED e pin identici al firmware attuale (build `esp32dev`, posizione sensore "Bottom"): nessuna modifica al codice.

## Cartelle
- `jlcpcb/` — file da caricare su JLCPCB: `wordclock2_gerber.zip`, lista componenti (BOM) e posizioni (CPL).
- `kicad/wordclock2.kicad_pcb` — la scheda, apribile con KiCad 7 o successivo.
- `stampa3d/griglia.stl` — griglia con le lettere (300 x 300 mm). `griglia.scad` è il sorgente OpenSCAD.
- `sorgenti/` — script che generano la scheda (`gen_pcb.py`) e i file di produzione. `build.sh` rifà tutto.

## Ordine su JLCPCB (non ancora fatto)
1. PCB: carica `wordclock2_gerber.zip`. 2 strati, 1,6 mm, rame 1 oz, maschera verde o nera, quantità 5.
2. Montaggio (PCB Assembly): quantità 2, carica BOM e CPL. Lato con i componenti SMD: **Top**.
   I pezzi con i piedini (zoccoli ESP32, jack, portabatteria, condensatore grande, LDR, connettore microfono) sono sul retro:
   se il sito chiede il montaggio "Standard" per questo, va bene (costa circa 25 $ in più).
3. Nella revisione delle posizioni controlla la rotazione dei LED (il segno del pin 1) e del DS3231.

## Da controllare prima di ordinare
- Jack DC-005 (C381116): verificare che la disposizione dei piedini coincida con l'impronta KiCad `BarrelJack_Horizontal`.
- Portabatteria Keystone 103 (C238065): verificare quale piedino è il + (sulla scheda è il pad quadrato).
- ESP32: serve un DevKitC con la piedinatura standard (fila sinistra 3V3, EN, VP, VN, 34, 35, 32, 33, 25, 26, 27, 14, 12, GND, 13, D2, D3, CMD, 5V).
  La scheda ha fori per entrambe le larghezze comuni (25,4 e 27,94 mm tra le file).

## Stampa della griglia
- Faccia in giù sul piatto, nessun supporto. Strato 0,2 mm.
- Primi 0,4 mm (2 strati) in PLA **bianco**: fanno da diffusore. Poi pausa (cambio filamento) e il resto in PLA **nero**.
- Le viti della scheda (5 x M3, autofilettanti da 8 mm) entrano direttamente nelle torrette della griglia.

## Cornice in legno
- Listelli 25 x 40 mm: 2 pezzi da 320 mm (sopra e sotto) e 2 da 270 mm (lati), incollati a quadrato. Luce interna 270 x 270.
- Fondo: compensato 4 mm, 320 x 320, 4 viti da legno nei listelli. Foro o asola per appenderlo.
- Listello inferiore: foro da 12 mm per lo spinotto dell'alimentatore, a 75 mm a destra del centro e a 19 mm dal bordo anteriore;
  foro da 6 mm per il sensore di luce, a 27 mm a destra del centro e a 15 mm dal bordo anteriore.
  (Destra = guardando l'orologio da davanti. Conviene segnare i fori appoggiando la scheda vera.)
- Davanti: griglia (il suo bordo di 15 mm appoggia sui listelli) e sopra la lastra di acrilico fumé 320 x 320 x 3 mm,
  fissate con biadesivo forte (tipo VHB) sul bordo.

## Firmware
Nessuna modifica. Dopo il primo avvio, impostare il limite LED a 2500 mA (`wordclock/light/limit/set`).
Microfono INMP441 (facoltativo) sul connettore J5: 3V3, GND, SCK=GPIO26, WS=GPIO25, SD=GPIO35, L/R=GND.
