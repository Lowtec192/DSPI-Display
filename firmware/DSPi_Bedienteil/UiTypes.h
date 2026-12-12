// UiTypes.h - Typen fuer das Bedienteil.
// Eigene Datei, weil die Arduino-IDE automatisch Funktionsprototypen an den Anfang
// der .ino setzt; Typen, die darin vorkommen, muessen vorher bekannt sein.
#pragma once
#include <Arduino.h>

enum Screen { SCR_MAIN, SCR_MENU, SCR_EQ };

// Ein EQ-Band der DSPi (Typ 0 = aus, 1..10 parametrisch, 32..63 Frequenzweiche)
struct EqBand { uint8_t b = 0, t = 0; uint16_t qp = 0; float f = 1000, q = 0.707f, g = 0; bool byp = false; };

// Bearbeitungsfeld am EQ-Bildschirm
enum EqField : uint8_t { F_BAND, F_TYPE, F_FREQ, F_Q, F_GAIN, F_ON };

struct Meter { uint8_t ch; char label[3]; float lvl, hold; uint32_t holdT; };
struct FxDef { const char* key; uint16_t cmd; uint8_t f32; uint16_t wv; float mn, mx; };   // Effekt-Parameter
constexpr int RTA_BANDS = 37;
struct RtaCh { uint8_t avg[RTA_BANDS], pk[RTA_BANDS]; uint8_t valid; uint32_t at; };       // Spektrum eines Kanals
struct MSel { uint8_t ch; bool out; char label[4]; };   // ein Balken einer Pegelanzeige
// Ringpuffer fuer den Verlauf der Systemwerte (Daten im PSRAM)
constexpr int HIST_NV = 12;
struct HistAcc { int32_t sum[HIST_NV]; int16_t mn[HIST_NV]; uint8_t cnt[HIST_NV]; };
struct HistRing { int16_t* d = nullptr; int cap = 0, n = 0, head = 0; uint16_t step = 60; uint32_t lastPush = 0; };

enum BtnEv { EV_NONE, EV_SHORT, EV_LONG };
struct Button {
  int pin;
  bool raw = true, down = false, longFired = false;
  uint32_t tChange = 0, tDown = 0;
  BtnEv poll() {
    uint32_t now = millis();
    bool v = digitalRead(pin);
    if (v != raw && now - tChange > 30) {
      tChange = now; raw = v;
      if (!v) { down = true; longFired = false; tDown = now; }
      else { bool was = down; down = false; if (was && !longFired) return EV_SHORT; }
    }
    if (down && !longFired && now - tDown > 600) { longFired = true; return EV_LONG; }
    return EV_NONE;
  }
};

enum Kind : uint8_t { K_TOGGLE, K_FLOAT, K_ENUM, K_SUB, K_BACK, K_INFO, K_ACTION };
enum Page : uint8_t { P_MAIN, P_SOUND, P_OUTPUTS, P_OUTPUT, P_TEST, P_SETTINGS, P_STATUS, P_EQCH, P_RADIO, P_COUNT };

struct Item;
typedef void (*ItemFn)(Item&);
typedef void (*FmtFn)(const Item&, char*, size_t);

struct Item {
  char name[24];
  Kind kind;
  uint16_t getReq, setReq;  // DSPi-Befehle (page << 8 | cmd, 0 = keiner)
  uint16_t wVal;            // z. B. Ausgangsnummer
  float mn, mx, step;
  const char* unit;
  float val;
  bool ok;                  // Wert gueltig gelesen
  bool live;                // beim Drehen sofort senden (sonst erst beim Bestaetigen)
  bool alwaysApply;         // beim Bestaetigen auch ohne Aenderung ausfuehren
  ItemFn apply;             // lokale Aktion statt DSPi-SET
  FmtFn fmt;                // eigene Wertanzeige
  const char* const* labels;  // Texte fuer K_ENUM
  Page target;              // Ziel fuer K_SUB
  bool f32;                 // Schalter wird als float32 uebertragen (z. B. Roehre, Upmixer)
};

// ---- JSON-Helfer fuer die Web-API (hier statt in der .ino, siehe Kopfkommentar) ----
#include <stdio.h>
inline size_t jsonEscape(char* out, size_t cap, const char* in) {
  size_t n = 0;
  for (; *in && n + 7 < cap; in++) {
    unsigned char c = *in;
    if (c == '"' || c == '\\') { out[n++] = '\\'; out[n++] = c; }
    else if (c < 0x20) n += snprintf(out + n, cap - n, "\\u%04x", c);
    else out[n++] = c;
  }
  out[n] = 0;
  return n;
}

// Kleiner JSON-Baukasten fuer die Web-API
struct Json {
  char* buf; size_t cap, n = 0;
  Json(char* b, size_t c) : buf(b), cap(c) { buf[0] = 0; }
  void add(const char* s) { if (n < cap) n += snprintf(buf + n, cap - n, "%s", s); }  // reiner Text
  template <typename... A> void add(const char* fmt, A... a) {
    if (n < cap) n += snprintf(buf + n, cap - n, fmt, a...);
  }
  void str(const char* key, const char* val, bool comma = true) {
    char esc[160]; jsonEscape(esc, sizeof esc, val);
    add("\"%s\":\"%s\"%s", key, esc, comma ? "," : "");
  }
  void boolean(const char* key, bool v, bool comma = true) { add("\"%s\":%s%s", key, v ? "true" : "false", comma ? "," : ""); }
};



// ---- Matrix-Regen (MatrixRegen.ino, Protokoll docs/matrix-sync.md) ----
#include "MatrixRain.h"
struct MxCfg {               // im Flash gespeichert
  bool sync = true;          // mit anderen Geraeten (UDP)
  bool bcast = false;        // Broadcast statt Multicast
  char net[17] = "";         // Netzname, leer = keiner
  char grp[17] = "";         // eigene Gruppe, leer = nur "*"
  uint16_t dur = 60;         // s, 0 = endlos
  uint16_t spd = 100;        // %
  uint8_t dens = 40;         // %
  uint32_t col = 0x00FF41;   // RGB
  char txt[33] = "";
  uint8_t saver = 0;         // Bildschirmschoner: 0 aus, 1 nur hier, 2 fuer alle
  uint8_t saverIdx = 2;      // Index in MX_SAVER_MIN
  bool beat = true;          // musikgesteuert (und Takt an andere senden)
  uint8_t scale = 2;         // Zeichengroesse 1..3
};
struct MxSession {
  bool on = false, shared = false, mine = false, saver = false;
  bool fading = false, wasStandby = false;
  char id[9] = "", src[24] = "", txt[33] = "";
  mx::Params p;
  uint32_t t0ms = 0;         // millis() zur Startzeit t0
  uint32_t fadeT0 = 0, fadeMs = 0;
  uint32_t colRgb = 0x00FF41;
  uint16_t col565 = 0x07E8;
  uint64_t reveal = 0;       // Spalten, in denen der Text schon aufgedeckt ist
};
struct MxPeer { char src[24]; char kind[16]; char grp[17]; char ver[12]; uint32_t ip; uint32_t seen; };
