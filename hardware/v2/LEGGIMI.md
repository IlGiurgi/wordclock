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
   I pezzi con i piedini (zoccoli ESP32, morsetto di alimentazione, connettori sensori, portabatteria, condensatore grande, LDR, connettore microfono) sono sul retro:
   se il sito chiede il montaggio "Standard" per questo, va bene (costa circa 25 $ in più).
3. Nella revisione delle posizioni controlla la rotazione dei LED (il segno del pin 1) e del DS3231.

## Alimentazione
Caricatore USB-C da 5 V 3 A (va bene quello attuale da 25 W). Sul fondo in compensato va una **presa USB-C da pannello a 2 fili**
(solo alimentazione), i cui fili rosso (+5 V) e nero (GND) si avvitano nel morsetto J1 della scheda (+ = pin 1, quadrato).
La presa DEVE avere le resistenze da 5,1 kΩ sui pin CC (di solito scritto "5.1K" o "PD/fast charge"): senza, molti caricatori USB-C
non danno corrente. Usa un cavo con spina USB-C a 90° così l'orologio resta aderente al muro.
Consumo massimo: 2,5 A di LED (limite firmware) + circa 0,3 A di ESP32 = sotto i 3 A del caricatore. Fusibile PTC da 4 A sulla scheda.

## Connettori per sensori (sul retro)
- J5 microfono INMP441: 3V3, GND, SCK=GPIO26, WS=GPIO25, SD=GPIO35 (L/R del modulo a GND).
- J6 sensori I2C (temperatura/umidità tipo SHT40 o BME280, luce BH1750, ecc.): 3V3, GND, SDA=GPIO21, SCL=GPIO22. Stesso bus del DS3231.
- J7 sensore di presenza: 5V, GND, uscita=GPIO27. Va bene un radar LD2410 (vede anche attraverso il legno, nessun foro)
  o un PIR HC-SR501 (serve un foro da 23 mm per la lente). Entrambi danno un'uscita a 3,3 V.
Questi sensori sono solo predisposti: il firmware attuale non li legge ancora.

## Controllato prima di ordinare (23/12)
- Piedinatura ESP32 DevKitC: confrontata con la documentazione Espressif, coincide (fila sinistra 3V3, EN, VP, VN, 34, 35, 32, 33, 25, 26, 27, 14, 12, GND, 13, D2, D3, CMD, 5V).
  La scheda ha fori per entrambe le larghezze comuni (25,4 e 27,94 mm tra le file).
- Il jack DC è stato tolto: al suo posto il morsetto a vite per la presa USB-C sul fondo.
- Ancora da verificare: portabatteria Keystone 103 (C238065), quale piedino è il + (sulla scheda è il pad quadrato).
  Se non si trova il datasheet, si controlla il segno + stampato sul portabatteria quando arriva.

## Stampa della griglia
- Faccia in giù sul piatto, nessun supporto. Strato 0,2 mm.
- Primi 0,4 mm (2 strati) in PLA **bianco**: fanno da diffusore. Poi pausa (cambio filamento) e il resto in PLA **nero**.
- Le viti della scheda (5 x M3, autofilettanti da 8 mm) entrano direttamente nelle torrette della griglia.

## Cornice in legno
- Listelli 25 x 40 mm: 2 pezzi da 320 mm (sopra e sotto) e 2 da 270 mm (lati), incollati a quadrato. Luce interna 270 x 270.
- Fondo: compensato 4 mm, 320 x 320, 4 viti da legno nei listelli. Foro o asola per appenderlo.
- Fondo: foro per la presa USB-C da pannello (misura indicata dal venditore, di solito 12-16 mm), in basso al centro.
- Listello inferiore: foro da 6 mm per il sensore di luce, a 27 mm a destra del centro e a 15 mm dal bordo anteriore;
  foro da 4 mm per il microfono (il modulo INMP441 si incolla dietro il foro, collegato a J5 con fili).
  Se usi un PIR, foro da 23 mm dove preferisci; il radar LD2410 non ne ha bisogno.
  (Destra = guardando l'orologio da davanti. Conviene segnare i fori appoggiando la scheda vera.)
- Davanti: griglia (il suo bordo di 15 mm appoggia sui listelli) e sopra la lastra di acrilico fumé 320 x 320 x 3 mm,
  fissate con biadesivo forte (tipo VHB) sul bordo.

## Firmware
Nessuna modifica. Dopo il primo avvio, impostare il limite LED a 2500 mA (`wordclock/light/limit/set`).
Microfono e sensori su J5, J6, J7: vedi sopra. Serviranno modifiche al firmware per usarli.
