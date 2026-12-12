// Layout.h - frei gestaltbarer Homescreen (Designer in der Web-Oberflaeche)
//
// Ein Layout ist eine Liste von Elementen, die der Reihe nach gezeichnet werden
// (spaeter = weiter oben). Gespeichert wird als einfacher Text, eine Zeile pro Eintrag:
//   N|Name
//   G|bg                                  Hintergrundfarbe (RGB565 hex)
//   E|typ|x|y|w|h|font|size|datum|cond|flags|c1|c2|text|fx|fxs|fxc
//                                         fx = Kontrast-Effekt (0 aus, 1 Schatten, 2 Schein, 3 Hinterlegung),
//                                         fxs = Staerke 1..3, fxc = Farbe; die drei Felder sind optional
//   Pegelanzeige: text = Kanalauswahl, z. B. "i1:L i2:R o1-3" oder "o1:HT o2:TT o3:SW"
//                 (i = Eingang, o = Ausgang, 1-basiert, Bereiche mit -, ":xyz" = Beschriftung; leer = automatisch)
// Layout 0 ist das eingebaute Standardlayout, 1..4 liegen als /layoutN.txt im FFat.
#pragma once
#include <Arduino.h>
#include <FS.h>

namespace lay {

enum Type : uint8_t {
  T_TEXT = 1,      // Text mit Platzhaltern wie {time}, {title}, {vol} ...
  T_VOLUME,        // grosse Lautstaerkeanzeige (MUTE in c2)
  T_METERS,        // Pegelbalken
  T_VOLBAR,        // Lautstaerkebalken
  T_DOTS,          // Preset-Punkte
  T_RADIOICON,     // Play/Stopp-Symbol
  T_RECT,          // Rechteck (size = Eckenradius)
  T_LINE,          // Linie von (x,y) nach (x+w, y+h), size = Staerke
  T_IMAGE,         // PNG aus dem FFat (text = Dateiname)
  T_SPECTRUM,      // Spektrum (RTA) eines Kanals, text = "i1" / "o3"; c1 Balken, c2 Spitzen (F1)
  T_WIFI,          // WLAN-Symbol: w/h Groesse, c1 aktiv, c2 inaktiv; F1 Balken statt Faecher, F2 dBm, F3 Farbe nach Staerke
  T_STATE,         // Zustandsbild: text = Quelle (wifi, radio, mute, input, preset, clip, rssi, vol, lvl, cpu, temp, rbuf, lim),
                   // Tabelle in R-Zeilen (ab Wert -> Bild), font = Hysterese, size = Bilder/s bei Bildstreifen
  T_MATRIX,        // Matrix-Regen im Rahmen w x h: size = Zeichengroesse 1..3, c1 Farbe, c2 = (Tempo/5) << 8 | Dichte,
                   // text = Text, der im Regen erscheint, F1 musikgesteuert
  T_MAX
};
enum Cond : uint8_t { C_ALWAYS, C_RADIO_ON, C_RADIO_OFF, C_COUNT };
// Bedeutung der Flags je Typ
//   TEXT   : 1 Lauftext (wenn breiter als w), 2 Hintergrund in c2, 4 Farbe folgt Radiozustand
//   VOLUME : 1 "dB" anzeigen
//   METERS : 1 Beschriftung
//   VOLBAR : 1 Farbverlauf (sonst c1), 2 Markierung Nacht-Limit
//   RECT   : 1 gefuellt
enum Flag : uint8_t { F1 = 1, F2 = 2, F3 = 4 };

constexpr int MAX_EL = 32, TEXT_LEN = 48, NAME_LEN = 24, SLOTS = 4;
constexpr int MAX_ROWS = 20, ROW_FILE = 32;   // Tabellenzeilen aller Zustandsbilder eines Layouts

// Zeile der Zustands-/Schwellwerttabelle: ab Wert th gilt Bild file (frames > 1 = Bildstreifen)
struct Row { int16_t th = 0; uint8_t frames = 1; char file[ROW_FILE] = ""; };

struct El {
  uint8_t type = 0, font = 1, size = 1, datum = 0, cond = 0, flags = 0;
  int16_t x = 0, y = 0, w = 0, h = 0;
  uint16_t c1 = 0xFFFF, c2 = 0;
  uint8_t fx = 0, fxs = 1;     // Kontrast-Effekt und Staerke
  uint16_t fxc = 0;            // Effektfarbe
  uint8_t r0 = 0, rn = 0;      // Tabellenzeilen (Zustandsbild): Start und Anzahl in Layout.rows
  char text[TEXT_LEN] = "";
};
enum Fx : uint8_t { FX_NONE, FX_SHADOW, FX_GLOW, FX_BACKDROP, FX_COUNT };

struct Layout {
  char name[NAME_LEN] = "Standard";
  uint16_t bg = 0;
  uint8_t n = 0, nr = 0;
  El el[MAX_EL];
  Row rows[MAX_ROWS];
};

// ---------------- Standardlayout (entspricht der bisherigen Hauptanzeige) ----------------
inline El mk(uint8_t type, int x, int y, int w, int h, uint8_t font, uint8_t size, uint8_t datum,
             uint16_t c1, uint16_t c2 = 0, const char* text = "", uint8_t flags = 0, uint8_t cond = C_ALWAYS) {
  El e; e.type = type; e.x = x; e.y = y; e.w = w; e.h = h; e.font = font; e.size = size; e.datum = datum;
  e.c1 = c1; e.c2 = c2; e.flags = flags; e.cond = cond;
  strlcpy(e.text, text, sizeof e.text);
  return e;
}

inline void defaults(Layout& L) {
  const uint16_t ACC = 0x05FF, DIM = 0x4208, LG = 0xD69A, WHITE = 0xFFFF, RED = 0xF800, FOOT = 0x9CD3, ORANGE = 0xFDA0;
  (void)ORANGE;
  L = Layout();
  strlcpy(L.name, "Standard", sizeof L.name);
  L.bg = 0;
  int i = 0;
  // datum: 0 TL, 1 TC, 2 TR, 4 ML, 5 MC, 6 MR, 8 BL, 9 BC, 10 BR
  L.el[i++] = mk(T_TEXT,      8,   6,   0,   0,  1, 1, 0, ACC,  0, "P{pnum}  {pname}");
  L.el[i++] = mk(T_DOTS,      202, 13,  0,   0,  0, 4, 0, ACC,  LG);
  L.el[i++] = mk(T_RADIOICON, 8,   34,  0,   0,  0, 10, 0, ACC, DIM);
  L.el[i++] = mk(T_TEXT,      22,  26,  0,   0,  1, 1, 0, LG,   0, "{source}", F3);
  L.el[i++] = mk(T_TEXT,      312, 26,  0,   0,  1, 1, 2, ACC,  0, "{badges}");
  L.el[i++] = mk(T_VOLUME,    108, 78,  0,   0,  3, 1, 5, WHITE, RED, "", F1);
  L.el[i++] = mk(T_METERS,    222, 48,  90,  64, 0, 1, 0, ACC,  0, "", F1);
  L.el[i++] = mk(T_TEXT,      8,   108, 206, 0,  1, 1, 0, LG,   0, "{title}", F1, C_RADIO_ON);
  L.el[i++] = mk(T_VOLBAR,    10,  130, 300, 12, 0, 1, 0, ACC,  DIM, "", F1 | F2);
  L.el[i++] = mk(T_TEXT,      10,  166, 0,   0,  0, 1, 8, FOOT, 0, "{clock}");
  L.el[i++] = mk(T_TEXT,      310, 166, 0,   0,  0, 1, 10, FOOT, 0, "CPU {cpu}%  {mode}");
  L.n = i;
}

// ---------------- Text <-> Layout ----------------
inline void serialize(const Layout& L, String& out) {
  char line[TEXT_LEN + 96];
  out = "";
  snprintf(line, sizeof line, "N|%s\nG|%04X\n", L.name, L.bg); out += line;
  for (int i = 0; i < L.n; i++) {
    const El& e = L.el[i];
    snprintf(line, sizeof line, "E|%u|%d|%d|%d|%d|%u|%u|%u|%u|%u|%04X|%04X|%s|%u|%u|%04X\n", e.type, e.x, e.y, e.w, e.h,
             e.font, e.size, e.datum, e.cond, e.flags, e.c1, e.c2, e.text, e.fx, e.fxs, e.fxc);
    out += line;
    for (int r = 0; r < e.rn && e.r0 + r < L.nr; r++) {   // Tabelle des Zustandsbilds
      const Row& w = L.rows[e.r0 + r];
      snprintf(line, sizeof line, "R|%d|%u|%s\n", w.th, w.frames, w.file);
      out += line;
    }
  }
}

// Liest ein Layout. Ungueltige Zeilen werden uebersprungen, Werte begrenzt.
inline bool parse(const char* text, Layout& L, char* err, size_t errLen) {
  Layout t;
  t.name[0] = 0; t.n = 0;
  const char* p = text;
  while (*p) {
    const char* e = strchr(p, '\n'); if (!e) e = p + strlen(p);
    char l[TEXT_LEN + 128]; size_t len = min((size_t)(e - p), sizeof l - 1);
    memcpy(l, p, len); l[len] = 0; p = *e ? e + 1 : e;
    if (len && l[len - 1] == '\r') l[--len] = 0;
    if (len < 2 || l[1] != '|') continue;
    if (l[0] == 'N') { strlcpy(t.name, l + 2, sizeof t.name); continue; }
    if (l[0] == 'G') { t.bg = (uint16_t)strtoul(l + 2, nullptr, 16); continue; }
    if (l[0] == 'R') {   // Tabellenzeile: gehoert zum Element davor
      if (!t.n || t.nr >= MAX_ROWS) continue;
      El& owner = t.el[t.n - 1];
      if (!owner.rn) owner.r0 = t.nr;
      else if (owner.r0 + owner.rn != t.nr) continue;   // nur zusammenhaengend
      char* a = l + 2; char* b = strchr(a, '|'); if (!b) continue; *b++ = 0;
      char* c = strchr(b, '|'); if (!c) continue; *c++ = 0;
      Row& w = t.rows[t.nr++];
      w.th = constrain(atoi(a), -32000, 32000); w.frames = constrain(atoi(b), 1, 32);
      strlcpy(w.file, c, sizeof w.file);
      owner.rn++;
      continue;
    }
    if (l[0] != 'E') continue;
    if (t.n >= MAX_EL) { snprintf(err, errLen, "Maximal %d Elemente", MAX_EL); return false; }
    // 13 Felder (der Text darf leer sein), optional 3 weitere fuer den Kontrast-Effekt
    char* f[16]; int nf = 0;
    char* s = l + 2;
    f[nf++] = s;
    while (*s && nf < 16) { if (*s == '|') { *s = 0; f[nf++] = s + 1; } s++; }
    if (nf < 13) continue;   // kaputte Zeile ueberspringen
    El x;
    x.type  = (uint8_t)atoi(f[0]);
    if (x.type < 1 || x.type >= T_MAX) continue;
    x.x = constrain(atoi(f[1]), -400, 720); x.y = constrain(atoi(f[2]), -400, 570);
    x.w = constrain(atoi(f[3]), -640, 640); x.h = constrain(atoi(f[4]), -400, 400);   // negativ nur fuer Linien sinnvoll
    x.font = constrain(atoi(f[5]), 0, 15);  x.size = constrain(atoi(f[6]), 0, 60);
    x.datum = constrain(atoi(f[7]), 0, 10); x.cond = constrain(atoi(f[8]), 0, C_COUNT - 1);
    x.flags = (uint8_t)atoi(f[9]);
    x.c1 = (uint16_t)strtoul(f[10], nullptr, 16); x.c2 = (uint16_t)strtoul(f[11], nullptr, 16);
    strlcpy(x.text, f[12], sizeof x.text);
    if (nf >= 16) {
      x.fx = constrain(atoi(f[13]), 0, FX_COUNT - 1);
      x.fxs = constrain(atoi(f[14]), 1, 3);
      x.fxc = (uint16_t)strtoul(f[15], nullptr, 16);
    }
    t.el[t.n++] = x;
  }
  if (!t.name[0]) strlcpy(t.name, "Layout", sizeof t.name);
  L = t;
  return true;
}

inline String path(int slot) { return String("/layout") + slot + ".txt"; }

inline bool load(fs::FS& fs, int slot, Layout& L) {
  if (slot < 1 || slot > SLOTS) { defaults(L); return true; }
  File f = fs.open(path(slot), "r");
  if (!f) return false;
  String s = f.readString(); f.close();
  char err[48];
  return parse(s.c_str(), L, err, sizeof err);
}

inline bool save(fs::FS& fs, int slot, const Layout& L) {
  if (slot < 1 || slot > SLOTS) return false;
  String s; serialize(L, s);
  File f = fs.open(path(slot), "w");
  if (!f) return false;
  size_t n = f.print(s); f.close();
  return n == s.length();
}

}  // namespace lay
