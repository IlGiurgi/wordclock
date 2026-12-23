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
PIL = [[-143,151.5],[143,151.5],[-143,-143],[143,-143]];   // colonnine per il fondo
MIC = -78;                     // forellini per il microfono nel bordo sotto
module sagoma(o = 0) translate([-L + o, -L + o]) square([2*L - 2*o, L + TOP - 2*o]);
module pareti() difference() {
  union() {
    for (i = [0:11]) translate([-110 + i * PITCH - WALL/2, -100]) square([WALL, 200]);
    for (j = [0:10]) translate([-110, -100 + j * PITCH - WALL/2]) square([220, WALL]);
    for (d = DOTS) translate(d) circle(d = 13 + 2 * WALL);
    for (h = HOLES) translate(h) circle(d = 6.5);
  }
  for (d = DOTS) translate(d) circle(d = 13);
  for (h = HOLES) translate(h) circle(d = 2.6);
}
module model() {
  linear_extrude(SKIN) sagoma(0.8);            // il bianco resta rientrato: di lato si vede solo nero
  translate([0, 0, SKIN]) linear_extrude(DEPTH) pareti();
  translate([0, 0, SKIN]) linear_extrude(TOT - SKIN) difference() { sagoma(); sagoma(BORDO); }
  translate([LUX[0], LUX[1], SKIN]) linear_extrude(DEPTH - 1.4) difference() { circle(d = 7.4); circle(d = 5); }
  for (p = PIL) translate([p[0], p[1], 0]) difference() {
    linear_extrude(TOT - FONDO) union() {
      circle(d = 9);
      translate([p[0] > 0 ? 0 : -6, -4.5]) square([6, 9]);
    }
    translate([0, 0, TOT - FONDO - 11]) cylinder(d = 2.6, h = 13);
  }
  for (x = VITI) difference() {      // blocchetti per le viti della piega
    translate([x - 7, TOP - 13, 0]) cube([14, 13, 14]);
    translate([x, TOP + 1, VZ]) rotate([90, 0, 0]) cylinder(d = 2.6, h = 13);
  }
}
difference() {
  mirror([1, 0, 0]) model();
  mirror([1, 0, 0]) for (k = [-6:4:6]) translate([MIC + k, -L + 5, 17]) rotate([90, 0, 0]) cylinder(d = 1.5, h = 10);
  mirror([1, 0, 0]) for (x = VITI) translate([x, TOP + 1, VZ]) rotate([90, 0, 0]) cylinder(d = 2.6, h = 13);
}
