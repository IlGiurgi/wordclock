// WordClock 2 v3 - misure condivise. Vista frontale: x a destra, y in alto, z=0 sul davanti della griglia.
$fn = 40;
PITCH = 20;
OUT = 320;          // lato della lastra di alluminio
T = 1;              // spessore alluminio
FONT = "DejaVu Sans:style=Bold";
SIZE = 12.5;       // lettere alte e tratto largo: si leggono anche di lato
BR = 1.2;           // ponticelli che tengono i vuoti interni delle lettere (A, B, D, O, P, Q, R)
ROWS = ["SONORLEBORE","ÈRLUNASDUEZ","TREOTTONOVE","DIECIUNDICI","DODICISETTE",
        "QUATTROCSEI","CINQUEAMENO","ECUNOQUARTO","VENTICINQUE","DIECIPMEZZA"];
DOTS = [[-115,105],[115,105],[-115,-105],[115,-105]];   // LED dei minuti agli angoli
LUX = [0,-119];                                         // sensore di luce
HOLES = [[-90,80],[90,80],[-90,-80],[90,-80],[-10,0]];  // fori M3 della scheda
function cx(c) = (c - 5) * PITCH;
function cy(r) = (4.5 - r) * PITCH;
module ponte(ch) {
  // barretta verticale: intera per B D O Q, verso l'alto per P R, verso il basso per A
  if (ch == "B" || ch == "D" || ch == "O" || ch == "Q") square([BR, 20], center = true);
  if (ch == "P" || ch == "R") translate([-BR/2, 2]) square([BR, 10]);
  if (ch == "A") translate([-BR/2, -10]) square([BR, 10]);
}
module lettera(ch) {
  difference() {
    text(ch, size = SIZE, font = FONT, halign = "center", valign = "center");
    translate([ch == "D" || ch == "B" ? 0.6 : ch == "P" || ch == "R" ? 0.25 : 0, 0]) ponte(ch);
  }
}
module tagli() {
  for (r = [0:9]) for (c = [0:10]) translate([cx(c), cy(r)]) lettera(ROWS[r][c]);
  for (d = DOTS) translate(d) circle(d = 4);
  translate(LUX) circle(d = 4);
}
