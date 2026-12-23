// Struttura: griglia, bordi e colonnine in un pezzo solo (300 x 308,7 mm).
// Si stampa a faccia in giu', senza supporti. Primi 0,6 mm in PLA BIANCO (diffusore), poi pausa e PLA NERO.
include <comune.scad>
SKIN = 0.6;
DEPTH = 11;                    // dal diffusore alla scheda
TOT = 21;                      // profondita' della struttura
FONDO = 3;                     // il compensato entra a filo dentro i bordi, cosi' di lato non si vede
WALL = 1.2;
BORDO = 1.8;
L = 150;                       // mezzo lato: la lastra sporge di 10 mm a destra, a sinistra e sotto
TOP = 158.7;                   // sopra arriva sotto la piega della lastra (interno a 159)
VITI = [-100, 100];            // viti attraverso la piega, a VZ mm dal retro della lastra
VZ = 8;
PIL = [[-130,120],[130,120],[-130,-100],[130,-100]];   // colonnine per il fondo, passano nei fori della scheda
MIC = -78;                     // forellini per il microfono nel bordo sotto
module sagoma(o = 0) translate([-L + o, -L + o]) square([2*L - 2*o, L + TOP - 2*o]);
module pareti() difference() {
  union() {
    for (i = [0:11]) translate([-110 + i * PITCH - WALL/2, -100]) square([WALL, 200]);
    for (j = [0:10]) translate([-110, -100 + j * PITCH - WALL/2]) square([220, WALL]);
    for (h = HOLES) translate(h) circle(d = 6.5);
  }
  for (h = HOLES) translate(h) circle(d = 2.6);
}
// Sede di una mini scheda LED (15 x 12,5 x 1,2 mm): origine al centro del LED, presina verso +x, condensatore verso +y.
// Il pozzetto porta la luce al foro, il bordino tiene ferma la mini scheda; in alto e' aperto per il residuo della linguetta.
module rett(x0, y0, x1, y1) translate([x0, y0]) square([x1 - x0, y1 - y0]);
module sede() {
  linear_extrude(SKIN + DEPTH) difference() { rett(-4.6, -4.8, 4.6, 6.5); rett(-3.4, -3.6, 3.6, 5.3); }
  linear_extrude(SKIN + DEPTH + 2) {
    rett(-5.7, -7.15, -4.5, 8.35);
    rett(-5.7, -7.15, 3, -5.95);
    rett(-5.7, 7.15, 0.6, 8.35);
  }
  linear_extrude(SKIN + DEPTH) rett(-5.7, -7.15, 3, 8.35 - 1.2);
}
module sede_cava() difference() { sede(); translate([0, 0, SKIN]) linear_extrude(DEPTH + 9) rett(-3.4, -3.6, 3.6, 5.3); }
module model() {
  linear_extrude(SKIN) sagoma(0.8);            // il bianco resta rientrato: di lato si vede solo nero
  translate([0, 0, SKIN]) linear_extrude(DEPTH) pareti();
  translate([0, 0, SKIN]) linear_extrude(TOT - SKIN) difference() { sagoma(); sagoma(BORDO); }
  // puntini dei minuti
  intersection() {
    linear_extrude(TOT) sagoma(0.5);
    for (d = DOTS) translate(d) rotate(d[0] < 0 ? 0 : 180) sede_cava();
  }
  // sensore di luce: camera chiusa ai lati, illuminata dalla fessura nel bordo sotto; il sensore guarda il fondo bianco
  translate([LUX[0], 0, SKIN]) linear_extrude(DEPTH - 1.4) difference() {
    translate([-5.7, -L]) square([11.4, L + LUX[1] + 3.7]);
    translate([-4.5, -L - 1]) square([9, L + LUX[1] + 3.5]);
  }
  for (p = PIL) translate([p[0], p[1], 0]) difference() {
    linear_extrude(TOT - FONDO) circle(d = 7.2);
    translate([0, 0, TOT - FONDO - 11]) cylinder(d = 2.6, h = 13);
  }
  for (x = VITI) difference() {      // blocchetti per le viti della piega
    translate([x - 7, TOP - 12, 0]) cube([14, 12, 14]);
    translate([x, TOP + 1, VZ]) rotate([90, 0, 0]) cylinder(d = 2.6, h = 13);
  }
}
difference() {
  mirror([1, 0, 0]) model();
  translate([LUX[0] - 4.5, -L - 1, 2]) cube([9, 4, 8]);        // fessura per la luce
  mirror([1, 0, 0]) for (k = [-6:4:6]) translate([MIC + k, -L + 5, 17]) rotate([90, 0, 0]) cylinder(d = 1.5, h = 10);
  mirror([1, 0, 0]) for (x = VITI) translate([x, TOP + 1, VZ]) rotate([90, 0, 0]) cylinder(d = 2.6, h = 13);
}
