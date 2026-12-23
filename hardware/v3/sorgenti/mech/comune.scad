// WordClock 2 v3 - misure condivise. Vista frontale: x a destra, y in alto.
$fn = 40;
PITCH = 20;
OUT = 320;          // lato della lastra di alluminio
T = 1;              // spessore alluminio
// Lettere: D-DIN-PRO Bold (licenza libera OFL, file in font/), della famiglia DIN come i QLOCKTWO.
// Coordinate del font: 1000 unita' per em, maiuscole alte 690.
FONT = "D\\-DIN\\-PRO:style=Bold";
CAP = 12.5;         // altezza delle maiuscole in mm
K = CAP / 690;      // mm per unita' del font
BR = 1.2;           // ponticelli che tengono i vuoti interni delle lettere
ROWS = ["SONORLEBORE","ÈRLUNASDUEZ","TREOTTONOVE","DIECIUNDICI","DODICISETTE",
        "QUATTROCSEI","CINQUEAMENO","ECUNOQUARTO","VENTICINQUE","DIECIPMEZZA"];
DOTS = [[-121,121],[121,121],[-121,-121],[121,-121]];   // puntini dei minuti: 39 mm dai bordi, a meta' fra le lettere e gli angoli
LUX = [0,-119];                                         // sensore di luce sulla scheda
HOLES = [[-90,80],[90,80],[-90,-80],[90,-80],[-10,0]];  // fori M3 della scheda
function cx(c) = (c - 5) * PITCH;
function cy(r) = (4.5 - r) * PITCH;
function AV(c) = c == "A" ? 303 : c == "B" ? 299 : c == "D" ? 300 : c == "O" ? 300 : c == "P" ? 283.5 : c == "Q" ? 300 : c == "R" ? 300 : 0;   // meta' avanzamento
// ponticello: [centro x del vuoto, da y, a y]
function ponte(ch) = ch == "A" ? [303, -50, 330] : ch == "B" ? [301, -50, 750] : ch == "D" ? [304, -50, 750]
  : ch == "O" ? [300, -50, 750] : ch == "Q" ? [300, -50, 750] : ch == "P" ? [301, 470, 750] : ch == "R" ? [300, 480, 750] : undef;
module lettera(ch) {
  e = ch == "È";
  c = e ? "E" : ch;
  translate([0, -CAP / 2]) difference() {
    union() {
      text(c, size = K * 1000 * 0.72, font = FONT, halign = "center");
      if (e) scale(K) translate([-300, 0]) polygon([[195,832],[325,832],[395,745],[290,745]]);
    }
    b = ponte(c);
    // il testo e' centrato sull'avanzamento: AV riporta il ponticello al centro del vuoto
    if (b) translate([K * (b[0] - AV(c)) - BR / 2, K * b[1]]) square([BR, K * (b[2] - b[1])]);
  }
}
module tagli() {
  for (r = [0:9]) for (c = [0:10]) translate([cx(c), cy(r)]) lettera(ROWS[r][c]);
  for (d = DOTS) translate(d) circle(d = 3.5);
}
