# WordClock 2 — hardware v3

Quattro pezzi e 11 viti: lastra di alluminio, struttura stampata in 3D, scheda già montata, fondo in compensato.
Niente saldature, niente pila, un solo cavo USB-C dietro.

## Cartelle
- `jlcpcb/`: file della scheda per JLCPCB (Gerber, lista componenti BOM, posizioni CPL).
- `lastra/`: lastra di alluminio. `lastra_alluminio.step` per i siti online, `lastra_sviluppo_piano.dxf` per un'officina
  (livello TAGLIO e livello PIEGA), `fondo_compensato.dxf` per il fondo (disegno visto da dietro).
- `stampa3d/struttura.stl`: griglia, bordi e colonnine in un pezzo solo.
- `kicad/`: la scheda (KiCad 7 o successivo) e l'esito dei controlli.
- `video/`: montaggio animato (49 secondi).
- `sorgenti/`: script che generano tutto. `immagini/`: viste del risultato.

## Scheda
- 250 x 250 mm, 2 strati, **spessore 1,2 mm**, rame 1 oz. Tutti i componenti sul davanti (un lato solo). Su JLCPCB va scelto il
  montaggio **"Standard"**: i LED e l'ESP32 non sono ammessi in quello "Economic".
- 114 LED WS2812B compatibili (XL-5050RGBC-2812B), prima le 110 lettere, nell'ordine di oggi, poi i 4 puntini
  (basso a sinistra, alto a sinistra, alto a destra, basso a destra guardando l'orologio).
- I 4 puntini stanno a 121 mm dal centro, cioè a 39 mm dai bordi della lastra. Più fuori di così i LED non ci stanno
  su una scheda larga 250 mm, e oltre quella misura JLCPCB aggiunge un supplemento.
- ESP32-S3-WROOM-1U-N8R2 saldato. È la versione con attacco per **antenna esterna**: serve un'antenna WiFi 2,4 GHz adesiva
  con connettore IPEX/U.FL (circa 0,50 $), da incollare all'interno del fondo in compensato, lontano dalla lastra.
  La lastra di metallo davanti disturberebbe un'antenna sulla scheda.
- Sensore di luce digitale LTR-303: sulla lastra non c'è nessun foro, riceve luce da una fessura nel bordo inferiore della struttura.
  Da provare: se la luce non basta, si regola la luminosità per orario o da Home Assistant.
- L'ora arriva da internet (NTP): non ci sono orologio DS3231 e pila.

| Funzione | GPIO |
|---|---|
| Dati LED (tramite SN74AHCT1G125) | 48 |
| I2C SCL / SDA (sensore di luce e J2) | 5 / 6 |
| USB D- / D+ | 19 / 20 |
| Microfono INMP441 (J3): SCK / WS / SD | 41 / 42 / 2 |
| Radar LD2410C (J4): OUT / TX / RX | 38 / 39 / 40 |
| BOOT (J5) | 0 |

Connettori facoltativi: J2 è un attacco Qwiic/STEMMA QT a 3,3 V per sensori I2C. J3 (microfono) e J4 (radar) sono fori
da 2,54 mm con i nomi scritti sul retro. J5 serve solo per il ripristino: BOOT a GND mentre si tocca EN con GND.
Prima di collegare un modulo, confrontare i nomi dei piedini con quelli scritti sulla scheda.

## Alimentazione
Cavo USB-C dal caricatore 5 V 3 A, infilato nella presa della scheda attraverso l'apertura nel fondo.
La stessa presa serve per programmare la scheda dal PC. Limite LED consigliato: 2500 mA.
Non collegare la scheda a una porta USB del PC con i LED al massimo: il PC non dà abbastanza corrente.

## Prezzi letti il 23/12/2026 (nessun ordine fatto)
- Scheda, JLCPCB, spedizione esclusa: 151,15 $ con 2 schede montate e 3 nude. Impostazioni: 1,2 mm, HASL, montaggio Standard,
  "Different Design" 2 (scheda e mini schede). Di questi, 29,81 $ sono il supplemento per le mini schede.
- Lastra, JLCCNC: alluminio 5052 con verniciatura a polvere; il prezzo lo fanno a mano in 2-4 ore dopo l'invio della richiesta.

## Lastra
- Alluminio 1 mm, 320 x 320 mm, una piega a 90° in alto verso il retro (bordo da 16 mm, largo 298 mm), raggio interno 1 mm.
  Ai lati della piega due taglietti da 1 x 3 mm.
- Lettere: font D-DIN-PRO Bold (licenza libera OFL, in `sorgenti/mech/font`), stile DIN come i QLOCKTWO.
- Verniciatura a polvere o anodizzazione, nero opaco. Le parti interne di A, B, D, O, P, Q, R sono tenute da ponticelli.
- Due fori da 3,4 mm sulla piega. Due quadratini di velcro sottile in basso la tengono ferma.

## Stampa della struttura
- 300 x 309 x 21 mm, faccia in giù, nessun supporto, strato 0,2 mm. Circa 220 g.
- Primi 0,6 mm (3 strati) in PLA **bianco** (diffusore), poi pausa e tutto il resto in PLA **nero**.

## Montaggio
1. Appoggia la scheda dietro la struttura, con i LED verso i pozzetti: 5 viti autofilettanti per plastica M3 x 8.
2. Aggancia il cavetto dell'antenna all'ESP32 e incolla l'antenna sul lato interno del fondo.
3. Metti il fondo dentro i bordi: 4 viti M3 x 10.
4. Aggancia la lastra dall'alto: 2 viti nere M3 x 8 sulla piega, velcro in basso.
5. Infila il cavo USB-C dietro e appendi con le due asole.

## Firmware
Quello attuale NON funziona su questa scheda: va adattato all'ESP32-S3 (pin, LED, ora da internet, sensore di luce).

## Non ancora provato
Nessun prototipo è stato costruito. Prima di ordinare in quantità conviene montarne uno.
Orientamento di LED, chip e connettori controllato nell'anteprima JLCPCB il 23/12/2026 (correzioni in `sorgenti/fab.py`).
