# sonole v4: circuito nuovo per la lamiera attuale

Stesso quadrante in acciaio 320 x 320 mm, stessa cornice di legno. Cambiano scheda e griglia stampata.
**Nessun prototipo costruito finora.** Verifiche fatte: controllo elettrico di KiCad (0 collegamenti mancanti,
0 cortocircuiti, 0 distanze sbagliate), griglia sovrapposta al disegno di taglio, nessun urto fra griglia e componenti.

## Scheda (220 x 229 mm, 1,2 mm)
- 110 LED sulle lettere (passo 16,58 x 18,64 mm), nello stesso ordine di oggi.
- ESP32-S3-WROOM-1U-N8R2 con antenna esterna, USB-C 5 V 3 A.
- J6, J7, J8, J9: connettori JST PH a 3 poli (passo 2 mm) per i LED dei minuti con prolunga.
  Ordine: **5 V, dati, massa**. J6 basso-sinistra, J7 alto-sinistra, J8 alto-destra, J9 basso-destra (visti dal davanti).
- J10: JST PH a 3 poli per la fotoresistenza. Va fra i poli 1 (3,3 V) e 2; il 3 e' massa. La resistenza da 10k e' sulla scheda.
- J2: I2C Qwiic. J3 microfono INMP441, J4 radar LD2410C, J5 ripristino: fori vuoti, facoltativi.
- Piedini: LED 48, puntini 7 / 15 / 16 / 17, luce 1, SCL 5, SDA 6, USB 19/20, microfono 41/42/2, radar 38/39/40, BOOT 0.
- Il firmware attuale NON funziona su questa scheda: va portato all'ESP32-S3, con i 4 puntini su uscite separate.

## Stampa 3D (Bambu Lab A1, PLA, senza supporti, faccia in giu')
1. `1_griglia.stl` 230 x 230 mm, circa 100 g. 2. `2_bracci_puntini.stl`. 3. `3_tappi_e_distanziali.stl`.
Primi 0,6 mm bianchi (diffusore), poi nero.

## Montaggio
1. Un pezzetto di striscia WS2812B da 10 mm (60 LED/m) in ogni torretta, poi il tappino.
2. Bracci nell'incastro a T, da dietro. Scheda sopra, 5 viti M3 x 8 autofilettanti nella plastica.
3. Cavetti nei connettori; distanziali fra scheda e listelli; viti M4 della cornice nei dadi saldati.

## Da verificare prima di ordinare
- Sporgenza reale di dadi e saldature (sede: 11 mm di diametro, 4 mm di profondita').
- Spazio fra lamiera e listelli: dai modelli circa 14 mm, griglia e scheda ne usano 11,8.
- Uscita del cavo USB-C in basso a destra (vista dal davanti) nella cornice di oggi.

## Prezzo JLCPCB (25/12/2026, spedizione esclusa)
124,51 $: 5 schede di cui 2 montate, 1,2 mm, finitura LeadFree HASL, montaggio Standard, 16 componenti su 16 disponibili.
Verso di tutti i chip e connettori controllato nell'anteprima JLCPCB. Nessun ordine fatto.
