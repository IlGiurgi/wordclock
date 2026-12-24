// sonole v4 - griglia per la lamiera attuale (acciaio 320x320, 4 dadi M4 saldati a +-100 mm).
// Misure viste dal davanti, origine al centro della lamiera. Si stampa a faccia in giu', senza supporti:
// primi 0,6 mm in PLA bianco (diffusore), poi PLA nero. I 4 bracci dei minuti sono pezzi separati.
$fn = 48;
PX = 16.58; PY = 18.64;        // passo delle lettere
SKIN = 0.6;                    // diffusore bianco
DEPTH = 10;                    // dal diffusore alla scheda
WALL = 1.2;
DADI = 100;                    // dadi M4 (o perni diametro 5)
DADO_D = 11; DADO_H = 4;       // sede del dado M4 standard (8,1 mm fra gli spigoli, alto 3,2) con la saldatura
PASSANTE = 5.6;
PUNTINI = 130;                 // fori dei minuti
LED = [10.6, 17.4];            // pezzetto di striscia LED da 10 mm, 60 LED al metro
LED_Z = 6.4;                   // piano d'appoggio del LED del minuto
CAMERA = 8;
TOWER = LED_Z + 3.2;           // altezza della torretta
VITI = [[0,0],[9,0],[0,8],[9,8],[4,4]];     // viti M3 che tengono la scheda
function vx(k) = (k + .5 - 5) * PX;
function vy(k) = (4.5 - k - .5) * PY;
Z = SKIN + DEPTH;
module angoli(d) for (x = [-d, d], y = [-d, d]) translate([x, y]) children();
// incastro a T del braccio: si infila da dietro nella sede e la scheda, avvitata sopra, lo tiene fermo
INC = 151;                     // distanza dal centro, lungo la diagonale (100 mm x radice di 2 = 141,4)
GIOCO = 0.2;
module diag(x, y) rotate(atan2(y, x)) children();
module tenone(g = 0) { translate([INC - 1.5 - g, -5 - g]) square([3 + 2*g, 10 + 2*g]); translate([INC, -2.5 - g]) square([12, 5 + 2*g]); }
module braccio(x, y) hull() { diag(x, y) translate([INC + 9, 0]) circle(d = 5); translate([x * 124, y * 124]) circle(d = 5); }
module griglia() difference() {
  union() {
    linear_extrude(SKIN) square([11 * PX + WALL, 10 * PY + WALL], center = true);
    linear_extrude(Z) {
      for (i = [0:11]) translate([(i - 5.5) * PX - WALL/2, -5 * PY - WALL/2]) square([WALL, 10 * PY + WALL]);
      for (j = [0:10]) translate([-5.5 * PX - WALL/2, (j - 5) * PY - WALL/2]) square([11 * PX + WALL, WALL]);
      for (v = VITI) translate([vx(v[0]), vy(v[1])]) circle(d = 6.5);
      for (x = [-1, 1], y = [-1, 1]) hull() {      // sede del dado, legata all'angolo della griglia
        translate([x * DADI, y * DADI]) circle(d = DADO_D + 2.4);
        translate([x * 5.5 * PX, y * (5 * PY - 5)]) square(WALL, center = true);
        translate([x * (5.5 * PX - 4), y * 5 * PY]) square(WALL, center = true);
      }
    }
    linear_extrude(Z) translate([-88, 4 * PY - WALL/2]) square([8.5, 2.8]);
    linear_extrude(Z) for (x = [-1, 1], y = [-1, 1]) diag(x, y) translate([DADI * sqrt(2), -7.5]) square([INC + 4 - DADI * sqrt(2), 15]);
  }
  // parete in basso ribassata: posto per l'ESP32 e i componenti che le passano vicino
  for (q = [[-81, -76], [-38, -16], [19, 26]]) translate([q[0], -5 * PY - 2, Z - 3.8]) cube([q[1] - q[0], 3, 10]);
  // l'accento della E' (prima colonna, seconda riga) sale oltre la sua cella: la parete gli gira attorno
  translate([-87, 4 * PY - 2, SKIN]) cube([6.5, 3.2, 20]);
  for (v = VITI) translate([vx(v[0]), vy(v[1]), SKIN + 1]) cylinder(d = 2.6, h = 20);
  angoli(DADI) { translate([0, 0, -1]) cylinder(d = PASSANTE, h = 30); translate([0, 0, -1]) cylinder(d = DADO_D, h = DADO_H + 1);
                 translate([0, 0, DADO_H - .01]) cylinder(d1 = DADO_D, d2 = PASSANTE, h = 2.7); }   // cono: niente supporti
  translate([0, 0, -1]) linear_extrude(30) for (x = [-1, 1], y = [-1, 1]) diag(x, y) tenone(GIOCO);
}
module puntino(x, y) difference() {      // braccio con la torretta del LED di un minuto
  union() {
    linear_extrude(Z - .2) diag(x, y) tenone();
    linear_extrude(TOWER) { braccio(x, y); translate([x * PUNTINI, y * PUNTINI]) square([LED[0] + 2 * WALL, LED[1] + 2 * WALL], center = true); }
  }
  translate([x * PUNTINI, y * PUNTINI, 0]) {
    translate([-CAMERA/2, -CAMERA/2, SKIN]) cube([CAMERA, CAMERA, 20]);
    translate([-LED[0]/2, -LED[1]/2, LED_Z]) cube([LED[0], LED[1], 20]);
    translate([-3, -LED[1]/2 - 5, LED_Z]) cube([6, LED[1] + 10, 20]);       // uscita dei 3 fili, sopra o sotto
  }
}
module tappo() {     // chiude il LED del minuto: entra a pressione
  linear_extrude(1.6) square([LED[0] - .2, LED[1] - .2], center = true);
}
module distanziale() linear_extrude(2.2) difference() { circle(d = 12); circle(d = PASSANTE); }   // fra scheda e listelli della cornice
module accessori() { for (i = [0:3]) { translate([i * 16, 0]) tappo(); translate([i * 16, 20]) distanziale(); } }
module scheda() {    // solo per le immagini
  color([.1,.35,.2]) translate([0, 0, Z]) linear_extrude(1.2) difference() {
    polygon([[-110,110],[110,110],[110,-119],[87,-119],[87,-104.5],[42.2,-104.5],[42.2,-119],[-110,-119]]);
    angoli(DADI) circle(d = 6); for (v = VITI) translate([vx(v[0]), vy(v[1])]) circle(d = 3.2);
  }
}
module puntini() for (x = [-1, 1], y = [-1, 1]) puntino(x, y);
VISTA = "griglia";
if (VISTA == "griglia") mirror([1, 0, 0]) griglia();                 // 230 x 230 mm: sta sulla Bambu Lab A1
if (VISTA == "puntini") mirror([1, 0, 0]) for (x = [-1, 1], y = [-1, 1]) translate([-x * 94, -y * 94, 0]) puntino(x, y);
if (VISTA == "accessori") accessori();
if (VISTA == "montata") mirror([1, 0, 0]) { griglia(); puntini(); }
if (VISTA == "urto") intersection() { griglia(); puntini(); }        // deve restare vuoto
