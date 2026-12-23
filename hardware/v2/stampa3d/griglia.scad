// WordClock 2 - griglia dei pozzetti con lettere italiane.
// Si stampa a faccia in giu': primi 0,4 mm in PLA BIANCO (diffusore), poi pausa e cambio in PLA NERO.
// Coordinate in "vista frontale" (x a destra, y in alto); alla fine si specchia in x per la stampa.
$fn = 32;
PITCH = 20;         // passo lettere = passo LED sulla scheda
PLATE = 300;        // lastra frontale (con bordo che appoggia sulla cornice di legno)
SKIN = 0.4;         // strato bianco
MASK = 0.8;         // strato nero con le lettere traforate
FACE = SKIN + MASK;
DEPTH = 11;         // pozzetti: dalla lastra alla scheda (LED alti 1,6 mm)
WALL = 1.2;
FONT = "DejaVu Sans:style=Bold";
SIZE = 12.5;        // altezza indicativa lettere
ROWS = ["SONORLEBORE","ÈRLUNASDUEZ","TREOTTONOVE","DIECIUNDICI","DODICISETTE",
        "QUATTROCSEI","CINQUEAMENO","ECUNOQUARTO","VENTICINQUE","DIECIPMEZZA"];
DOTS = [[-115,105],[115,105],[-115,-105],[115,-105]];    // LED dei minuti agli angoli
HOLES = [[-90,80],[90,80],[-90,-80],[90,-80],[-10,0]];   // fori M3 della scheda
PCB_C = [0,-10];    // centro scheda 250x250 rispetto al centro lettere

function cx(c) = (c - 5) * PITCH;
function cy(r) = (4.5 - r) * PITCH;

module letters() {
  for (r = [0:9]) for (c = [0:10])
    translate([cx(c), cy(r)])
      text(ROWS[r][c], size = SIZE * 0.78, font = FONT, halign = "center", valign = "center");
  for (d = DOTS) translate(d) circle(d = 4);
}

module grid_walls() {
  difference() {
    union() {
      // pareti tra le lettere
      for (i = [0:11]) translate([-110 + i * PITCH - WALL/2, -100]) square([WALL, 200]);
      for (j = [0:10]) translate([-110, -100 + j * PITCH - WALL/2]) square([220, WALL]);
      // tubi per i LED dei minuti
      for (d = DOTS) translate(d) circle(d = 13 + 2 * WALL);
      // torrette per le viti
      for (h = HOLES) translate(h) circle(d = 6.5);
    }
    for (d = DOTS) translate(d) circle(d = 13);   // contiene LED, condensatore e via
    for (h = HOLES) translate(h) circle(d = 2.6);      // foro per vite autofilettante M3
  }
}

module model() {
  // pelle bianca (z da 0 a SKIN), poi maschera nera con lettere traforate
  translate([-PLATE/2, -PLATE/2, 0]) cube([PLATE, PLATE, SKIN]);
  translate([0, 0, SKIN]) linear_extrude(MASK)
    difference() { square(PLATE, center = true); letters(); }
  difference() {
    translate([0, 0, FACE]) linear_extrude(DEPTH) grid_walls();
    // incavo sopra le saldature degli zoccoli dell'ESP32 (parete inferiore, scheda x 80..135)
    translate([-47, -103, FACE + DEPTH - 2.5]) cube([59, 6, 3]);
  }
  // bordo di irrigidimento sul retro, appena dentro la cornice di legno (luce 270 mm)
  translate([0, 0, FACE]) linear_extrude(4) difference() {
    square(268, center = true); square(262, center = true);
  }
}

mirror([1, 0, 0]) model();   // stampata a faccia in giu': letture corrette dal davanti
