// DSPi_Bedienteil.ino - Bedienteil fuer die DSPi-Soundkarte mit LilyGO T-Display S3
//
// Hauptanzeige
//   Encoder drehen      : Lautstaerke (1 dB pro Raste, schnell drehen = 3 dB)
//   Encoder kurz        : Mute an/aus (sanft ein-/ausgeblendet)
//   Encoder lang (0,6 s): Menue oeffnen
//   Taste GPIO14 / GPIO0: naechstes / vorheriges belegtes Preset
//   Taste GPIO14 lang   : Radio naechster Sender (startet das Radio, falls aus)
//   Taste GPIO0 lang    : Radio an/aus
//   Im Standby weckt die erste Bedienung nur das Display.
// Menue
//   Encoder drehen      : Eintrag waehlen bzw. Wert aendern
//   Encoder kurz        : Schalter umschalten / Untermenue oeffnen / Wert bearbeiten / OK
//   Encoder lang, GPIO0 : zurueck bzw. Bearbeitung abbrechen
//   Nach 15 s ohne Bedienung zurueck zur Hauptanzeige (nicht solange der Testton laeuft)
//
// Netzwerk (nur wenn in config.h ein WLAN eingetragen ist)
//   Web-Oberflaeche : http://<DEVICE_NAME>.local  bzw. IP-Adresse (Menue > Status)
//   MQTT            : <MQTT_BASE>/volume, /mute, /preset ...; Befehle an <MQTT_BASE>/set/...
//   OTA-Update      : Arduino-IDE > Werkzeuge > Port > Netzwerk-Port <DEVICE_NAME>
//
// Board: "ESP32S3 Dev Module", USB CDC On Boot: Enabled, Flash 16MB, PSRAM: OPI PSRAM
// Partitionsschema: "16M Flash (3MB APP/9.9MB FATFS)" (mit Radio passt der Sketch nicht mehr in 1,2 MB)
// Bibliotheken: LovyanGFX, PubSubClient (beide im Bibliotheksverwalter),
//               arduino-audio-tools und arduino-libhelix (pschatzmann, als ZIP von GitHub)
//
// Webradio: S/PDIF-Ausgang an GPIO21 -> DSPi S/PDIF-Eingang (bei dir GP13).
//   Senderliste in der Web-Oberflaeche unter "Radio". Beim Start schaltet das Bedienteil
//   den DSPi-Eingang auf S/PDIF und beim Stoppen wieder zurueck (abschaltbar).

#include <esp_partition.h>
#include <FFat.h>             // vor LovyanGFX: Bilder fuer den Homescreen-Designer
#include "config.h"
#include "LGFX_TDisplayS3.h"
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <time.h>
#include "DSPiLink.h"
#include "UiTypes.h"
#include "WebPage.h"
#include "Radio.h"
#include "Layout.h"
#include "OnlineUpdate.h"

// ---------------- Pins und Konstanten -------------------------------------
constexpr int PIN_UART_TX = 17;   // -> DSPi RX (RP2350 GP5)
constexpr int PIN_UART_RX = 18;   // <- DSPi TX (RP2350 GP4)
constexpr uint32_t DSPI_BAUD = 115200;

constexpr int PIN_ENC_A  = 1;
constexpr int PIN_ENC_B  = 2;
constexpr int PIN_ENC_SW = 3;
constexpr int PIN_KEY_NEXT = 14;  // rechte Taste am T-Display
constexpr int PIN_KEY_PREV = 0;   // BOOT-Taste
constexpr int PIN_LCD_POWER = 15;
constexpr int PIN_LCD_BL    = 38;
constexpr int PIN_SPDIF     = 21;  // S/PDIF-Ausgang Webradio -> DSPi S/PDIF-Eingang

constexpr uint32_t METER_POLL_MS  = 40;    // Pegel ~25x pro Sekunde
constexpr uint32_t STATE_POLL_MS  = 500;   // Lautstaerke/Mute/Preset
constexpr uint32_t SOURCE_POLL_MS = 1000;  // Quelle/Samplerate
constexpr uint32_t MENU_TIMEOUT_MS = 15000;
constexpr float METER_FLOOR_DB = -48.0f;   // unteres Ende der Pegelanzeige
constexpr float METER_DECAY_DBS = 30.0f;   // Abfall in dB pro Sekunde
constexpr uint32_t PEAK_HOLD_MS = 1500;
constexpr uint32_t CLIP_SHOW_MS = 1500;    // so lange blinkt der rote Rand
constexpr uint16_t CLIP_LEVEL = 32700;     // Q15-Spitzenwert, ab dem als Clip gewertet wird
constexpr float SOFT_MUTE_RANGE_DB = 30.0f;
constexpr int   SOFT_MUTE_STEPS = 8;       // 8 Schritte a ~40 ms = ~0,3 s Rampe
constexpr uint32_t SLEEP_FADE_MS = 20000;  // Ausblenden am Ende des Sleep-Timers
constexpr float SLEEP_FADE_DB = 40.0f;

#if USE_MASTER_VOLUME
constexpr dspi::Cmd REQ_SET_VOL = dspi::REQ_SET_MASTER_VOLUME, REQ_GET_VOL = dspi::REQ_GET_MASTER_VOLUME;
constexpr float VOL_MIN = -127.0f;
#else
constexpr dspi::Cmd REQ_SET_VOL = dspi::REQ_SET_USER_VOLUME, REQ_GET_VOL = dspi::REQ_GET_USER_VOLUME;
constexpr float VOL_MIN = -60.0f;
#endif
constexpr float VOL_MAX = 0.0f;
constexpr float BAR_MIN = -60.0f;  // Balkenanzeige deckt -60..0 dB ab

// Farben (RGB565)
constexpr uint16_t BG = TFT_BLACK, ACC = 0x05FF, DIM = 0x4208, PANEL = 0x18E3,
                   M_GREEN = 0x07E8, M_YELLOW = 0xFEA0, M_RED = 0xF8A2,
                   FOOT = 0x9CD3;   // Fusszeile Hauptanzeige (mittleres Grau, heller als DIM)

// ---------------- Globale Objekte -----------------------------------------
LGFX_TDisplayS3 tft;
LGFX_Sprite spr(&tft);
dspi::Link dspiLink(Serial1);
Preferences prefs;
WebServer web(80);
WiFiClient mqttNet;
PubSubClient mqtt(mqttNet);
radio::Player radioP;
// Homescreen-Layouts (Designer), Details im Abschnitt "Homescreen-Layout"
lay::Layout layActive, layPreview;
int laySlot = 0;
uint32_t layPreviewUntil = 0;
bool fatOk = false;
char layNames[lay::SLOTS + 1][lay::NAME_LEN + 12];
const char* layNameList[lay::SLOTS + 1];
bool layUsed[lay::SLOTS + 1];

struct State {
  bool online = false;
  float volume = -20.0f;     // Stand laut DSPi
  bool mute = false;
  uint8_t preset = 0;
  uint16_t presetMask = 0;   // belegte Slots
  char presetName[33] = "";
  char presetNames[10][17] = {};  // Kurznamen aller Slots (fuer Web/MQTT)
  char fw[20] = "";
  uint8_t platform = 0;      // 0 = RP2040, 1 = RP2350
  uint8_t numOutputs = 0;    // aus GET_PLATFORM
  uint16_t outEnabled = 0;   // Bitmaske aktiver Ausgaenge
  char source[40] = "";      // z. B. "USB  24 bit  48 kHz"
  uint8_t srcIdx = 0xFF;     // aktueller Eingang (0 USB, 1 S/PDIF, ...), 0xFF = unbekannt
  uint8_t cpu0 = 0, cpu1 = 0;
  bool loudness = false, leveller = false;
} st;

struct Settings {            // im Flash gespeichert
  uint8_t brightness = 100;  // Prozent
  uint8_t standbyIdx = 3;    // Index in STANDBY_MIN
  uint8_t standbyBright = 5; // Prozent, 0 = Display aus
  int8_t  nightLimit = -25;  // dB
} cfg;
static const uint16_t STANDBY_MIN[] = {0, 1, 2, 5, 10, 30};
static const char* const STANDBY_LABELS[] = {"aus", "1 min", "2 min", "5 min", "10 min", "30 min"};
static const uint16_t SLEEP_MIN[] = {0, 15, 30, 45, 60, 90, 120};
static const char* const SLEEP_LABELS[] = {"aus", "15 min", "30 min", "45 min", "60 min", "90 min", "120 min"};

struct Night { bool on = false; bool prevLoudness = false, prevLeveller = false; } night;
struct SleepTimer { uint32_t endMs = 0; bool fading = false; uint32_t fadeT0 = 0, lastStep = 0; float fadeFrom = 0; } sleepT;

float volTarget = NAN, volSent = NAN;
bool dirty = true;
bool standby = false;
uint32_t lastActivity = 0;
uint32_t clipUntil = 0;
uint32_t lastWebMeters = 0;  // Web-Oberflaeche fragt Pegel ab -> Pegel weiter abfragen
bool otaActive = false;
oupd::Updater fwUpd;            // Online-Update von den GitHub-Releases

// Web-Oberflaeche: optionales Hintergrundbild (laedt der Browser von picsum.photos)
struct UiCfg { bool bg = false, gray = false; uint16_t change = 60; uint8_t blur = 2, trans = 30; char pin[24] = ""; } uicfg;
volatile uint16_t wifiReason = 0;   // letzter Trennungsgrund vom WLAN-Treiber
MxCfg mxcfg;                        // Matrix-Regen (MatrixRegen.ino)
MxSession mxs;

// Uebersetzt die haeufigsten Trennungsgruende in Klartext fuer die Statusseite.
const char* wifiReasonText(uint16_t r) {
  switch (r) {
    case 0:   return "verbinde ...";
    case 201: return "Netz nicht gefunden";      // SSID falsch, zu weit weg oder nur 5 GHz
    case 2: case 15: case 202: case 204:
              return "Passwort falsch?";
    case 200: return "Signal verloren";
    case 203: return "Router lehnt ab";          // z. B. MAC-Filter, zu viele Geraete
    case 205: return "Verbindung fehlgeschlagen";
    case 210: case 211:
              return "Verschluesselung (WPA3?)";
    case 212: return "Signal zu schwach";
    default:  return nullptr;
  }
}

// WLAN- und MQTT-Zugangsdaten: im Flash gespeichert (Web-Oberflaeche),
// Startwerte aus config.h, solange noch nichts gespeichert ist.
struct NetCfg {
  char ssid[33] = "", pass[65] = "";
  char mqttHost[64] = "", mqttUser[33] = "", mqttPass[65] = "", mqttBase[33] = "dspi";
  uint16_t mqttPort = 1883;
  bool mqttAnnounce = true;   // set/-Topics beim Verbinden einmal leer melden (fuer ioBroker)
} ncfg;
bool apMode = false;          // Setup-Hotspot aktiv
uint32_t apStart = 0;
uint32_t restartAt = 0;      // geplanter Neustart (nach WLAN-Einstellung)
DNSServer dns;
bool toneFromWeb = false;     // Testton ueber Web gestartet -> stoppt, wenn die Seite zu ist
uint32_t lastWebPoll = 0;

void loadNetCfg() {
  auto load = [](const char* key, char* dst, size_t cap, const char* def) {
    if (prefs.isKey(key)) prefs.getString(key, dst, cap);
    else { strncpy(dst, def, cap - 1); dst[cap - 1] = 0; }
  };
  load("wssid", ncfg.ssid, sizeof ncfg.ssid, WIFI_SSID);
  load("wpass", ncfg.pass, sizeof ncfg.pass, WIFI_PASS);
  load("mhost", ncfg.mqttHost, sizeof ncfg.mqttHost, MQTT_HOST);
  load("muser", ncfg.mqttUser, sizeof ncfg.mqttUser, MQTT_USER);
  load("mpass", ncfg.mqttPass, sizeof ncfg.mqttPass, MQTT_PASS);
  load("mbase", ncfg.mqttBase, sizeof ncfg.mqttBase, MQTT_BASE);
  ncfg.mqttPort = prefs.getUShort("mport", MQTT_PORT);
  ncfg.mqttAnnounce = prefs.getBool("mann", true);
}

void saveNetCfg() {
  prefs.putString("wssid", ncfg.ssid);
  prefs.putString("wpass", ncfg.pass);
  prefs.putString("mhost", ncfg.mqttHost);
  prefs.putString("muser", ncfg.mqttUser);
  prefs.putString("mpass", ncfg.mqttPass);
  prefs.putString("mbase", ncfg.mqttBase);
  prefs.putUShort("mport", ncfg.mqttPort);
  prefs.putBool("mann", ncfg.mqttAnnounce);
}


Screen screen = SCR_MAIN;
bool eqLink = true;          // EQ-Aenderungen auch auf den Partnerkanal (L/R bzw. Ausgangspaar)

float maxVolume() { return night.on ? (float)cfg.nightLimit : VOL_MAX; }

// ---------------- Pegelanzeige --------------------------------------------
constexpr int MAX_METERS = 12;
Meter meters[MAX_METERS];
int numMeters = 0;
int numChannels = 0;         // aus Laenge der Statusantwort ermittelt
uint32_t lastMeterPoll = 0;
// Pegel aller Kanaele (Eingaenge, dann Ausgaenge) - daraus waehlt jede Pegelanzeige ihre Kanaele
constexpr int MAX_CH = 24;
struct ChLvl { float lvl = -48.0f, hold = -48.0f; uint32_t holdT = 0; };
ChLvl chl[MAX_CH];
uint16_t histClips = 0;      // Clip-Ereignisse fuer den Verlauf
int numInputs() { int n = numChannels - st.numOutputs; return n < 2 ? 2 : n; }
// ---- Zustand der Erweiterungen (Funktionen in Erweiterungen.ino) ----
char devName[32] = "";
char srcNames[7][32];
char chNames[MAX_CH][32];
bool notifyOn = false;          // laut XPORT.UART_CONFIG eingeschaltet
uint32_t notifyLast = 0;        // millis() der letzten Benachrichtigung
int16_t notifySeq = -1;
bool fxChanged = false;         // Effekt-/Limiter-Werte haben sich geaendert (Web neu laden)
uint8_t irLearnState = 0, irLearnProto = 0; uint32_t irLearnCode = 0;
uint32_t chClipAt[MAX_CH];      // millis() des letzten Clips je Kanal
uint32_t histClipMask = 0;      // Kanaele mit Clip seit dem letzten Verlaufspunkt
uint16_t limMask = 0;           // Ausgaenge mit eingeschaltetem Limiter
float limGR[16];                // aktuelle Absenkung je Ausgang in dB
uint32_t limLastPoll = 0;
uint32_t matrixGen = 0;   // steigt bei Aenderungen (auch per Benachrichtigung), Web laedt dann neu
uint16_t rtaCentre[RTA_BANDS];  // Mittenfrequenzen der Terzbaender (Hz)
bool rtaCentresOk = false;

void buildMeters() {
  numMeters = 0;
  if (!numChannels) return;
  int nIn = numChannels - st.numOutputs;  // Kanalindex: erst Eingaenge, dann Ausgaenge
  if (nIn < 2) nIn = 2;
  auto add = [](uint8_t ch, const char* lbl) {
    if (numMeters >= MAX_METERS) return;
    Meter& m = meters[numMeters++];
    m.ch = ch; strncpy(m.label, lbl, 2); m.label[2] = 0;
    m.lvl = m.hold = METER_FLOOR_DB; m.holdT = 0;
  };
  add(0, chName(0) ? chName(0) : "L"); add(1, chName(1) ? chName(1) : "R");
  for (int o = 0; o < st.numOutputs; o++) {
    if (!(st.outEnabled & (1u << o))) continue;
    char l[3]; snprintf(l, sizeof l, "%d", o + 1);
    add(nIn + o, chName(nIn + o) ? chName(nIn + o) : l);
  }
}

void pollMeters() {
  uint8_t b[64]; uint16_t n = 0;
  uint32_t now = millis();
  lastMeterPoll = now;
  if (dspiLink.get(dspi::MEAS_LEVELS, 0, b, sizeof b, &n) != dspi::ST_OK) return;
  // Layout: peaks[N] (u16 LE, Q15) | cpu0 | cpu1 | clip_flags (u32) | aktive Eingaenge
  int ch = (n >= 7) ? (n - 7) / 2 : 0;
  if (ch < 2) return;
  if (ch != numChannels) { numChannels = ch; buildMeters(); }
  st.cpu0 = b[ch * 2]; st.cpu1 = b[ch * 2 + 1];
  if (n >= ch * 2 + 6) { uint32_t cf; memcpy(&cf, b + ch * 2 + 2, 4); clipFlags(cf, now); }   // gemerkte Clips je Kanal
  static uint32_t prev = 0;
  float dt = prev ? (now - prev) / 1000.0f : 0.04f;
  if (dt > 0.5f) dt = 0.5f;
  prev = now;
  for (int c = 0; c < ch && c < MAX_CH; c++) {
    ChLvl& m = chl[c];
    uint16_t pk = b[c * 2] | (b[c * 2 + 1] << 8);
    float db = pk ? 20.0f * log10f(pk / 32767.0f) : -120.0f;
    m.lvl = max(db, m.lvl - METER_DECAY_DBS * dt);
    if (m.lvl < METER_FLOOR_DB) m.lvl = METER_FLOOR_DB;
    if (db >= m.hold) { m.hold = db; m.holdT = now; }
    else if (now - m.holdT > PEAK_HOLD_MS) m.hold = max(m.lvl, m.hold - METER_DECAY_DBS * dt);
  }
  // Clip-Warnung wie bisher fuer die Kanaele der Standardanzeige (L/R + aktive Ausgaenge)
  for (int i = 0; i < numMeters; i++) {
    uint8_t c = meters[i].ch;
    uint16_t pk = b[c * 2] | (b[c * 2 + 1] << 8);
    if (pk >= CLIP_LEVEL) {
      if ((int32_t)(clipUntil - now) <= 0) histClips++;
      clipUntil = now + CLIP_SHOW_MS;
    }
  }
  dirty = true;
}

// ---------------- Encoder (Interrupt, Quadratur-Zustandstabelle) ----------
volatile int32_t encCount = 0;
volatile uint8_t encState = 0;
void IRAM_ATTR encIsr() {
  static const int8_t tbl[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
  encState = ((encState << 2) | (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B)) & 0x0F;
  encCount += tbl[encState];
}
// Liefert ganze Rasten seit dem letzten Aufruf (4 Flanken pro Raste).
// Falls dein Encoder 2 Flanken pro Raste hat: STEPS_PER_DETENT auf 2 setzen.
constexpr int STEPS_PER_DETENT = 4;
int readDetents() {
  noInterrupts();
  int32_t c = encCount;
  int d = c / STEPS_PER_DETENT;
  encCount = c - d * STEPS_PER_DETENT;
  interrupts();
  return d;
}

Button btnEnc{PIN_ENC_SW}, btnNext{PIN_KEY_NEXT}, btnPrev{PIN_KEY_PREV};

// ---------------- Helligkeit / Einstellungen ------------------------------
void applyBrightness() {
  uint8_t pct = standby ? cfg.standbyBright : cfg.brightness;
  analogWrite(PIN_LCD_BL, map(pct, 0, 100, 0, 255));
}

void loadSettings() {
  cfg.brightness    = prefs.getUChar("bl", 100);
  cfg.standbyIdx    = prefs.getUChar("sbIdx", 3);
  cfg.standbyBright = prefs.getUChar("sbBl", 5);
  cfg.nightLimit    = prefs.getChar("night", -25);
  if (cfg.standbyIdx >= sizeof STANDBY_MIN / sizeof STANDBY_MIN[0]) cfg.standbyIdx = 3;
}

void saveSettings() {  // schreibt nur, was sich geaendert hat
  if (prefs.getUChar("bl", 100)   != cfg.brightness)    prefs.putUChar("bl", cfg.brightness);
  if (prefs.getUChar("sbIdx", 3)  != cfg.standbyIdx)    prefs.putUChar("sbIdx", cfg.standbyIdx);
  if (prefs.getUChar("sbBl", 5)   != cfg.standbyBright) prefs.putUChar("sbBl", cfg.standbyBright);
  if (prefs.getChar("night", -25) != cfg.nightLimit)    prefs.putChar("night", cfg.nightLimit);
}

// ---------------- DSPi-Kommunikation --------------------------------------
bool readPresetInfo() {
  uint8_t dir[7]; uint16_t n = 0;
  if (dspiLink.get(dspi::REQ_PRESET_GET_DIR, 0, dir, 7, &n) != dspi::ST_OK || n < 2) return false;
  st.presetMask = dir[0] | (dir[1] << 8);
  if (dspiLink.getU8(dspi::REQ_PRESET_GET_ACTIVE, 0, &st.preset) != dspi::ST_OK) return false;
  st.presetName[0] = 0;
  for (int s = 0; s < 10; s++) {
    uint8_t name[32] = {0};
    st.presetNames[s][0] = 0;
    if (!(st.presetMask & (1u << s)) && s != st.preset) continue;
    if (dspiLink.get(dspi::REQ_PRESET_GET_NAME, s, name, 32, &n) == dspi::ST_OK) {
      memcpy(st.presetNames[s], name, 16); st.presetNames[s][16] = 0;
      if (s == st.preset) { memcpy(st.presetName, name, 32); st.presetName[32] = 0; }
    }
  }
  return true;
}

void readOutputs() {
  st.outEnabled = 0;
  for (int o = 0; o < st.numOutputs && o < 16; o++) {
    uint8_t e = 0;
    if (dspiLink.getU8(dspi::REQ_GET_OUTPUT_ENABLE, o, &e) == dspi::ST_OK && e) st.outEnabled |= 1u << o;
  }
  buildMeters();
}

void pollSource() {
  static const char* const names[] = {"USB", "S/PDIF", "I2S", "ADAT", "S/PDIF 2", "S/PDIF 3", "S/PDIF 4"};
  uint8_t src = 0, b[16]; uint16_t n = 0;
  if (dspiLink.getU8(dspi::REQ_GET_INPUT_SOURCE, 0, &src) != dspi::ST_OK) return;
  st.srcIdx = src;
  const char* name = srcName(src) ? srcName(src) : src < 7 ? names[src] : "?";
  uint32_t rate = 0;
  if (dspiLink.get(dspi::SYS_SYSTEM_STATUS, 0, b, 16, &n) == dspi::ST_OK && n >= 8) memcpy(&rate, b + 4, 4);
  char rs[12];
  if (rate % 1000 == 0) snprintf(rs, sizeof rs, "%lu kHz", (unsigned long)(rate / 1000));
  else snprintf(rs, sizeof rs, "%.1f kHz", rate / 1000.0f);

  char s[sizeof st.source];
  if (src == 0) {
    uint32_t alt = 0;
    if (dspiLink.get(dspi::SYS_USB_AUDIO_STATUS, 0, b, 16, &n) == dspi::ST_OK && n >= 13) alt = b[12];
    if (alt == 0) snprintf(s, sizeof s, "USB  kein Stream");
    else if (alt <= 2) snprintf(s, sizeof s, "USB  %d bit  %s", alt == 2 ? 24 : 16, rs);
    else snprintf(s, sizeof s, "USB  %d ch  16 bit  %s", (int)(alt - 1) * 2, rs);
  } else if (src == 1 || src >= 4) {
    bool locked = dspiLink.get(dspi::REQ_GET_SPDIF_RX, 0, b, 16, &n) == dspi::ST_OK && n >= 1 && b[0] == 2;
    if (locked) snprintf(s, sizeof s, "%s  %s", name, rs);
    else snprintf(s, sizeof s, "%s  kein Signal", name);
  } else {
    snprintf(s, sizeof s, "%s  %s", name, rs);
  }
  if (strcmp(s, st.source)) { strcpy(st.source, s); dirty = true; }
}

// Erst das Protokoll pruefen (SYS.PROTOCOL_INFO). Firmware 1.1.6 und aelter versteht die
// Befehlsseiten nicht und wuerde andere, alte Befehle ausfuehren -> dann gar nichts senden.
bool connectDspi() {
  // Kurzes Timeout: die Antwort kommt bei 115200 Baud nach wenigen ms. Ist keine DSPi da,
  // blockiert der Versuch so nur kurz, und WLAN/Webinterface/OTA laufen fluessig weiter.
  uint32_t to = dspiLink.timeoutMs;
  dspiLink.timeoutMs = 60;
  bool ok = dspiLink.probe();
  dspiLink.timeoutMs = to;
  if (!ok) {
    if (dspiLink.proto == dspi::PROTO_LEGACY) Serial.println("DSPi: Firmware zu alt (1.1.6?) - bitte 1.1.7 flashen");
    else if (dspiLink.proto == dspi::PROTO_INCOMPATIBLE) Serial.printf("DSPi: unbekannte Protokollversion %u.%u\n", dspiLink.protoMajor, dspiLink.protoMinor);
    return false;
  }
  uint8_t p[7]; uint16_t n = 0;
  if (dspiLink.get(dspi::SYS_PLATFORM, 0, p, 7, &n) != dspi::ST_OK || n < 7) return false;
  st.platform = p[0];
  if (p[6]) snprintf(st.fw, sizeof st.fw, "%s v%u.%u.%u-b%u", p[0] ? "RP2350" : "RP2040", p[1], p[4], p[5], p[6]);
  else      snprintf(st.fw, sizeof st.fw, "%s v%u.%u.%u", p[0] ? "RP2350" : "RP2040", p[1], p[4], p[5]);
  st.numOutputs = p[3];
  readPresetInfo();
  readNames();          // vor readOutputs: Beschriftung der Pegel
  readOutputs();
  readNotifyCfg();
  limReadConfig();
  pollSource();
  return true;
}

// Zyklischer Abgleich, damit Aenderungen ueber PC/Console auch angezeigt werden.
void pollState() {
  float v; uint8_t m;
  int r = dspiLink.getFloat(REQ_GET_VOL, &v);
  if (r != dspi::ST_OK) {
    if (r < dspi::VC_ERR_UNKNOWN) { st.online = false; dirty = true; }  // Ablehnungen (>= 0x10) sind kein Verbindungsverlust
    return;
  }
  if (!isfinite(v)) {   // DSPi meldet ungueltige Lautstaerke (z. B. frueher per MQTT gesetzt) -> reparieren
    Serial.println("DSPi meldet ungueltige Lautstaerke, setze -40 dB");
    v = -40.0f; sendVolume(v);
  }
  if (isnan(volTarget) && !sleepT.fading && v != st.volume) { st.volume = v; dirty = true; }
  if (dspiLink.getU8(dspi::REQ_GET_USER_MUTE, 0, &m) == dspi::ST_OK && (bool)m != st.mute) {
    st.mute = m; dirty = true;
  }
  if (dspiLink.getU8(dspi::REQ_GET_LOUDNESS, 0, &m) == dspi::ST_OK) st.loudness = m;
  if (dspiLink.getU8(dspi::REQ_GET_LEVELLER, 0, &m) == dspi::ST_OK) st.leveller = m;
  uint8_t active;
  if (dspiLink.getU8(dspi::REQ_PRESET_GET_ACTIVE, 0, &active) == dspi::ST_OK && active != st.preset) {
    readPresetInfo(); readOutputs(); dirty = true;
  }
}

// ---------------- Aktionen (Encoder, Menue, Web und MQTT nutzen dieselben) --
bool sendVolume(float db) { return dspiLink.setFloat(REQ_SET_VOL, db) == dspi::ST_OK; }

void setVolumeAbs(float db) {
  if (!isfinite(db)) return;
  db = constrain(db, VOL_MIN, maxVolume());
  if (sendVolume(db)) { st.volume = db; volTarget = NAN; volSent = NAN; dirty = true; }
}

// Mute mit kurzer Rampe statt hartem Schnitt. Die Lautstaerke steht danach wieder
// auf dem alten Wert, nur eben stummgeschaltet.
void softMute(bool on) {
  if (on == st.mute) return;
  float v = st.volume;
  bool ramp = v > VOL_MIN + 1;
  auto stepTo = [&](int i) {  // i = 0 .. SOFT_MUTE_STEPS
    float t = v - SOFT_MUTE_RANGE_DB * i / SOFT_MUTE_STEPS;
    sendVolume(max(t, VOL_MIN));
    delay(35);
  };
  uint8_t m = on;
  if (on) {
    if (ramp) for (int i = 1; i <= SOFT_MUTE_STEPS; i++) stepTo(i);
    dspiLink.set(dspi::REQ_SET_USER_MUTE, 0, &m, 1);
    if (ramp) sendVolume(v);
  } else {
    if (ramp) sendVolume(max(v - SOFT_MUTE_RANGE_DB, VOL_MIN));
    dspiLink.set(dspi::REQ_SET_USER_MUTE, 0, &m, 1);
    if (ramp) for (int i = SOFT_MUTE_STEPS - 1; i >= 0; i--) stepTo(i);
  }
  st.mute = on;
  dirty = true;
}

void loadPreset(uint8_t s) {
  if (s > 9) return;
  if (dspiLink.action(dspi::STORE_PRESET_LOAD, s) == dspi::ST_OK) {
    delay(150);  // Laden laeuft verzoegert in der DSPi-Hauptschleife
    readPresetInfo();
    readOutputs();
    float v; if (dspiLink.getFloat(REQ_GET_VOL, &v) == dspi::ST_OK && isfinite(v)) st.volume = v;
    if (night.on && st.volume > maxVolume()) setVolumeAbs(maxVolume());
  }
  dirty = true;
}

void stepPreset(int dir) {
  if (!st.presetMask) return;
  uint8_t s = st.preset;
  for (int i = 0; i < 10; i++) {
    s = (s + 10 + dir) % 10;
    if (st.presetMask & (1u << s)) break;
  }
  if (s != st.preset) loadPreset(s);
}

void setDspiFlag(dspi::Cmd setReq, bool on) {
  uint8_t u = on;
  dspiLink.set(setReq, 0, &u, 1);
  if (setReq == dspi::REQ_SET_LOUDNESS) st.loudness = on;
  if (setReq == dspi::REQ_SET_LEVELLER) st.leveller = on;
}

// Nachtmodus: Leveller + Loudness an, Lautstaerke auf cfg.nightLimit begrenzt.
// Beim Ausschalten werden die vorherigen Einstellungen wiederhergestellt.
void setNight(bool on) {
  if (on == night.on) return;
  if (on) {
    uint8_t u;
    night.prevLoudness = dspiLink.getU8(dspi::REQ_GET_LOUDNESS, 0, &u) == dspi::ST_OK ? u : st.loudness;
    night.prevLeveller = dspiLink.getU8(dspi::REQ_GET_LEVELLER, 0, &u) == dspi::ST_OK ? u : st.leveller;
    setDspiFlag(dspi::REQ_SET_LOUDNESS, true);
    setDspiFlag(dspi::REQ_SET_LEVELLER, true);
    night.on = true;
    if (st.volume > maxVolume()) setVolumeAbs(maxVolume());
  } else {
    setDspiFlag(dspi::REQ_SET_LOUDNESS, night.prevLoudness);
    setDspiFlag(dspi::REQ_SET_LEVELLER, night.prevLeveller);
    night.on = false;
  }
  dirty = true;
}

void startSleep(uint16_t minutes) {
  if (sleepT.fading) sendVolume(sleepT.fadeFrom);  // laufendes Ausblenden abbrechen
  sleepT = SleepTimer();
  if (minutes) sleepT.endMs = millis() + minutes * 60000UL;
  dirty = true;
}

int sleepRemainingMin() {
  if (!sleepT.endMs || sleepT.fading) return 0;
  int32_t ms = (int32_t)(sleepT.endMs - millis());
  return ms > 0 ? (ms + 59999) / 60000 : 0;
}

void enterStandby() {
  if (standby) return;
  standby = true;
  applyBrightness();
  dirty = true;
}

void wake() {
  lastActivity = millis();
  if (!standby) return;
  standby = false;
  applyBrightness();
  dirty = true;
}

void sleepLoop(uint32_t now) {
  if (!sleepT.endMs) return;
  if (!sleepT.fading) {
    if ((int32_t)(now - sleepT.endMs) < 0) return;
    if (st.mute) { startSleep(0); radioP.stop(); enterStandby(); return; }  // schon stumm: nur Standby
    sleepT.fading = true; sleepT.fadeT0 = now; sleepT.fadeFrom = st.volume; sleepT.lastStep = 0;
  }
  if (now - sleepT.lastStep < 200) return;
  sleepT.lastStep = now;
  float p = (now - sleepT.fadeT0) / (float)SLEEP_FADE_MS;
  if (p < 1) {
    sendVolume(max(sleepT.fadeFrom - SLEEP_FADE_DB * p, VOL_MIN));
    dirty = true;
    return;
  }
  // Ende: stumm schalten, alte Lautstaerke wieder setzen, Display in Standby
  uint8_t m = 1;
  dspiLink.set(dspi::REQ_SET_USER_MUTE, 0, &m, 1);
  sendVolume(sleepT.fadeFrom);
  st.mute = true; st.volume = sleepT.fadeFrom;
  sleepT = SleepTimer();
  radioP.stop();
  enterStandby();
}

// Benutzer greift waehrend des Ausblendens ein -> Sleep-Timer abbrechen
void cancelSleepFadeOnInput() {
  if (sleepT.fading) startSleep(0);
}

// ---------------- Radio: Eingang der DSPi mitfuehren ----------------------
// Laeuft das Radio, wird der DSPi-Eingang auf S/PDIF gestellt und der vorherige
// Eingang gemerkt. Beim Stoppen geht es dorthin zurueck. Schaltet jemand waehrend
// des Radiobetriebs selbst auf einen anderen Eingang, wird das Radio angehalten.
bool radioSwitched = false;
uint8_t radioPrevSrc = 0xFF;   // 0xFF = war schon S/PDIF, nichts zuruecksetzen
uint32_t radioSeen = 0, radioSwitchT = 0;

void radioService(uint32_t now) {
  if (radioP.version() != radioSeen) { radioSeen = radioP.version(); dirty = true; }
  bool on = radioP.on();
  if (on && radioP.autoIn() && !radioSwitched) {
    uint8_t src = 0;
    if (dspiLink.getU8(dspi::REQ_GET_INPUT_SOURCE, 0, &src) != dspi::ST_OK) return;
    radioPrevSrc = (src == 1) ? 0xFF : src;
    if (src != 1) { setDspiU8(dspi::REQ_SET_INPUT_SOURCE, 0, 1); delay(200); pollSource(); }
    radioSwitched = true; radioSwitchT = now;
  } else if (!on && radioSwitched) {
    radioSwitched = false;
    if (radioPrevSrc != 0xFF && st.srcIdx == 1) {
      setDspiU8(dspi::REQ_SET_INPUT_SOURCE, 0, radioPrevSrc); delay(200); pollSource();
    }
  } else if (on && radioSwitched && now - radioSwitchT > 3000 && st.srcIdx != 1 && st.srcIdx != 0xFF) {
    radioSwitched = false;     // Eingang wurde von Hand gewechselt -> Radio aus, nichts zuruecksetzen
    radioP.stop();
    showToast("Radio aus (Eingang gewechselt)");
  }
}

// Radio-Symbol: Play-Dreieck wenn das Radio laeuft (blinkt beim Verbinden/Puffern,
// orange bei Fehler), sonst ein gedimmtes Stopp-Quadrat. (x, cy) = linke Kante, Mitte.
// size = Hoehe des Dreiecks (Standard 10), colOn/colOff = Farben fuer an/aus.
void drawRadioIcon(int x, int cy, int size = 10, uint16_t colOn = ACC, uint16_t colOff = DIM) {
  int hh = max(2, size / 2), sq = max(2, size * 8 / 10);
  if (!radioP.on()) { spr.fillRect(x + 1, cy - sq / 2, sq, sq, colOff); return; }
  radio::State rs = radioP.state();
  uint16_t col = rs == radio::ERROR ? TFT_ORANGE : colOn;
  bool show = rs == radio::PLAYING || rs == radio::ERROR || (millis() / 400) % 2;
  if (show) spr.fillTriangle(x, cy - hh, x, cy + hh, x + size * 9 / 10, cy, col);
}

// Text in ein Feld zeichnen; ist er zu lang, laeuft er als Lauftext durch.
void drawMarquee(const char* t, int x, int y, int w, uint16_t col) {
  spr.setTextFont(2);
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(col, BG);
  int tw = spr.textWidth(t);
  if (tw <= w) { spr.drawString(t, x, y); return; }
  const int gap = 40;
  int off = (millis() / 40) % (tw + gap);
  spr.setClipRect(x, y, w, 18);
  spr.drawString(t, x - off, y);
  spr.drawString(t, x - off + tw + gap, y);
  spr.clearClipRect();
}

// ---------------- Menue ---------------------------------------------------
static const char* const SRC_LABELS[] = {"USB", "S/PDIF", "I2S", "ADAT", "S/PDIF 2", "S/PDIF 3", "S/PDIF 4"};
constexpr int SRC_EDIT_MAX = 2;  // im Menue waehlbar: USB, S/PDIF, I2S

static const char* const PAGE_TITLE[P_COUNT] = {"Menue", "Klang", "Ausgaenge", "Ausgang", "Testton", "Einstellungen", "Status", "Equalizer", "Radio"};
static const Page PAGE_PARENT[P_COUNT] = {P_MAIN, P_MAIN, P_MAIN, P_OUTPUTS, P_MAIN, P_MAIN, P_MAIN, P_MAIN, P_MAIN};

constexpr int MAX_ITEMS = 24;
Item items[MAX_ITEMS];
int numItems = 0, menuSel = 0, menuTop = 0;
Page page = P_MAIN;
uint8_t pageOut = 0;           // Ausgang fuer die Seite P_OUTPUT
int retSel[P_COUNT] = {0};     // Auswahl merken, wenn man in ein Untermenue geht
bool menuEdit = false, menuPending = false;
float editOrig = 0;
uint32_t menuLastInput = 0, menuLastSend = 0, lastStatusRead = 0;
char toast[40] = ""; uint32_t toastUntil = 0;

void showToast(const char* t) {
  strncpy(toast, t, sizeof toast - 1); toast[sizeof toast - 1] = 0;
  toastUntil = millis() + 2000; dirty = true;
}

// ----- Testton (Signalgenerator der DSPi) -----
static const char* const TT_SIGNALS[] = {"Sinus", "Rosa Rauschen", "Rauschen wandernd", "Kanal-ID", "Sweep"};
static const float TT_FREQS[] = {50, 100, 250, 500, 1000, 2000, 5000, 10000};
struct ToneState { uint8_t signal = 0, freqIdx = 4, chan = 0; float level = -30; bool running = false; } tt;
uint8_t ttChanOut[16]; int ttNumChan = 0;
char toneErr[64] = "";   // letzter Fehler beim Starten (fuer die Web-Oberflaeche)   // Index 0 = alle aktiven Ausgaenge, dann einzelne

void buildToneChannels() {
  ttNumChan = 0;
  ttChanOut[ttNumChan++] = 0xFF;
  for (int o = 0; o < st.numOutputs && o < 15; o++)
    if (st.outEnabled & (1u << o)) ttChanOut[ttNumChan++] = o;
  if (tt.chan >= ttNumChan) tt.chan = 0;
}

// Liefert den Status der DSPi-Antwort (0 = OK)
int sendToneConfig() {
  uint8_t c[36] = {0};
  uint16_t mask = ttChanOut[tt.chan] == 0xFF ? st.outEnabled : (1u << ttChanOut[tt.chan]);
  uint8_t type = 0, flags = 0; uint32_t dur = 0; uint16_t rep = 0, gap = 0;
  float p1 = 0, p2 = 0;
  switch (tt.signal) {
    case 0: type = 0; p1 = TT_FREQS[tt.freqIdx]; break;          // Sinus, Dauerton
    case 1: type = 3; break;                                      // Rosa Rauschen
    case 2: type = 3; flags = 0x04; dur = 2000; rep = 0; break;   // wandert alle 2 s zum naechsten Kanal
    case 3: type = 14; p1 = 120; rep = 0; break;                  // Kanal-ID-Melodie, endlos
    case 4: type = 4; p1 = 20; p2 = 20000; dur = 10000; gap = 1000; break;  // Log-Sweep 10 s
  }
  c[0] = 1; c[1] = type;
  c[2] = mask & 0xFF; c[3] = mask >> 8;
  c[6] = flags;
  memcpy(c + 8, &tt.level, 4);
  memcpy(c + 12, &dur, 4);
  memcpy(c + 16, &rep, 2);
  memcpy(c + 18, &gap, 2);
  memcpy(c + 20, &p1, 4);
  memcpy(c + 24, &p2, 4);
  return dspiLink.set(dspi::REQ_SIGGEN_SET_CONFIG, 0, c, sizeof c);
}

void stopTone() {
  dspiLink.action(dspi::MEAS_SIGGEN_STOP);
  tt.running = false;
}

// Startet den Generator und prueft danach, ob er wirklich laeuft.
// Bei Problemen steht der Grund in toneErr (Web-Oberflaeche) und im seriellen Monitor.
bool startTone() {
  toneErr[0] = 0;
  uint16_t mask = ttChanOut[tt.chan] == 0xFF ? st.outEnabled : (1u << ttChanOut[tt.chan]);
  int r = sendToneConfig();
  if (r != dspi::ST_OK) {
    snprintf(toneErr, sizeof toneErr, "Konfiguration abgelehnt (Code %d, Kanalmaske 0x%03X)", r, mask);
  } else if ((r = dspiLink.action(dspi::MEAS_SIGGEN_START)) != dspi::ST_OK) {
    snprintf(toneErr, sizeof toneErr, "Start abgelehnt (Code %d)", r);
  } else {
    delay(150);  // kurz warten, dann nachsehen, ob er laeuft
    uint8_t sb[16]; uint16_t n = 0;
    if (dspiLink.get(dspi::REQ_SIGGEN_GET_STATUS, 0, sb, 16, &n) == dspi::ST_OK && n >= 11 && sb[1] == 0)
      snprintf(toneErr, sizeof toneErr, "DSPi hat den Ton sofort gestoppt (Grund %u)", sb[10]);
  }
  if (toneErr[0]) {
    Serial.printf("Testton: %s\n", toneErr);
    showToast("Testton abgelehnt");
    tt.running = false;
    return false;
  }
  tt.running = true;
  return true;
}

void applyToneOnOff(Item& it) { if (it.val) startTone(); else stopTone(); it.val = tt.running; }
void applyToneSignal(Item& it) { tt.signal = (uint8_t)it.val; if (tt.running) sendToneConfig(); }
void applyToneFreq(Item& it)   { tt.freqIdx = (uint8_t)it.val; if (tt.running) sendToneConfig(); }
void applyToneLevel(Item& it)  { tt.level = it.val; if (tt.running) sendToneConfig(); }
void applyToneChan(Item& it)   { tt.chan = (uint8_t)it.val; if (tt.running) sendToneConfig(); }
void fmtToneFreq(const Item& it, char* o, size_t n) {
  float f = TT_FREQS[(int)it.val];
  if (f >= 1000) snprintf(o, n, "%g kHz", f / 1000); else snprintf(o, n, "%g Hz", f);
}
void fmtToneChan(const Item& it, char* o, size_t n) {
  int i = (int)it.val;
  if (i <= 0 || i >= ttNumChan) snprintf(o, n, "alle"); else snprintf(o, n, "Ausgang %d", ttChanOut[i] + 1);
}

// ----- Hauptmenue-Aktionen -----
void fmtPresetSlot(const Item& it, char* o, size_t n) {
  int s = (int)it.val;
  snprintf(o, n, "P%d %s", s + 1, (st.presetMask & (1u << s)) ? "belegt" : "frei");
}
bool savePreset(uint8_t s) {
  int res;
  char t[40];
  bool ok = false;
  if ((res = dspiLink.action(dspi::STORE_PRESET_SAVE, s)) == dspi::ST_OK) {
    delay(150);  // Flash-Schreiben laeuft verzoegert in der DSPi
    readPresetInfo();
    snprintf(t, sizeof t, "In P%d gespeichert", s + 1);
    ok = true;
  } else {
    snprintf(t, sizeof t, "Speichern fehlgeschlagen (0x%02X)", res);
  }
  showToast(t);
  return ok;
}
void applyPresetSave(Item& it) { savePreset((uint8_t)it.val); }
void applyNight(Item& it) { setNight(it.val); }
uint8_t sleepIdx = 0;
void applySleep(Item& it) { sleepIdx = (uint8_t)it.val; startSleep(SLEEP_MIN[sleepIdx]); }
void fmtSleep(const Item& it, char* o, size_t n) {
  int rem = sleepRemainingMin();
  if (sleepT.fading) snprintf(o, n, "blendet aus");
  else if (rem && !menuEdit) snprintf(o, n, "noch %d min", rem);
  else snprintf(o, n, "%s", SLEEP_LABELS[(int)it.val]);
}

// ----- Einstellungen -----
void applyBrightnessItem(Item& it) { cfg.brightness = (uint8_t)it.val; applyBrightness(); }
void applyStandbyIdx(Item& it)    { cfg.standbyIdx = (uint8_t)it.val; }
void applyStandbyBright(Item& it) { cfg.standbyBright = (uint8_t)it.val; }
void applyWifiSetup(Item& it) {
  if (it.val && !apMode) { startSetupAP(); showToast("Hotspot " AP_SSID " aktiv"); }
  else if (!it.val && apMode) { showToast("Neustart ..."); restartAt = millis() + 800; }
}
void applyNightLimit(Item& it) {
  cfg.nightLimit = (int8_t)it.val;
  if (night.on && st.volume > maxVolume()) setVolumeAbs(maxVolume());
}

// ----- Statusseite -----
struct StatusInfo { float tempC = NAN, coreV = NAN; uint32_t rate = 0, clkHz = 0; int bufPct = -1; } sinfo;

void readStatusInfo() {
  uint8_t b[44]; uint16_t n = 0; uint32_t u;
  // SYS.SYSTEM_STATUS: u32 clk_sys | u32 Rate | u16 Kernspannung mV | i16 Temperatur c°C | cpu0 | cpu1
  if (dspiLink.get(dspi::SYS_SYSTEM_STATUS, 0, b, 16, &n) == dspi::ST_OK && n >= 12) {
    memcpy(&u, b, 4); sinfo.clkHz = u;
    memcpy(&u, b + 4, 4); sinfo.rate = u;
    uint16_t mv; memcpy(&mv, b + 8, 2); sinfo.coreV = mv / 1000.0f;
    int16_t cdeg; memcpy(&cdeg, b + 10, 2); sinfo.tempC = cdeg / 100.0f;
  }
  if (dspiLink.get(dspi::REQ_GET_BUFFER_STATS, 0, b, 44, &n) == dspi::ST_OK && n >= 8) sinfo.bufPct = b[4 + 3];
  pollMeters();  // aktualisiert CPU-Last
  lastStatusRead = millis();
}

// ---------------- Verlauf der Systemwerte ---------------------------------
// Alle 10 s eine Messung, je Minute ein Punkt (24 h), je 10 Minuten ein Punkt (7 Tage). Liegt im PSRAM.
// Werte: 0 RAM intern frei kB, 1 groesster Block kB, 2 PSRAM frei kB, 3 WLAN dBm, 4 Radio-Puffer %,
//        5 DSPi CPU0 %, 6 CPU1 %, 7 Temperatur x10, 8 USB-Puffer %, 9 Clip-Ereignisse
constexpr int16_t HIST_NONE = INT16_MIN;
constexpr uint8_t HIST_MODE[HIST_NV] = {0, 0, 0, 1, 0, 1, 1, 1, 0, 2, 3, 3};   // 0 Minimum, 1 Mittel, 2 Summe, 3 Bits (ODER)
HistRing histDay, histWeek;
HistAcc accMin, accTen;
uint32_t histLastSample = 0;
uint8_t histMinutes = 0;
uint16_t histClipsSeen = 0;

void histAccReset(HistAcc& a) { memset(&a, 0, sizeof a); for (int i = 0; i < HIST_NV; i++) a.mn[i] = INT16_MAX; }
void histAccAdd(HistAcc& a, const int16_t* v) {
  for (int i = 0; i < HIST_NV; i++) {
    if (v[i] == HIST_NONE) continue;
    if (HIST_MODE[i] == 3) { a.sum[i] |= (uint16_t)v[i]; a.cnt[i]++; continue; }
    a.sum[i] += v[i]; a.cnt[i]++;
    if (v[i] < a.mn[i]) a.mn[i] = v[i];
  }
}
void histAccOut(const HistAcc& a, int16_t* out) {
  for (int i = 0; i < HIST_NV; i++) {
    if (!a.cnt[i]) { out[i] = HIST_MODE[i] >= 2 ? 0 : HIST_NONE; continue; }
    out[i] = HIST_MODE[i] == 0 ? a.mn[i] : HIST_MODE[i] == 1 ? (int16_t)(a.sum[i] / a.cnt[i])
           : HIST_MODE[i] == 3 ? (int16_t)(uint16_t)a.sum[i] : (int16_t)constrain(a.sum[i], 0, 32767);
  }
}
bool histAlloc(HistRing& r, int cap, uint16_t step) {
  r.d = (int16_t*)heap_caps_malloc(cap * HIST_NV * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  r.cap = r.d ? cap : 0; r.step = step;
  return r.d != nullptr;
}
void histPush(HistRing& r, const int16_t* v) {
  if (!r.d) return;
  memcpy(r.d + r.head * HIST_NV, v, HIST_NV * sizeof(int16_t));
  r.head = (r.head + 1) % r.cap;
  if (r.n < r.cap) r.n++;
  r.lastPush = millis();
}

void histSample(uint32_t now) {
  if (!histDay.d) return;
  if (histLastSample && now - histLastSample < 10000) return;
  bool first = !histLastSample;
  histLastSample = now;
  int16_t v[HIST_NV];
  for (int i = 0; i < HIST_NV; i++) v[i] = HIST_NONE;
  v[0] = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024;
  v[1] = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024;
  v[2] = heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024;
  if (WiFi.status() == WL_CONNECTED) v[3] = WiFi.RSSI();
  if (radioP.on()) v[4] = radioP.bufferPct();
  if (st.online && !otaActive) {
    uint8_t b[44]; uint16_t n = 0;
    if (dspiLink.get(dspi::SYS_SYSTEM_STATUS, 0, b, 16, &n) == dspi::ST_OK && n >= 14) {
      int16_t cdeg; memcpy(&cdeg, b + 10, 2);
      v[5] = b[12]; v[6] = b[13]; v[7] = cdeg / 10;
      sinfo.tempC = cdeg / 100.0f;
    }
    if (dspiLink.get(dspi::SYS_BUFFER_STATS, 0, b, 44, &n) == dspi::ST_OK && n >= 8) v[8] = b[7];
  }
  v[9] = histClips - histClipsSeen; histClipsSeen = histClips;
  v[10] = (int16_t)(histClipMask & 0xFFFF); v[11] = (int16_t)(histClipMask >> 16); histClipMask = 0;   // welche Kanaele
  histAccAdd(accMin, v);
  if (first || now - histDay.lastPush >= 60000) {
    int16_t m[HIST_NV]; histAccOut(accMin, m); histAccReset(accMin);
    histPush(histDay, m);
    histAccAdd(accTen, m);
    if (++histMinutes >= 10) { histMinutes = 0; int16_t t[HIST_NV]; histAccOut(accTen, t); histAccReset(accTen); histPush(histWeek, t); }
  }
}

// Grund des letzten Neustarts; geplante Neustarts hinterlegen vorher einen Hinweis (ueberlebt den Neustart)
RTC_NOINIT_ATTR char rstNote[24];
RTC_NOINIT_ATTR uint32_t rstMagic;
char resetText[48] = "";
void noteRestart(const char* why) { strlcpy(rstNote, why, sizeof rstNote); rstMagic = 0x5EB007; }
void readResetReason() {
  const char* r;
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: r = "Einschalten"; break;
    case ESP_RST_EXT: r = "Reset-Taste"; break;
    case ESP_RST_SW: r = "Neustart durch Software"; break;
    case ESP_RST_PANIC: r = "Absturz"; break;
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: r = "Watchdog"; break;
    case ESP_RST_BROWNOUT: r = "Unterspannung"; break;
    case ESP_RST_USB: r = "USB"; break;
    case ESP_RST_DEEPSLEEP: r = "Aufwachen"; break;
    default: r = "unbekannt"; break;
  }
  if (esp_reset_reason() == ESP_RST_SW && rstMagic == 0x5EB007 && rstNote[0]) snprintf(resetText, sizeof resetText, "%s", rstNote);
  else snprintf(resetText, sizeof resetText, "%s", r);
  rstMagic = 0;
  Serial.printf("Letzter Neustart: %s\n", resetText);
}

// GET /api/history?r=w  -> {"step":60,"age":s,"reset":"..","up":s,"d":[[10 Werte],...]} (aelteste zuerst)
void sendHistory() {
  HistRing& r = web.arg("r") == "w" ? histWeek : histDay;
  web.sendHeader("Cache-Control", "no-store");
  web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  web.send(200, "application/json", "");
  char b[1200]; int n = 0;
  char esc[64]; jsonEscape(esc, sizeof esc, resetText);
  n = snprintf(b, sizeof b, "{\"step\":%u,\"age\":%lu,\"reset\":\"%s\",\"up\":%lu,\"d\":[", r.step,
               r.n ? (unsigned long)((millis() - r.lastPush) / 1000) : 0UL, esc, (unsigned long)(millis() / 1000));
  for (int i = 0; i < r.n; i++) {
    int idx = (r.head - r.n + i + r.cap) % r.cap;
    const int16_t* v = r.d + idx * HIST_NV;
    n += snprintf(b + n, sizeof b - n, "%s[", i ? "," : "");
    for (int k = 0; k < HIST_NV; k++) {
      if (v[k] == HIST_NONE) n += snprintf(b + n, sizeof b - n, "%snull", k ? "," : "");
      else n += snprintf(b + n, sizeof b - n, "%s%d", k ? "," : "", v[k]);
    }
    n += snprintf(b + n, sizeof b - n, "]");
    if (n > (int)sizeof b - 120) { web.sendContent(b, n); n = 0; }
  }
  n += snprintf(b + n, sizeof b - n, "]}");
  web.sendContent(b, n);
  web.sendContent("");
}

void fmtInfo(const Item& it, char* o, size_t n) {
  switch (it.wVal) {
    case 0: snprintf(o, n, "%s", st.fw); break;
    case 1: if (isnan(sinfo.tempC)) snprintf(o, n, "--"); else snprintf(o, n, "%.1f C", sinfo.tempC); break;
    case 2: snprintf(o, n, "%u %% / %u %%", st.cpu0, st.cpu1); break;
    case 3: snprintf(o, n, "%lu Hz", (unsigned long)sinfo.rate); break;
    case 4: if (sinfo.bufPct < 0) snprintf(o, n, "--"); else snprintf(o, n, "%d %%", sinfo.bufPct); break;
    case 5: snprintf(o, n, "%lu MHz / %.2f V", (unsigned long)(sinfo.clkHz / 1000000), sinfo.coreV); break;
    case 6:
      if (apMode) snprintf(o, n, "Setup: %s", AP_SSID);
      else if (!ncfg.ssid[0]) snprintf(o, n, "nicht eingerichtet");
      else if (WiFi.status() == WL_CONNECTED) snprintf(o, n, "%s", WiFi.localIP().toString().c_str());
      else { const char* t = wifiReasonText(wifiReason);
             if (t) snprintf(o, n, "%s", t); else snprintf(o, n, "Fehler %u", wifiReason); }
      break;
    case 7: if (WiFi.status() == WL_CONNECTED) snprintf(o, n, "%d dBm", WiFi.RSSI()); else snprintf(o, n, "--"); break;
    case 8:
      if (!ncfg.mqttHost[0]) snprintf(o, n, "aus");
      else snprintf(o, n, mqtt.connected() ? "verbunden" : "getrennt");
      break;
    case 9: { uint32_t s = millis() / 1000; snprintf(o, n, "%lu h %02lu min", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60)); break; }
  }
}

// ----- Radio -----
void applyRadioOnOff(Item& it)   { if (it.val) radioP.play(); else radioP.stop(); }
void applyRadioStation(Item& it) { radioP.play((int)it.val); }
void applyRadioAuto(Item& it)    { radioP.setAutoInput(it.val); }
void applyRadioGain(Item& it)    { radioP.setGainDb(it.val); }
void fmtRadioStatus(const Item& it, char* o, size_t n) {
  if (radioP.state() == radio::ERROR) { char e[48]; radioP.error(e, sizeof e); snprintf(o, n, "%s", e); }
  else if (radioP.state() == radio::PLAYING) snprintf(o, n, "%s  Puffer %d %%", radioP.codec(), radioP.bufferPct());
  else snprintf(o, n, "%s", radioP.stateText());
}

// ----- Menue-Eintraege anlegen -----
Item& addItem(const char* name, Kind k) {
  static Item dummy;
  if (numItems >= MAX_ITEMS) return dummy;
  Item& it = items[numItems++];
  memset(&it, 0, sizeof it);
  strncpy(it.name, name, sizeof it.name - 1);
  it.kind = k; it.unit = ""; it.step = 1; it.mx = 1;
  it.live = (k == K_FLOAT);
  it.ok = (k == K_SUB || k == K_BACK || k == K_INFO || k == K_ACTION);
  return it;
}
Item& dspiToggle(const char* n, dspi::Cmd g, dspi::Cmd s, uint16_t wv = 0) {
  Item& it = addItem(n, K_TOGGLE); it.getReq = g; it.setReq = s; it.wVal = wv; return it;
}
Item& dspiFloat(const char* n, dspi::Cmd g, dspi::Cmd s, uint16_t wv, float mn, float mx, float step, const char* unit) {
  Item& it = addItem(n, K_FLOAT); it.getReq = g; it.setReq = s; it.wVal = wv;
  it.mn = mn; it.mx = mx; it.step = step; it.unit = unit; return it;
}
Item& localItem(const char* n, Kind k, float val, float mn, float mx, float step, ItemFn apply) {
  Item& it = addItem(n, k); it.val = val; it.ok = true;
  it.mn = mn; it.mx = mx; it.step = step; it.apply = apply; return it;
}
Item& subItem(const char* n, Page target, uint16_t wv = 0) {
  Item& it = addItem(n, K_SUB); it.target = target; it.wVal = wv; return it;
}
Item& infoItem(const char* n, uint16_t id) {
  Item& it = addItem(n, K_INFO); it.wVal = id; it.fmt = fmtInfo; return it;
}

void buildPage() {
  numItems = 0;
  char n[24];
  switch (page) {
    case P_MAIN: {
      subItem("Radio", P_RADIO);
      subItem("Klang", P_SOUND);
      subItem("Ausgaenge", P_OUTPUTS);
      subItem("Equalizer", P_EQCH);
      subItem("Testton", P_TEST);
      localItem("Nachtmodus", K_TOGGLE, night.on, 0, 1, 1, applyNight);
      Item& sl = localItem("Sleep-Timer", K_ENUM, sleepRemainingMin() ? sleepIdx : 0, 0, 6, 1, applySleep);
      sl.fmt = fmtSleep; sl.alwaysApply = true;
      Item& src = addItem("Eingang", K_ENUM);
      src.getReq = dspi::REQ_GET_INPUT_SOURCE; src.setReq = dspi::REQ_SET_INPUT_SOURCE;
      src.mx = SRC_EDIT_MAX; src.labels = SRC_LABELS;
      Item& ps = localItem("Preset speichern", K_ENUM, st.preset, 0, 9, 1, applyPresetSave);
      ps.fmt = fmtPresetSlot; ps.alwaysApply = true;
      subItem("Einstellungen", P_SETTINGS);
      subItem("Status", P_STATUS);
      addItem("Schliessen", K_BACK);
      break;
    }
    case P_SOUND:
      dspiToggle("Loudness",  dspi::REQ_GET_LOUDNESS,  dspi::REQ_SET_LOUDNESS);
      dspiFloat ("Loudness-Staerke", dspi::REQ_GET_LOUDNESS_INT, dspi::REQ_SET_LOUDNESS_INT, 0, 0, 200, 10, "%");
      dspiToggle("Leveller",  dspi::REQ_GET_LEVELLER,  dspi::REQ_SET_LEVELLER);
      dspiToggle("Crossfeed", dspi::REQ_GET_CROSSFEED, dspi::REQ_SET_CROSSFEED);
      dspiToggle("EQ-Bypass", dspi::REQ_GET_BYPASS,    dspi::REQ_SET_BYPASS);
      dspiFloat ("Preamp",    dspi::REQ_GET_PREAMP,    dspi::REQ_SET_PREAMP, 0, -30, 12, 0.5f, "dB");
      dspiToggle("Psycho-Bass",  dspi::FX_PSYBASS_ENABLE, dspi::FX_PSYBASS_ENABLE);
      dspiToggle("Subharmonic",  dspi::FX_SUBHARM_ENABLE, dspi::FX_SUBHARM_ENABLE);
      dspiToggle("Roehre",       dspi::FX_TUBE_ENABLE,    dspi::FX_TUBE_ENABLE).f32 = true;
      dspiToggle("Stereo-Breite",dspi::FX_SPATIAL_ENABLE, dspi::FX_SPATIAL_ENABLE);
      if (st.platform == 1) dspiToggle("Upmixer", dspi::FX_UPMIX_ENABLE, dspi::FX_UPMIX_ENABLE).f32 = true;
      dspiToggle("LG Sound Sync",dspi::INPUT_LG_ENABLE,   dspi::INPUT_LG_ENABLE);
      addItem("Zurueck", K_BACK);
      break;
    case P_OUTPUTS:
      for (int o = 0; o < st.numOutputs && o < 16; o++) {
        if (!(st.outEnabled & (1u << o))) continue;
        snprintf(n, sizeof n, "Ausgang %d", o + 1);
        subItem(n, P_OUTPUT, o);
      }
      addItem("Zurueck", K_BACK);
      break;
    case P_OUTPUT:
      dspiToggle("Stumm", dspi::REQ_GET_OUTPUT_MUTE, dspi::REQ_SET_OUTPUT_MUTE, pageOut);
      dspiFloat ("Pegel", dspi::REQ_GET_OUTPUT_GAIN, dspi::REQ_SET_OUTPUT_GAIN, pageOut, -40, 12, 0.5f, "dB");
      dspiFloat ("Delay", dspi::REQ_GET_OUTPUT_DELAY, dspi::REQ_SET_OUTPUT_DELAY, pageOut, 0, 20, 0.1f, "ms");
      addItem("Zurueck", K_BACK);
      break;
    case P_TEST: {
      buildToneChannels();
      localItem("Testton", K_TOGGLE, tt.running, 0, 1, 1, applyToneOnOff);
      Item& sg = localItem("Signal", K_ENUM, tt.signal, 0, 4, 1, applyToneSignal); sg.labels = TT_SIGNALS;
      Item& fq = localItem("Frequenz (Sinus)", K_ENUM, tt.freqIdx, 0, 7, 1, applyToneFreq); fq.fmt = fmtToneFreq;
      Item& lv = localItem("Pegel", K_FLOAT, tt.level, -60, 0, 2, applyToneLevel); lv.unit = "dBFS"; lv.live = false;
      Item& ch = localItem("Kanal", K_ENUM, tt.chan, 0, ttNumChan - 1, 1, applyToneChan); ch.fmt = fmtToneChan;
      addItem("Zurueck", K_BACK);
      break;
    }
    case P_SETTINGS: {
      Item& bl = localItem("Helligkeit", K_FLOAT, cfg.brightness, 10, 100, 10, applyBrightnessItem); bl.unit = "%";
      Item& sb = localItem("Standby nach", K_ENUM, cfg.standbyIdx, 0, 5, 1, applyStandbyIdx); sb.labels = STANDBY_LABELS;
      Item& sh = localItem("Standby-Helligkeit", K_FLOAT, cfg.standbyBright, 0, 50, 5, applyStandbyBright); sh.unit = "%";
      Item& nl = localItem("Nacht-Limit", K_FLOAT, cfg.nightLimit, -50, 0, 1, applyNightLimit); nl.unit = "dB"; nl.live = false;
      Item& ly = localItem("Homescreen", K_ENUM, laySlot, 0, lay::SLOTS, 1, [](Item& it) {
        int want = (int)it.val;
        layActivate(want); it.val = laySlot;
        if (laySlot != want) showToast("Layout ist leer");
      });
      ly.labels = layNameList;
      localItem("WLAN-Setup-Hotspot", K_TOGGLE, apMode, 0, 1, 1, applyWifiSetup);
      addItem("Zurueck", K_BACK);
      break;
    }
    case P_EQCH: {
      localItem("Kanaele gekoppelt", K_TOGGLE, eqLink, 0, 1, 1, [](Item& it) { eqLink = it.val; });
      int nIn = numInputChannels();
      Item& l = addItem("Eingang L", K_ACTION); l.wVal = 0; l.apply = openEqFromMenu;
      Item& r = addItem("Eingang R", K_ACTION); r.wVal = 1; r.apply = openEqFromMenu;
      for (int o = 0; o < st.numOutputs && o < 16; o++) {
        if (!(st.outEnabled & (1u << o))) continue;
        snprintf(n, sizeof n, "Ausgang %d", o + 1);
        Item& it = addItem(n, K_ACTION); it.wVal = nIn + o; it.apply = openEqFromMenu;
      }
      addItem("Zurueck", K_BACK);
      break;
    }
    case P_RADIO: {
      localItem("Radio", K_TOGGLE, radioP.on(), 0, 1, 1, applyRadioOnOff);
      if (radioP.count()) {
        Item& s = localItem("Sender", K_ENUM, radioP.current(), 0, radioP.count() - 1, 1, applyRadioStation);
        s.labels = radioP.nameList(); s.alwaysApply = true;
      }
      Item& stt = addItem("Status", K_INFO); stt.fmt = fmtRadioStatus;
      Item& rg = localItem("Pegel", K_FLOAT, radioP.gainDbValue(), -12, 0, 0.5f, applyRadioGain); rg.unit = "dB";
      localItem("Eingang automatisch", K_TOGGLE, radioP.autoIn(), 0, 1, 1, applyRadioAuto);
      addItem("Zurueck", K_BACK);
      break;
    }
    case P_STATUS:
      infoItem("Firmware", 0);
      infoItem("Temperatur", 1);
      infoItem("CPU-Last", 2);
      infoItem("Samplerate", 3);
      infoItem("Puffer", 4);
      infoItem("Takt / Spannung", 5);
      infoItem("WLAN", 6);
      infoItem("Signal", 7);
      infoItem("MQTT", 8);
      infoItem("Laufzeit", 9);
      addItem("Zurueck", K_BACK);
      break;
    default: break;
  }
}

void readPageValues() {
  if (page == P_TEST) {  // laeuft der Generator noch? (stoppt z. B. bei Preset-Wechsel)
    uint8_t s[16]; uint16_t n = 0;
    if (dspiLink.get(dspi::REQ_SIGGEN_GET_STATUS, 0, s, 16, &n) == dspi::ST_OK && n >= 2) {
      tt.running = s[1] != 0;
      items[0].val = tt.running;
    }
  }
  if (page == P_STATUS) readStatusInfo();
  for (int i = 0; i < numItems; i++) {
    Item& it = items[i];
    if (!it.getReq) continue;
    if (it.kind == K_FLOAT) {
      float f; it.ok = dspiLink.getFloat(it.getReq, it.wVal, &f) == dspi::ST_OK;
      if (it.ok) it.val = f;
    } else if (it.f32) {
      float f; it.ok = dspiLink.getFloat(it.getReq, it.wVal, &f) == dspi::ST_OK;
      if (it.ok) it.val = f != 0;
    } else {
      uint8_t u; it.ok = dspiLink.getU8(it.getReq, it.wVal, &u) == dspi::ST_OK;
      if (it.ok) it.val = u;
    }
  }
}

void sendItem(Item& it) {
  if (it.apply) { it.apply(it); return; }
  if (!it.setReq) return;
  if (it.kind == K_FLOAT) {
    setDspiFloat(it.setReq, it.wVal, it.val);
  } else if (it.f32) {
    dspiLink.setFloat(it.setReq, it.wVal, it.val ? 1.0f : 0.0f);
  } else {
    uint8_t u = (uint8_t)it.val;
    dspiLink.set(it.setReq, it.wVal, &u, 1);
  }
  if (it.setReq == dspi::REQ_SET_LOUDNESS) st.loudness = it.val;
  if (it.setReq == dspi::REQ_SET_LEVELLER) st.leveller = it.val;
}

void formatValue(const Item& it, char* out, size_t len) {
  out[0] = 0;
  if (it.kind == K_SUB || it.kind == K_ACTION) { snprintf(out, len, ">"); return; }
  if (it.kind == K_BACK) return;
  if (!it.ok) { snprintf(out, len, "--"); return; }
  if (it.fmt) { it.fmt(it, out, len); return; }
  switch (it.kind) {
    case K_TOGGLE: snprintf(out, len, it.val ? "AN" : "AUS"); break;
    case K_FLOAT:
      if (!strcmp(it.unit, "dB")) snprintf(out, len, "%+.1f dB", it.val);
      else if (it.step < 1) snprintf(out, len, "%.1f %s", it.val, it.unit);
      else snprintf(out, len, "%.0f %s", it.val, it.unit);
      break;
    case K_ENUM: {
      int v = (int)it.val;
      snprintf(out, len, "%s", (it.labels && v >= 0) ? it.labels[v] : "?");
      break;
    }
    default: break;
  }
}

void enterPage(Page p, uint16_t param, int sel) {
  page = p;
  if (p == P_OUTPUT) pageOut = (uint8_t)param;
  buildPage();
  readPageValues();
  menuSel = constrain(sel, 0, numItems - 1); menuTop = 0;
  menuEdit = false; menuPending = false;
  dirty = true;
}

void openMenu() {
  screen = SCR_MENU;
  memset(retSel, 0, sizeof retSel);
  enterPage(P_MAIN, 0, 0);
  menuLastInput = millis();
  readDetents();
}

void closeMenu() {
  if (menuPending) { sendItem(items[menuSel]); menuPending = false; }
  if (tt.running) stopTone();  // Testton nie unbeaufsichtigt weiterlaufen lassen
  screen = SCR_MAIN; menuEdit = false;
  saveSettings();
  readDetents();
  volTarget = NAN;
  pollState(); pollSource();
  dirty = true;
}

void goBack() {
  if (page == P_MAIN) { closeMenu(); return; }
  if (page == P_SETTINGS) saveSettings();
  Page parent = PAGE_PARENT[page];
  enterPage(parent, pageOut, retSel[parent]);
}

void menuActivate() {
  Item& it = items[menuSel];
  switch (it.kind) {
    case K_TOGGLE:
      if (!it.ok) return;
      it.val = it.val ? 0 : 1; sendItem(it); break;
    case K_FLOAT: case K_ENUM:
      if (!it.ok) return;
      if (!menuEdit) { menuEdit = true; editOrig = it.val; break; }
      if (menuPending || it.alwaysApply || (!it.live && it.val != editOrig)) sendItem(it);
      menuPending = false; menuEdit = false;
      if (it.setReq == dspi::REQ_SET_INPUT_SOURCE) { delay(200); pollSource(); }  // Wechsel laeuft verzoegert
      break;
    case K_SUB:
      retSel[page] = menuSel;
      enterPage(it.target, it.wVal, 0);
      return;
    case K_BACK: goBack(); return;
    case K_INFO: return;
    case K_ACTION: retSel[page] = menuSel; if (it.apply) it.apply(it); return;
  }
  dirty = true;
}

void menuCancelEdit() {
  Item& it = items[menuSel];
  if (it.val != editOrig) {
    it.val = editOrig;
    if (it.live) sendItem(it);  // bereits live gesendeten Wert zuruecknehmen
  }
  menuEdit = false; menuPending = false; dirty = true;
}

void menuLoop(uint32_t now) {
  int d = readDetents();
  if (d) {
    menuLastInput = now;
    if (menuEdit) {
      Item& it = items[menuSel];
      it.val = constrain(it.val + d * it.step, it.mn, it.mx);
      if (it.live) menuPending = true;
    } else {
      menuSel = constrain(menuSel + d, 0, numItems - 1);
    }
    dirty = true;
  }
  // Live-Werte (Pegel, Delay, Helligkeit ...) gedrosselt senden. Auswahllisten wie
  // Eingang oder Preset-Slot erst beim Bestaetigen.
  if (menuPending && now - menuLastSend > 80) {
    menuLastSend = now;
    sendItem(items[menuSel]);
    menuPending = false;
  }

  BtnEv e = btnEnc.poll();
  if (e == EV_SHORT) { menuLastInput = now; menuActivate(); }
  else if (e == EV_LONG) { menuLastInput = now; if (menuEdit) menuCancelEdit(); else goBack(); }
  if (screen != SCR_MENU) return;
  if (btnPrev.poll() == EV_SHORT) {
    menuLastInput = now;
    if (menuEdit) menuCancelEdit(); else goBack();
  }
  if (screen != SCR_MENU) return;
  if (btnNext.poll() == EV_SHORT && !menuEdit) {
    menuLastInput = now;
    menuSel = (menuSel + 1) % numItems; dirty = true;
  }
  static uint32_t lastTick = 0;
  if (page == P_STATUS && now - lastStatusRead > 1000) { readStatusInfo(); dirty = true; }
  if (page == P_RADIO && !menuEdit) {
    static uint32_t seen = 0;
    if (radioP.version() != seen) { seen = radioP.version(); items[0].val = radioP.on(); dirty = true; }
    if (numItems > 1 && items[1].kind == K_ENUM) items[1].val = radioP.current();
  }
  if (page == P_MAIN && sleepT.endMs && now - lastTick > 1000) { lastTick = now; dirty = true; }  // Restzeit
  if (toast[0] && now > toastUntil) { toast[0] = 0; dirty = true; }
  if (now - menuLastInput > MENU_TIMEOUT_MS && !tt.running) closeMenu();
}

// ---------------- Netzwerk: WLAN, Setup-Hotspot, NTP, OTA, Web, MQTT ------
bool netStarted = false;   // NTP/OTA gestartet (nur im Heim-WLAN)
bool webStarted = false;
bool everConnected = false;
uint32_t staStart = 0, lastMqttTry = 0, lastMqttPub = 0;

bool timeValid(struct tm* t) {
  if (!netStarted) return false;
  return getLocalTime(t, 0) && t->tm_year > 120;
}

// ----- Gemeinsame Befehle fuer Web und MQTT -----
// Werte: Zahl, 0/1, true/false, on/off, toggle. Ausgaenge als "Nummer:Wert" (Nummer ab 1).
bool parseBool(const char* v, bool current) {
  if (!strcasecmp(v, "toggle")) return !current;
  return !strcasecmp(v, "1") || !strcasecmp(v, "true") || !strcasecmp(v, "on");
}

bool parseOutput(const char* v, uint8_t& out, const char*& rest) {
  int n = atoi(v);
  rest = strchr(v, ':');
  if (!rest || n < 1 || n > st.numOutputs) return false;
  rest++;
  out = n - 1;
  return true;
}

// Preamp gibt es ab 1.1.7 je Eingangskanal (wValue = Kanal) - das Bedienteil stellt alle gleich ein
void setDspiFloat(dspi::Cmd req, uint16_t wVal, float f) {
  if (req == dspi::ROUTE_PREAMP) {
    int nIn = st.platform ? 8 : 2;
    for (int c = 0; c < nIn; c++) dspiLink.setFloat(req, (uint16_t)c, f);
    return;
  }
  dspiLink.setFloat(req, wVal, f);
}
void setDspiU8(dspi::Cmd req, uint16_t wVal, uint8_t u) { dspiLink.set(req, wVal, &u, 1); }

// Alle Befehle fuer /api/cmd und <MQTT_BASE>/set/<befehl>
static const char* const CMD_KEYS[] = {
  "volume", "vol", "mute", "preset", "night", "sleep", "loudness", "leveller", "loudint", "crossfeed",
  "bypass", "preamp", "input", "outmute", "outgain", "outdelay", "tone", "tonesig", "tonefreq",
  "tonelevel", "tonechan", "savepreset", "bright", "standby", "standbybright", "nightlimit",
  "radio", "station", "radiostep", "radioauto", "radiogain", "layout", "matrix"};

// Eingaben pruefen, bevor sie an die DSPi gehen. ioBroker schickt z. B. "NaN" fuer
// leere Zahlen-Objekte; atof("NaN") waere NaN und wuerde die Lautstaerke zerschiessen.
bool isNum(const char* v) {
  char* e; float f = strtof(v, &e);
  while (*e == ' ') e++;
  return e != v && *e == 0 && isfinite(f);
}
bool isBoolVal(const char* v) {
  static const char* const ok[] = {"0", "1", "true", "false", "on", "off", "toggle"};
  for (const char* o : ok) if (!strcasecmp(v, o)) return true;
  return false;
}
bool validCommand(const char* key, const char* val) {
  static const char* const boolKeys[] = {"mute", "night", "loudness", "leveller", "crossfeed", "bypass", "tone", "radio", "radioauto", "matrix"};
  static const char* const outKeys[]  = {"outmute", "outgain", "outdelay"};
  for (const char* k : boolKeys) if (!strcmp(key, k)) return isBoolVal(val);
  for (const char* k : outKeys) if (!strcmp(key, k)) {
    const char* c = strchr(val, ':');
    if (!c) return false;
    char n[8]; size_t l = min((size_t)(c - val), sizeof n - 1); memcpy(n, val, l); n[l] = 0;
    return isNum(n) && (!strcmp(key, "outmute") ? isBoolVal(c + 1) : isNum(c + 1));
  }
  return isNum(val);   // alle anderen Befehle erwarten eine Zahl
}

bool handleCommand(const char* key, const char* val) {
  if (!validCommand(key, val)) {
    Serial.printf("Befehl verworfen: %s = \"%s\" (ungueltiger Wert)\n", key, val);
    return false;
  }
  // ---- Radio (geht auch ohne DSPi) ----
  if (!strcmp(key, "radio"))          { if (parseBool(val, radioP.on())) radioP.play(); else radioP.stop(); dirty = true; return true; }
  if (!strcmp(key, "station"))        { int i = atoi(val) - 1; if (i < 0 || i >= radioP.count()) return false; radioP.play(i); dirty = true; return true; }
  if (!strcmp(key, "radiostep"))      { int d = atoi(val); if (!d) return false; radioP.step(d < 0 ? -1 : 1); dirty = true; return true; }
  if (!strcmp(key, "radioauto"))      { radioP.setAutoInput(parseBool(val, radioP.autoIn())); return true; }
  if (!strcmp(key, "radiogain"))      { radioP.setGainDb(atof(val)); return true; }
  if (!strcmp(key, "layout"))         { int n = atoi(val); if (n < 0 || n > lay::SLOTS || !layUsed[n]) return false; layActivate(n); return true; }
  if (!strcmp(key, "matrix")) {      // Matrix-Regen: an = fuer alle Geraete (wenn Sync an), aus = Stopp
    if (parseBool(val, mxs.on)) { if (!mxs.on || mxs.fading) mxStart(true, mxcfg.dur, false); }
    else mxStopUser();
    return true;
  }
  if (!st.online) return false;
  uint8_t o; const char* rest;
  // ---- Bedienung ----
  if (!strcmp(key, "volume") || !strcmp(key, "vol")) setVolumeAbs(atof(val));
  else if (!strcmp(key, "mute"))     softMute(parseBool(val, st.mute));
  else if (!strcmp(key, "preset"))   loadPreset((uint8_t)(atoi(val) - 1));
  else if (!strcmp(key, "night"))    setNight(parseBool(val, night.on));
  else if (!strcmp(key, "sleep"))    startSleep((uint16_t)constrain(atoi(val), 0, 600));
  // ---- Klang ----
  else if (!strcmp(key, "loudness")) setDspiFlag(dspi::REQ_SET_LOUDNESS, parseBool(val, st.loudness));
  else if (!strcmp(key, "leveller")) setDspiFlag(dspi::REQ_SET_LEVELLER, parseBool(val, st.leveller));
  else if (!strcmp(key, "loudint"))  setDspiFloat(dspi::REQ_SET_LOUDNESS_INT, 0, constrain(atof(val), 0.0, 200.0));
  else if (!strcmp(key, "crossfeed")) { uint8_t u = 0; dspiLink.getU8(dspi::REQ_GET_CROSSFEED, 0, &u); setDspiU8(dspi::REQ_SET_CROSSFEED, 0, parseBool(val, u)); }
  else if (!strcmp(key, "bypass"))    { uint8_t u = 0; dspiLink.getU8(dspi::REQ_GET_BYPASS, 0, &u);    setDspiU8(dspi::REQ_SET_BYPASS, 0, parseBool(val, u)); }
  else if (!strcmp(key, "preamp"))   setDspiFloat(dspi::REQ_SET_PREAMP, 0, constrain(atof(val), -30.0, 12.0));
  else if (!strcmp(key, "input"))    { setDspiU8(dspi::REQ_SET_INPUT_SOURCE, 0, constrain(atoi(val), 0, SRC_EDIT_MAX)); delay(200); pollSource(); }
  // ---- Ausgaenge ----
  else if (!strcmp(key, "outmute")  && parseOutput(val, o, rest)) {
    uint8_t u = 0; dspiLink.getU8(dspi::REQ_GET_OUTPUT_MUTE, o, &u);
    setDspiU8(dspi::REQ_SET_OUTPUT_MUTE, o, parseBool(rest, u));
  }
  else if (!strcmp(key, "outgain")  && parseOutput(val, o, rest)) setDspiFloat(dspi::REQ_SET_OUTPUT_GAIN, o, constrain(atof(rest), -40.0, 12.0));
  else if (!strcmp(key, "outdelay") && parseOutput(val, o, rest)) setDspiFloat(dspi::REQ_SET_OUTPUT_DELAY, o, constrain(atof(rest), 0.0, 20.0));
  // ---- Testton ----
  else if (!strcmp(key, "tone")) {
    buildToneChannels();
    if (parseBool(val, tt.running)) { if (startTone()) toneFromWeb = true; } else stopTone();
  }
  else if (!strcmp(key, "tonesig"))   { tt.signal  = constrain(atoi(val), 0, 4); if (tt.running) sendToneConfig(); }
  else if (!strcmp(key, "tonefreq"))  { tt.freqIdx = constrain(atoi(val), 0, 7); if (tt.running) sendToneConfig(); }
  else if (!strcmp(key, "tonelevel")) { tt.level = constrain(atof(val), -60.0, 0.0); if (tt.running) sendToneConfig(); }
  else if (!strcmp(key, "tonechan"))  { buildToneChannels(); tt.chan = constrain(atoi(val), 0, ttNumChan - 1); if (tt.running) sendToneConfig(); }
  // ---- Presets ----
  else if (!strcmp(key, "savepreset")) { int s = atoi(val) - 1; if (s < 0 || s > 9) return false; savePreset(s); }
  // ---- Display ----
  else if (!strcmp(key, "bright"))        { cfg.brightness = constrain(atoi(val), 10, 100); applyBrightness(); saveSettings(); }
  else if (!strcmp(key, "standby"))       { cfg.standbyIdx = constrain(atoi(val), 0, 5); saveSettings(); }
  else if (!strcmp(key, "standbybright")) { cfg.standbyBright = constrain(atoi(val), 0, 50); applyBrightness(); saveSettings(); }
  else if (!strcmp(key, "nightlimit")) {
    cfg.nightLimit = constrain(atoi(val), -50, 0); saveSettings();
    if (night.on && st.volume > maxVolume()) setVolumeAbs(maxVolume());
  }
  else return false;
  dirty = true;
  return true;
}

// ----- Web: Zustand (schnell, alle 300 ms) -----
void sendState() {
  static char* buf = (char*)ps_malloc(6144);   // im PSRAM: internes RAM wird fuer HTTPS gebraucht
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 6144);
  float shown = isnan(volTarget) ? st.volume : volTarget;
  j.add("{");
  j.boolean("online", st.online);
  j.add("\"vol\":%.1f,\"min\":%.0f,\"max\":%.0f,", shown, VOL_MIN, maxVolume());
  j.boolean("mute", st.mute);
  j.add("\"preset\":%u,\"presets\":[", st.preset + 1);
  bool first = true;
  for (int s = 0; s < 10; s++) {
    if (!(st.presetMask & (1u << s))) continue;
    char esc[40]; jsonEscape(esc, sizeof esc, st.presetNames[s]);
    j.add("%s{\"n\":%d,\"name\":\"%s\"}", first ? "" : ",", s + 1, esc);
    first = false;
  }
  j.add("],");
  j.str("presetName", st.presetName);
  j.str("source", st.source);
  j.boolean("night", night.on);
  j.add("\"nightLimit\":%d,\"sleep\":%d,", (int)cfg.nightLimit, sleepRemainingMin());
  j.boolean("sleepFading", sleepT.fading);
  j.boolean("loudness", st.loudness);
  j.boolean("leveller", st.leveller);
  j.boolean("tone", tt.running);
  j.str("toneErr", toneErr);
  j.boolean("ap", apMode);
  j.add("\"cpu\":%u,", (unsigned)max(st.cpu0, st.cpu1));
  j.boolean("clip", (int32_t)(clipUntil - millis()) > 0);
  j.str("fw", st.fw);
  {
    char t[96], e[64]; radioP.title(t, sizeof t); radioP.error(e, sizeof e);
    j.add("\"radio\":{");
    j.boolean("on", radioP.on());
    j.str("state", radioP.stateText());
    j.add("\"st\":%d,\"buf\":%d,", radioP.current() + 1, radioP.bufferPct());
    j.str("name", radioP.stationName(radioP.current()));
    j.str("title", t);
    j.str("codec", radioP.codec());
    j.str("err", radioP.state() == radio::ERROR ? e : "", false);
    j.add("},");
  }
  // Pegel: alle Kanaele [Pegel, Spitze] (Eingaenge, dann Ausgaenge) und die Standardauswahl der Anzeige
  j.add("\"nIn\":%d,\"nOut\":%u,\"ch\":[", numChannels ? numInputs() : 2, st.numOutputs);
  for (int c = 0; c < numChannels && c < MAX_CH; c++) j.add("%s[%.1f,%.1f]", c ? "," : "", chl[c].lvl, chl[c].hold);
  j.add("],\"gr\":[");
  for (int o = 0; o < st.numOutputs && o < 16; o++) j.add("%s%.1f", o ? "," : "", limGR[o]);
  { uint32_t cm = 0, now = millis(); for (int c = 0; c < MAX_CH; c++) if (chClipped(c, now)) cm |= 1u << c; j.add("],\"clipCh\":%lu,", (unsigned long)cm); }
  jsonRta(j);
  jsonStates(j);
  jsonRain(j);
  j.add("\"wifi\":{\"st\":%d,\"rssi\":%d},\"mxGen\":%lu,", wifiState(), WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0, (unsigned long)matrixGen);
  j.str("dev", devName);
  j.add("\"meters\":[");
  for (int i = 0; i < numMeters; i++) j.add("%s{\"c\":%u,\"l\":\"%s\"}", i ? "," : "", meters[i].ch, meters[i].label);
  j.add("]}");
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", buf);
}

// ----- Web: alle Einstellungen (beim Laden und alle paar Sekunden) -----
void sendConfig() {
  static char* buf = (char*)ps_malloc(6144);   // im PSRAM: internes RAM wird fuer HTTPS gebraucht
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 6144);
  float f; uint8_t u;
  j.add("{");
  if (st.online) {
    j.add("\"loudint\":%.0f,", dspiLink.getFloat(dspi::REQ_GET_LOUDNESS_INT, &f) == dspi::ST_OK ? f : 100.0f);
    j.boolean("crossfeed", dspiLink.getU8(dspi::REQ_GET_CROSSFEED, 0, &u) == dspi::ST_OK && u);
    j.boolean("bypass", dspiLink.getU8(dspi::REQ_GET_BYPASS, 0, &u) == dspi::ST_OK && u);
    j.add("\"preamp\":%.1f,", dspiLink.getFloat(dspi::REQ_GET_PREAMP, &f) == dspi::ST_OK ? f : 0.0f);
    j.add("\"input\":%d,", dspiLink.getU8(dspi::REQ_GET_INPUT_SOURCE, 0, &u) == dspi::ST_OK ? u : 0);
    j.add("\"outputs\":[");
    bool first = true;
    for (int o = 0; o < st.numOutputs && o < 16; o++) {
      if (!(st.outEnabled & (1u << o))) continue;
      uint8_t m = 0; float g = 0, d = 0;
      dspiLink.getU8(dspi::REQ_GET_OUTPUT_MUTE, o, &m);
      dspiLink.getFloat(dspi::REQ_GET_OUTPUT_GAIN, o, &g);
      dspiLink.getFloat(dspi::REQ_GET_OUTPUT_DELAY, o, &d);
      j.add("%s{\"n\":%d,\"mute\":%s,\"gain\":%.1f,\"delay\":%.1f}", first ? "" : ",", o + 1, m ? "true" : "false", g, d);
      first = false;
    }
    j.add("],");
    // Testton-Status direkt vom Generator (stoppt z. B. beim Preset-Wechsel)
    uint8_t s[16]; uint16_t n = 0;
    if (dspiLink.get(dspi::REQ_SIGGEN_GET_STATUS, 0, s, 16, &n) == dspi::ST_OK && n >= 2) tt.running = s[1] != 0;
    readStatusInfo();
  }
  buildToneChannels();
  j.add("\"tone\":{");
  j.boolean("on", tt.running);
  j.add("\"sig\":%u,\"freq\":%u,\"level\":%.0f,\"chan\":%u,\"chans\":[\"alle\"", tt.signal, tt.freqIdx, tt.level, tt.chan);
  for (int i = 1; i < ttNumChan; i++) j.add(",\"Ausgang %d\"", ttChanOut[i] + 1);
  j.add("]},");
  j.add("\"slots\":[");
  for (int s = 0; s < 10; s++) {
    char esc[40]; jsonEscape(esc, sizeof esc, st.presetNames[s]);
    j.add("%s{\"n\":%d,\"used\":%s,\"name\":\"%s\"}", s ? "," : "", s + 1, (st.presetMask & (1u << s)) ? "true" : "false", esc);
  }
  j.add("],");
  {
    int nIn = numInputChannels();
    // Kanalnamen aus der DSPi ("Ausgang 3 – Hochton"), sonst Nummern
    char e0[40], e1[40], en[40];
    jsonEscape(e0, sizeof e0, chName(0) ? chName(0) : ""); jsonEscape(e1, sizeof e1, chName(1) ? chName(1) : "");
    j.add("\"fs\":%lu,\"eqch\":[{\"ch\":0,\"name\":\"Eingang L%s%s\"},{\"ch\":1,\"name\":\"Eingang R%s%s\"}",
          (unsigned long)(sinfo.rate ? sinfo.rate : 48000), e0[0] ? " – " : "", e0, e1[0] ? " – " : "", e1);
    for (int o = 0; o < st.numOutputs && o < 16; o++)
      if (st.outEnabled & (1u << o)) {
        jsonEscape(en, sizeof en, chName(nIn + o) ? chName(nIn + o) : "");
        j.add(",{\"ch\":%d,\"name\":\"Ausgang %d%s%s\",\"out\":%d}", nIn + o, o + 1, en[0] ? " – " : "", en, o + 1);
      }
    j.add("],\"chNames\":[");
    for (int c = 0; c < numChannels && c < MAX_CH; c++) { jsonEscape(en, sizeof en, chNames[c]); j.add("%s\"%s\"", c ? "," : "", en); }
    j.add("],\"srcNames\":[");
    for (int c = 0; c < 7; c++) { jsonEscape(en, sizeof en, srcNames[c]); j.add("%s\"%s\"", c ? "," : "", en); }
    j.add("],");
    if (rtaCentresOk) { j.add("\"rtaF\":["); for (int i = 0; i < RTA_BANDS; i++) j.add("%s%u", i ? "," : "", rtaCentre[i]); j.add("],"); }
  }
  j.boolean("notify", notifyOn);
  j.add("\"notifyCount\":%lu,\"volNoun\":%d,", (unsigned long)dspiLink.notifyCount, USE_MASTER_VOLUME ? 1 : 0);
  j.add("\"radio\":{");
  j.boolean("auto", radioP.autoIn());
  j.add("\"gain\":%.1f,", radioP.gainDbValue());
  j.add("\"stations\":[");
  for (int i = 0; i < radioP.count(); i++) {
    char esc[64]; jsonEscape(esc, sizeof esc, radioP.stationName(i));
    j.add("%s\"%s\"", i ? "," : "", esc);
  }
  j.add("]},");
  j.add("\"layout\":{\"active\":%d,", laySlot);
  j.boolean("fat", fatOk);
  j.add("\"slots\":[");
  for (int i = 0; i <= lay::SLOTS; i++) {
    char esc[48]; jsonEscape(esc, sizeof esc, layNames[i]);
    j.add("%s{\"n\":%d,\"name\":\"%s\",\"used\":%s}", i ? "," : "", i, esc, layUsed[i] ? "true" : "false");
  }
  j.add("]},");
  j.add("\"display\":{\"bright\":%u,\"standby\":%u,\"standbyBright\":%u,\"nightLimit\":%d},",
        cfg.brightness, cfg.standbyIdx, cfg.standbyBright, (int)cfg.nightLimit);
  j.add("\"net\":{");
  j.boolean("ap", apMode);
  j.str("apSsid", AP_SSID);
  j.str("ssid", ncfg.ssid);
  bool con = WiFi.status() == WL_CONNECTED;
  j.str("ip", con ? WiFi.localIP().toString().c_str() : "");
  j.add("\"rssi\":%d,", con ? WiFi.RSSI() : 0);
  const char* reason = wifiReasonText(wifiReason);
  j.str("wifiState", con ? "verbunden" : (!ncfg.ssid[0] ? "nicht eingerichtet" : (reason ? reason : "Fehler")));
  j.str("host", DEVICE_NAME);
  j.str("mqttHost", ncfg.mqttHost);
  j.add("\"mqttPort\":%u,", ncfg.mqttPort);
  j.str("mqttUser", ncfg.mqttUser);
  j.boolean("mqttHasPass", ncfg.mqttPass[0] != 0);
  j.str("mqttBase", ncfg.mqttBase);
  j.boolean("mqttAnnounce", ncfg.mqttAnnounce);
  j.boolean("mqttConnected", mqtt.connected(), false);
  j.add("},\"status\":{");
  j.str("fw", st.fw);
  j.str("bt", FW_VERSION);
  j.str("reset", resetText);
  j.add("\"temp\":%.1f,\"cpu0\":%u,\"cpu1\":%u,\"rate\":%lu,\"buf\":%d,\"clk\":%lu,\"coreV\":%.2f,\"uptime\":%lu}}",
        isnan(sinfo.tempC) ? 0.0f : sinfo.tempC, st.cpu0, st.cpu1, (unsigned long)sinfo.rate, sinfo.bufPct,
        (unsigned long)(sinfo.clkHz / 1000000), isnan(sinfo.coreV) ? 0.0f : sinfo.coreV, (unsigned long)(millis() / 1000));
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", buf);
}

// ----- Web: WLAN-Scan (laeuft asynchron, die Seite fragt nach) -----
void sendScan() {
  int16_t n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED) { WiFi.scanNetworks(true); n = WIFI_SCAN_RUNNING; }
  if (n == WIFI_SCAN_RUNNING) { web.send(200, "application/json", "{\"scanning\":true}"); return; }
  static char* buf = (char*)ps_malloc(2048);   // im PSRAM: internes RAM wird fuer HTTPS gebraucht
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 2048);
  j.add("{\"scanning\":false,\"nets\":[");
  int shown = 0;
  for (int i = 0; i < n && shown < 20; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool dup = false;  // gleiche SSID mehrfach (Mesh/Repeater) nur einmal zeigen
    for (int k = 0; k < i; k++) if (WiFi.SSID(k) == s) { dup = true; break; }
    if (dup) continue;
    char esc[80]; jsonEscape(esc, sizeof esc, s.c_str());
    j.add("%s{\"ssid\":\"%s\",\"rssi\":%d,\"ch\":%d,\"open\":%s}", shown ? "," : "", esc, WiFi.RSSI(i), WiFi.channel(i),
          WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false");
    shown++;
  }
  j.add("]}");
  WiFi.scanDelete();
  web.send(200, "application/json", buf);
}

// ----- Equalizer (parametrische Baender 0..9, Frequenzweiche 20..23 nur auf Ausgaengen) -----
constexpr int EQ_BANDS = 10, XO_BASE = 20, XO_BANDS = 4;

int numInputChannels() {  // Kanalindex: erst Eingaenge, dann Ausgaenge
  int nIn = numChannels ? numChannels - st.numOutputs : 2;
  return nIn < 2 ? 2 : nIn;
}

// FILTER.BAND (ab 1.1.7): wValue = (Kanal << 8) | Band, 16 Byte in beide Richtungen:
// Typ | Bypass | u16 Qp (Linkwitz-Transform, x512) | f32 Frequenz | f32 Q | f32 Gain
EqBand readEqBand(uint8_t ch, uint8_t band) {
  EqBand e; e.b = band;
  uint8_t p[16]; uint16_t n = 0;
  if (dspiLink.get(dspi::FILTER_BAND, (uint16_t)(ch << 8) | band, p, 16, &n) == dspi::ST_OK && n == 16) {
    e.t = p[0]; e.byp = p[1] == 1;
    e.qp = p[2] | (p[3] << 8);
    memcpy(&e.f, p + 4, 4); memcpy(&e.q, p + 8, 4); memcpy(&e.g, p + 12, 4);
  }
  return e;
}

bool writeEqBand(uint8_t ch, const EqBand& e) {
  uint8_t p[16];
  p[0] = e.t; p[1] = e.byp ? 1 : 0; p[2] = e.qp & 0xFF; p[3] = e.qp >> 8;  // Qp unveraendert zuruecksenden
  memcpy(p + 4, &e.f, 4); memcpy(p + 8, &e.q, 4); memcpy(p + 12, &e.g, 4);
  return dspiLink.set(dspi::FILTER_BAND, (uint16_t)(ch << 8) | e.b, p, sizeof p) == dspi::ST_OK;
}

void eqBandJson(Json& j, uint8_t ch, uint8_t band, bool comma) {
  EqBand e = readEqBand(ch, band);
  j.add("%s{\"b\":%u,\"t\":%u,\"f\":%.1f,\"q\":%.3f,\"g\":%.2f,\"byp\":%s}", comma ? "," : "",
        band, e.t, e.f, e.q, e.g, e.byp ? "true" : "false");
}

void sendEq() {
  static char* buf = (char*)ps_malloc(3072);   // im PSRAM: internes RAM wird fuer HTTPS gebraucht
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 3072);
  int ch = web.arg("ch").toInt();
  int nIn = numInputChannels();
  if (!st.online || ch < 0 || ch >= nIn + st.numOutputs) { web.send(400, "text/plain", "ungueltiger Kanal"); return; }
  j.add("{\"ch\":%d,\"bands\":[", ch);
  for (int b = 0; b < EQ_BANDS; b++) eqBandJson(j, ch, b, b > 0);
  j.add("],\"xo\":[");
  if (ch >= nIn) for (int b = 0; b < XO_BANDS; b++) eqBandJson(j, ch, XO_BASE + b, b > 0);
  j.add("]}");
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", buf);
}

// /api/eqset?ch=..&b=..&t=..&f=..&q=..&g=..&byp=0|1[&ch2=..]  (ch2 = gekoppelter Partnerkanal)
void handleEqSet() {
  int nIn = numInputChannels(), nCh = nIn + st.numOutputs;
  int b = web.arg("b").toInt(), t = web.arg("t").toInt();
  bool xo = b >= XO_BASE && b < XO_BASE + XO_BANDS;
  if (!st.online || (!(b >= 0 && b < EQ_BANDS) && !xo)) { web.send(400, "text/plain", "ungueltiges Band"); return; }
  if (t < 0 || t > 63 || t == 11) { web.send(400, "text/plain", "ungueltiger Filtertyp"); return; }
  float f = constrain(web.arg("f").toFloat(), 10.0f, 22000.0f);
  float q = constrain(web.arg("q").toFloat(), 0.1f, 30.0f);
  float g = constrain(web.arg("g").toFloat(), -24.0f, 24.0f);
  uint8_t byp = web.arg("byp").toInt() == 1 ? 1 : 0;
  int chans[2] = {(int)web.arg("ch").toInt(), web.hasArg("ch2") ? (int)web.arg("ch2").toInt() : -1};
  bool ok = false;
  for (int ch : chans) {
    if (ch < 0 || ch >= nCh || (xo && ch < nIn)) continue;
    EqBand e = readEqBand(ch, b);   // liefert u. a. das gespeicherte Qp
    e.b = b; e.t = t; e.byp = byp; e.f = f; e.q = q; e.g = g;
    ok |= writeEqBand(ch, e);
  }
  web.send(ok ? 200 : 400, "text/plain", ok ? "ok" : "fehlgeschlagen");
}

void markWeb() { lastWebPoll = millis(); }

// ---- Bild-Upload (PNG, im Browser schon passend verkleinert) ----
File imgUploadFile;
bool imgUploadOk = false;
const char* imgUploadErr = "";
void handleImgUpload() {
  HTTPUpload& up = web.upload();
  if (up.status == UPLOAD_FILE_START) {
    imgUploadOk = false; imgUploadErr = "Upload fehlgeschlagen";
    String n = up.filename;
    int sl = n.lastIndexOf('/'); if (sl >= 0) n = n.substring(sl + 1);
    String clean;
    for (char c : n) if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.') clean += c;
    if (!clean.endsWith(".png")) clean += ".png";
    if (clean.length() > 36) clean = clean.substring(clean.length() - 36);
    if (!fatOk) { imgUploadErr = "Kein Dateisystem"; return; }
    imgUploadFile = FFat.open("/img/" + clean, "w");
    if (!imgUploadFile) { imgUploadErr = "Datei konnte nicht angelegt werden"; return; }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (imgUploadFile) {
      if (up.totalSize > 400 * 1024) { imgUploadFile.close(); imgUploadErr = "Bild zu gross (max. 400 KB)"; return; }
      imgUploadFile.write(up.buf, up.currentSize);
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (imgUploadFile) { imgUploadFile.close(); imgUploadOk = up.totalSize <= 400 * 1024; }
    imgCacheClear();
    dirty = true;
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (imgUploadFile) imgUploadFile.close();
  }
}

void loadUiCfg() {
  uicfg.bg = prefs.getBool("uiBg", false);
  uicfg.gray = prefs.getBool("uiGray", false);
  uicfg.change = prefs.getUShort("uiChg", 60);
  uicfg.blur = prefs.getUChar("uiBlur", 2);
  uicfg.trans = prefs.getUChar("uiTr", 30);
  prefs.getString("uiPin", uicfg.pin, sizeof uicfg.pin);
}
void saveUiCfg() {
  prefs.putBool("uiBg", uicfg.bg); prefs.putBool("uiGray", uicfg.gray);
  prefs.putUShort("uiChg", uicfg.change); prefs.putUChar("uiBlur", uicfg.blur);
  prefs.putUChar("uiTr", uicfg.trans); prefs.putString("uiPin", uicfg.pin);
}

void sendOnline() {
  static char* buf = (char*)ps_malloc(768);   // im PSRAM: internes RAM wird fuer HTTPS gebraucht
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 768);
  const oupd::ReleaseInfo& r = fwUpd.info();
  j.add("{");
  j.str("repo", FW_REPO);
  j.str("current", FW_VERSION);
  j.boolean("daily", fwUpd.daily);
  j.boolean("checking", fwUpd.checking());
  if (fwUpd.everChecked()) j.add("\"checked_s\":%lu,", (unsigned long)fwUpd.checkedAgoS(millis()));
  if (r.version.length()) { j.str("latest", r.version.c_str()); j.add("\"size\":%lu,", (unsigned long)r.size); }
  if (fwUpd.error().length()) j.str("error", fwUpd.error().c_str());
  if (fwUpd.pendingVer.length()) j.str("installing", fwUpd.pendingVer.c_str());
  if (fwUpd.lastErr) { j.str("install_error", oupd::errText(fwUpd.lastErr)); j.str("install_version", fwUpd.lastErrVer.c_str()); }
  if (oupd::netDetail().length()) j.str("detail", oupd::netDetail().c_str());
  j.add("\"releases\":\"https://github.com/%s/releases\",", FW_REPO);
  j.boolean("newer", fwUpd.newer(), false);
  j.add("}");
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", buf);
}

// Fortschritt eines Firmware-Updates am Display (Online-Update und OTA)
void drawUpdateScreen(const char* title, int pct, const char* sub = nullptr) {
  spr.fillSprite(BG);
  spr.setTextDatum(MC_DATUM); spr.setTextFont(4); spr.setTextColor(ACC, BG);
  spr.drawString(title, 160, 70);
  spr.drawRoundRect(30, 100, 260, 14, 4, DIM);
  if (pct > 0) spr.fillRoundRect(30, 100, 260 * pct / 100, 14, 4, ACC);
  char t[48];
  if (sub) snprintf(t, sizeof t, "%s", sub); else snprintf(t, sizeof t, "%d %%", pct);
  spr.setTextFont(2); spr.setTextColor(TFT_LIGHTGREY, BG);
  spr.drawString(t, 160, 130);
  spr.pushSprite(0, 0);
}

// Angefordertes Online-Update ausfuehren (blockiert bis zum Neustart oder Fehler)
void runOnlineUpdate() {
  String v = fwUpd.pendingVer;
  otaActive = true;
  if (tt.running) stopTone();
  radioP.stop();
  standby = false; applyBrightness();
  struct tm t;
  bool tOk = timeValid(&t);
  char title[32]; snprintf(title, sizeof title, "Update auf %s", v.c_str());
  char note[24]; snprintf(note, sizeof note, "Online-Update %s", v.c_str()); noteRestart(note);
  fwUpd.install(v, tOk,
    [&](int pct) { drawUpdateScreen(title, pct, pct == 0 ? "lade von GitHub ..." : nullptr); },
    [&](const char* e) { drawUpdateScreen("Update fehlgeschlagen", 0, e); delay(3000); });
  // nur bei Fehler kommt die Funktion zurueck
  rstMagic = 0;
  fwUpd.pendingVer = "";
  otaActive = false;
  dirty = true;
}

void setupWeb() {
  if (webStarted) return;
  webStarted = true;
  web.on("/", HTTP_GET, []() { markWeb(); web.send(200, "text/html; charset=utf-8", WEB_PAGE); });
  web.on("/api/state", HTTP_GET, []() { markWeb(); lastWebMeters = millis(); sendState(); });
  web.on("/api/config", HTTP_GET, []() { markWeb(); sendConfig(); });
  web.on("/api/scan", HTTP_GET, []() { markWeb(); sendScan(); });
  web.on("/api/eq", HTTP_GET, []() { markWeb(); sendEq(); });
  web.on("/api/eqset", []() { markWeb(); handleEqSet(); });
  web.on("/api/cmd", []() {
    markWeb();
    bool any = false;
    for (const char* k : CMD_KEYS)
      if (web.hasArg(k)) any |= handleCommand(k, web.arg(k).c_str());
    if (!any) { web.send(400, "text/plain", "unbekannter Befehl oder DSPi offline"); return; }
    sendState();
  });
  // ---- Homescreen-Designer ----
  web.on("/api/layout", HTTP_GET, []() {
    markWeb();
    static lay::Layout L;
    int slot = web.arg("slot").toInt();
    if (slot < 0 || slot > lay::SLOTS) slot = 0;
    if (!slot || !fatOk || !lay::load(FFat, slot, L)) {
      lay::defaults(L);
      if (slot) snprintf(L.name, sizeof L.name, "Layout %d", slot);
    }
    String t; lay::serialize(L, t);
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "text/plain; charset=utf-8", t);
  });
  web.on("/api/layout/preview", HTTP_POST, []() {
    markWeb();
    if (web.hasArg("end")) { layPreviewUntil = 0; dirty = true; web.send(200, "text/plain", "ok"); return; }
    char err[64] = "";
    if (!lay::parse(web.arg("l").c_str(), layPreview, err, sizeof err)) { web.send(400, "text/plain; charset=utf-8", err); return; }
    layPreviewUntil = millis() + 60000;   // ohne neue Vorschau nach 60 s zurueck zum gespeicherten Layout
    if (standby) wake();
    lastActivity = millis();
    if (screen == SCR_MENU) closeMenu();
    dirty = true;
    web.send(200, "text/plain", "ok");
  });
  web.on("/api/layout/save", HTTP_POST, []() {
    markWeb();
    static lay::Layout L;
    int slot = web.arg("slot").toInt();
    char err[64] = "";
    if (!fatOk) { web.send(400, "text/plain; charset=utf-8", "Kein Dateisystem (Partitionsschema mit FATFS waehlen)"); return; }
    if (slot < 1 || slot > lay::SLOTS) { web.send(400, "text/plain; charset=utf-8", "Speicherplatz 1-4 waehlen"); return; }
    if (!lay::parse(web.arg("l").c_str(), L, err, sizeof err)) { web.send(400, "text/plain; charset=utf-8", err); return; }
    if (!lay::save(FFat, slot, L)) { web.send(500, "text/plain; charset=utf-8", "Speichern fehlgeschlagen"); return; }
    layRefreshNames();
    layPreviewUntil = 0;
    layActivate(slot);
    web.send(200, "text/plain; charset=utf-8", "gespeichert und aktiviert");
  });
  web.on("/api/layout/delete", HTTP_POST, []() {
    markWeb();
    int slot = web.arg("slot").toInt();
    if (!fatOk || slot < 1 || slot > lay::SLOTS) { web.send(400, "text/plain", "ungueltig"); return; }
    FFat.remove(lay::path(slot));
    layRefreshNames();
    if (laySlot == slot) layActivate(0);
    web.send(200, "text/plain; charset=utf-8", "geloescht");
  });
  web.on("/api/imgs", HTTP_GET, []() {
    markWeb();
    static char buf[2048];
    Json j(buf, sizeof buf);
    j.add("{");
    j.boolean("fat", fatOk);
    j.add("\"free\":%lu,\"imgs\":[", fatOk ? (unsigned long)FFat.freeBytes() : 0UL);
    if (fatOk) {
      File d = FFat.open("/img");
      bool first = true;
      if (d) for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        char esc[64]; jsonEscape(esc, sizeof esc, f.name());
        int w = 0, h = 0; char pth[56]; snprintf(pth, sizeof pth, "/img/%s", f.name()); pngSize(pth, w, h);
        j.add("%s{\"n\":\"%s\",\"s\":%u,\"w\":%d,\"h\":%d}", first ? "" : ",", esc, (unsigned)f.size(), w, h);
        first = false;
      }
    }
    j.add("]}");
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "application/json", buf);
  });
  web.on("/api/img", HTTP_GET, []() {
    String n = web.arg("n");
    if (!fatOk || n.indexOf('/') >= 0 || n.indexOf("..") >= 0) { web.send(404, "text/plain", ""); return; }
    File f = FFat.open("/img/" + n, "r");
    if (!f) { web.send(404, "text/plain", ""); return; }
    web.streamFile(f, "image/png");
    f.close();
  });
  web.on("/api/img", HTTP_POST, []() {
    markWeb();
    web.send(imgUploadOk ? 200 : 400, "text/plain; charset=utf-8", imgUploadOk ? "hochgeladen" : imgUploadErr);
  }, handleImgUpload);
  web.on("/api/imgdel", HTTP_POST, []() {
    markWeb();
    String n = web.arg("n");
    if (!fatOk || !n.length() || n.indexOf('/') >= 0 || n.indexOf("..") >= 0) { web.send(400, "text/plain", "ungueltig"); return; }
    FFat.remove("/img/" + n);
    imgCacheClear();
    dirty = true;
    web.send(200, "text/plain; charset=utf-8", "geloescht");
  });

  // Senderliste als Text: eine Zeile pro Sender, "Name | URL"
  web.on("/api/radiolist", HTTP_GET, []() {
    markWeb(); String t; radioP.listText(t);
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "text/plain; charset=utf-8", t);
  });
  web.on("/api/radiolist", HTTP_POST, []() {
    markWeb();
    char err[80] = "";
    int n = radioP.setListText(web.arg("list").c_str(), err, sizeof err);
    if (n < 0) { web.send(400, "text/plain; charset=utf-8", err); return; }
    dirty = true;
    web.send(200, "text/plain; charset=utf-8", String(n) + " Sender gespeichert");
  });
  web.on("/api/wifi", HTTP_POST, []() {
    markWeb();
    String s = web.arg("ssid"), p = web.arg("pass");
    if (!s.length() || s.length() > 32 || p.length() > 64) { web.send(400, "text/plain", "SSID fehlt oder zu lang"); return; }
    if (!web.hasArg("keep")) strncpy(ncfg.pass, p.c_str(), sizeof ncfg.pass - 1);  // "keep" = altes Passwort behalten
    strncpy(ncfg.ssid, s.c_str(), sizeof ncfg.ssid - 1);
    saveNetCfg();
    web.send(200, "text/plain", "gespeichert, Neustart");
    restartAt = millis() + 1500;  // Antwort erst noch rausschicken
  });
  web.on("/api/mqtt", HTTP_POST, []() {
    markWeb();
    strncpy(ncfg.mqttHost, web.arg("host").c_str(), sizeof ncfg.mqttHost - 1);
    strncpy(ncfg.mqttUser, web.arg("user").c_str(), sizeof ncfg.mqttUser - 1);
    if (web.hasArg("pass") && web.arg("pass").length()) strncpy(ncfg.mqttPass, web.arg("pass").c_str(), sizeof ncfg.mqttPass - 1);
    if (web.hasArg("clearpass")) ncfg.mqttPass[0] = 0;
    String base = web.arg("base"); base.trim();
    strncpy(ncfg.mqttBase, base.length() ? base.c_str() : "dspi", sizeof ncfg.mqttBase - 1);
    ncfg.mqttPort = web.arg("port").toInt() > 0 ? web.arg("port").toInt() : 1883;
    if (web.hasArg("announce")) ncfg.mqttAnnounce = web.arg("announce") == "1";
    saveNetCfg();
    mqtt.disconnect();
    mqtt.setServer(ncfg.mqttHost, ncfg.mqttPort);
    lastMqttTry = 0;
    web.send(200, "text/plain", "gespeichert");
  });
  // ---- Oberflaeche (Hintergrundbild) ----
  web.on("/api/ui", HTTP_GET, []() {
    markWeb();
    char b[200], pin[48]; jsonEscape(pin, sizeof pin, uicfg.pin);
    snprintf(b, sizeof b, "{\"bg\":%s,\"change\":%u,\"blur\":%u,\"gray\":%s,\"trans\":%u,\"pin\":\"%s\"}",
             uicfg.bg ? "true" : "false", uicfg.change, uicfg.blur, uicfg.gray ? "true" : "false", uicfg.trans, pin);
    web.sendHeader("Cache-Control", "no-store");
    web.send(200, "application/json", b);
  });
  web.on("/api/ui", HTTP_POST, []() {
    markWeb();
    if (web.hasArg("bg")) uicfg.bg = web.arg("bg") == "1";
    if (web.hasArg("gray")) uicfg.gray = web.arg("gray") == "1";
    if (web.hasArg("change")) uicfg.change = constrain(web.arg("change").toInt(), 0, 1440);
    if (web.hasArg("blur")) uicfg.blur = constrain(web.arg("blur").toInt(), 0, 10);
    if (web.hasArg("trans")) uicfg.trans = constrain(web.arg("trans").toInt(), 0, 100);
    if (web.hasArg("pin")) {
      String p = web.arg("pin"); String clean;
      for (char c : p) if (isalnum((unsigned char)c)) clean += c;   // nur Buchstaben/Ziffern (Teil der Bild-URL)
      strncpy(uicfg.pin, clean.c_str(), sizeof uicfg.pin - 1); uicfg.pin[sizeof uicfg.pin - 1] = 0;
    }
    saveUiCfg();
    web.send(200, "text/plain", "ok");
  });
  // ---- Firmware-Update von GitHub ----
  web.on("/api/online", HTTP_GET, []() { markWeb(); sendOnline(); });
  web.on("/api/history", HTTP_GET, []() { markWeb(); sendHistory(); });
  setupWebExtras();
  mxSetupWeb();
  web.on("/api/online", HTTP_POST, []() {
    markWeb();
    String a = web.arg("action");
    if (web.hasArg("daily")) fwUpd.setDaily(web.arg("daily") == "1");
    if (a == "check") fwUpd.checkNow();
    else if (a == "install") {
      String v = web.arg("version");
      if (!v.length() || v.length() > 12) { web.send(400, "text/plain", "Version fehlt"); return; }
      fwUpd.pendingVer = v;
      fwUpd.lastErr = 0;
      web.send(200, "text/plain", "Update startet");
      return;
    }
    web.send(200, "text/plain", "ok");
  });
  // Im Setup-Hotspot leitet jede unbekannte Adresse auf die Einrichtungsseite um.
  // So oeffnen Handys das "Captive Portal" automatisch.
  web.onNotFound([]() {
    if (apMode) {
      web.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
      web.send(302, "text/plain", "");
    } else {
      web.send(404, "text/plain", "nicht gefunden");
    }
  });
  web.begin();
}

void setupOta() {
  ArduinoOTA.setHostname(DEVICE_NAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {
    otaActive = true;
    if (tt.running) stopTone();
    radioP.stop();
    standby = false; applyBrightness();
    spr.fillSprite(BG);
    spr.setTextDatum(MC_DATUM); spr.setTextFont(4); spr.setTextColor(ACC, BG);
    spr.drawString("Update ...", 160, 70);
    spr.drawRoundRect(30, 100, 260, 14, 4, DIM);
    spr.pushSprite(0, 0);
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    static int lastPct = -1;
    int pct = total ? (int)((uint64_t)done * 100 / total) : 0;
    if (pct == lastPct) return;
    lastPct = pct;
    spr.fillRoundRect(30, 100, 260 * pct / 100, 14, 4, ACC);
    spr.fillRect(120, 120, 80, 20, BG);
    char t[8]; snprintf(t, sizeof t, "%d %%", pct);
    spr.setTextDatum(MC_DATUM); spr.setTextFont(2); spr.setTextColor(TFT_LIGHTGREY, BG);
    spr.drawString(t, 160, 130);
    spr.pushSprite(0, 0);
  });
  ArduinoOTA.onEnd([]() {
    noteRestart("OTA-Update");
    spr.fillSprite(BG); spr.setTextDatum(MC_DATUM); spr.setTextFont(4); spr.setTextColor(ACC, BG);
    spr.drawString("Fertig, Neustart", 160, 85); spr.pushSprite(0, 0);
  });
  ArduinoOTA.onError([](ota_error_t e) {
    otaActive = false;
    char t[32]; snprintf(t, sizeof t, "Update-Fehler %d", (int)e);
    showToast(t); dirty = true;
  });
  ArduinoOTA.begin();               // startet auch mDNS mit DEVICE_NAME
  MDNS.addService("http", "tcp", 80);
}

// ----- MQTT -----
void mqttTopic(char* out, size_t n, const char* sub) { snprintf(out, n, "%s/%s", ncfg.mqttBase, sub); }

uint32_t mqttIgnoreUntil = 0;   // kurz nach dem Verbinden: gespeicherte/zurueckgespiegelte Befehle ignorieren

void onMqtt(char* topic, uint8_t* payload, unsigned int len) {
  char val[32];
  len = min(len, (unsigned int)sizeof val - 1);
  memcpy(val, payload, len); val[len] = 0;
  char prefix[48]; mqttTopic(prefix, sizeof prefix, "set/");
  size_t pl = strlen(prefix);
  if (strncmp(topic, prefix, pl)) return;
  // Leere Werte (unsere eigene Ankuendigung, ioBroker-Leerobjekte) schalten nichts
  if (!val[0] || !strcasecmp(val, "null") || !strcasecmp(val, "undefined") || !strcasecmp(val, "nan")) return;
  // Direkt nach dem Verbinden schickt der Broker gespeicherte (retained) Werte bzw. das
  // Echo der Ankuendigung. Die sind keine Bedienung -> verwerfen.
  if ((int32_t)(millis() - mqttIgnoreUntil) < 0) {
    Serial.printf("MQTT: ignoriere %s = %s (kurz nach Verbindungsaufbau)\n", topic, val);
    return;
  }
  Serial.printf("MQTT: %s = %s\n", topic, val);
  handleCommand(topic + pl, val);
}

void mqttPublish(const char* sub, const char* val) {
  char t[64]; mqttTopic(t, sizeof t, sub);
  mqtt.publish(t, val, true);
}

struct MqttCache {
  float vol = NAN;
  int mute = -1, preset = -1, night = -1, sleep = -1, loud = -1, lev = -1, online = -1, clip = -1, matrix = -1;
  char src[40] = "\x01";
  char pname[33] = "\x01";
  int radio = -1;
  char rname[32] = "\x01";
  char rtitle[96] = "\x01";
};
MqttCache mqc;

void pubBool(const char* sub, int& cached, bool now) {
  if (cached != (int)now) { mqttPublish(sub, now ? "true" : "false"); cached = now; }
}

// Veroeffentlicht nur geaenderte Werte (retained), force = alles neu senden.
void mqttPublishState(bool force) {
  if (force) mqc = MqttCache();
  char v[40];
  if (isnan(mqc.vol) || fabsf(st.volume - mqc.vol) >= 0.05f) {
    snprintf(v, sizeof v, "%.1f", st.volume); mqttPublish("volume", v); mqc.vol = st.volume;
  }
  pubBool("dspi_online", mqc.online, st.online);
  pubBool("mute", mqc.mute, st.mute);
  pubBool("night", mqc.night, night.on);
  pubBool("loudness", mqc.loud, st.loudness);
  pubBool("leveller", mqc.lev, st.leveller);
  pubBool("clip", mqc.clip, (int32_t)(clipUntil - millis()) > 0);
  pubBool("matrix", mqc.matrix, mxs.on && !mxs.fading);
  if (mqc.preset != st.preset + 1) {
    snprintf(v, sizeof v, "%d", st.preset + 1); mqttPublish("preset", v); mqc.preset = st.preset + 1;
  }
  if (strcmp(mqc.pname, st.presetName)) { mqttPublish("preset_name", st.presetName); strcpy(mqc.pname, st.presetName); }
  if (strcmp(mqc.src, st.source)) { mqttPublish("source", st.source); strcpy(mqc.src, st.source); }
  pubBool("radio", mqc.radio, radioP.on());
  const char* rn = radioP.on() ? radioP.stationName(radioP.current()) : "";
  if (strcmp(mqc.rname, rn)) { mqttPublish("radio_station", rn); strlcpy(mqc.rname, rn, sizeof mqc.rname); }
  char rt[96] = ""; if (radioP.on()) radioP.title(rt, sizeof rt);
  if (strcmp(mqc.rtitle, rt)) { mqttPublish("radio_title", rt); strlcpy(mqc.rtitle, rt, sizeof mqc.rtitle); }
  int sl = sleepRemainingMin();
  if (mqc.sleep != sl) { snprintf(v, sizeof v, "%d", sl); mqttPublish("sleep", v); mqc.sleep = sl; }
}

// Meldet jedes Befehls-Topic einmal mit leerem Wert (nicht retained). ioBroker legt dadurch
// die Objekte unter <base>.set.* an, die man dann direkt beschreiben kann. Das Bedienteil
// ignoriert leere Werte, es wird also nichts geschaltet.
void mqttAnnounceSetTopics() {
  for (const char* k : CMD_KEYS) {
    if (!strcmp(k, "vol")) continue;   // nur Kurzform von volume
    char t[64]; snprintf(t, sizeof t, "%s/set/%s", ncfg.mqttBase, k);
    mqtt.publish(t, "", false);
    mqtt.loop();
  }
}

void mqttLoop(uint32_t now) {
  if (!ncfg.mqttHost[0]) return;
  if (!mqtt.connected()) {
    if (lastMqttTry && now - lastMqttTry < 30000) return;
    lastMqttTry = now;
    char will[64]; mqttTopic(will, sizeof will, "status");
    bool ok = ncfg.mqttUser[0]
      ? mqtt.connect(DEVICE_NAME, ncfg.mqttUser, ncfg.mqttPass, will, 0, true, "offline")
      : mqtt.connect(DEVICE_NAME, will, 0, true, "offline");
    if (!ok) return;
    mqtt.publish(will, "online", true);
    char sub[64]; mqttTopic(sub, sizeof sub, "set/#");
    mqttIgnoreUntil = millis() + 3000;
    mqtt.subscribe(sub);
    mqttPublishState(true);
    if (ncfg.mqttAnnounce) mqttAnnounceSetTopics();
    mqttIgnoreUntil = millis() + 3000;
  }
  mqtt.loop();
  if (now - lastMqttPub > 500) { lastMqttPub = now; mqttPublishState(false); }
}

// ----- Setup-Hotspot (WLAN-Manager) -----
void startSetupAP() {
  if (apMode) return;
  Serial.printf("Starte Setup-Hotspot \"%s\"\n", AP_SSID);
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false);
  WiFi.mode(WIFI_AP_STA);   // STA bleibt an, damit der Netzwerk-Scan funktioniert
  WiFi.softAP(AP_SSID, AP_PASSWORD[0] ? AP_PASSWORD : nullptr);
  dns.start(53, "*", WiFi.softAPIP());
  apMode = true;
  apStart = millis();
  setupWeb();
  dirty = true;
}

void netSetup() {
  loadNetCfg();
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) {
    uint8_t r = info.wifi_sta_disconnected.reason;
    Serial.printf("WLAN getrennt, Grund %u (%s)\n", r, WiFi.disconnectReasonName((wifi_err_reason_t)r));
    // 36 (STA_LEAVING) und 8 (ASSOC_LEAVE) loest der Treiber beim Neuverbinden selbst aus;
    // die wuerden den eigentlichen Grund ueberschreiben.
    if (r != 36 && r != 8) wifiReason = r;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) {
    wifiReason = 0;
    Serial.printf("WLAN verbunden, IP %s\n", WiFi.localIP().toString().c_str());
  }, ARDUINO_EVENT_WIFI_STA_GOT_IP);

  WiFi.setHostname(DEVICE_NAME);
  mqtt.setCallback(onMqtt);
  mqtt.setBufferSize(512);
  mqtt.setSocketTimeout(2);
  // Verbindungsaufbau blockiert; bei nicht erreichbarem Broker sonst 3 s Haenger.
  // Im LAN reicht ein kurzes Timeout locker. MQTT-Host am besten als IP eintragen.
  mqttNet.setConnectionTimeout(800);
  mqtt.setServer(ncfg.mqttHost, ncfg.mqttPort);

  if (!ncfg.ssid[0]) { WiFi.mode(WIFI_STA); startSetupAP(); return; }
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);
  Serial.printf("WLAN: verbinde mit \"%s\"\n", ncfg.ssid);
  WiFi.begin(ncfg.ssid, ncfg.pass);   // verbindet im Hintergrund, blockiert nicht
  staStart = millis();
}

void netLoop(uint32_t now) {
  if (restartAt && (int32_t)(now - restartAt) >= 0) { noteRestart("WLAN-Einstellung"); ESP.restart(); }

  if (apMode) {
    web.handleClient();
    // Niemand richtet ein: nach 10 min neu starten und das gespeicherte WLAN erneut versuchen
    if (ncfg.ssid[0] && now - apStart > 600000UL && WiFi.softAPgetStationNum() == 0) { noteRestart("Setup-Hotspot unbenutzt"); ESP.restart(); }
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    // Nach dem Einschalten 30 s Zeit fuer das gespeicherte WLAN, sonst Setup-Hotspot.
    // Spaetere Aussetzer ueberbrueckt das automatische Neuverbinden.
    if (!everConnected && staStart && now - staStart > 30000) startSetupAP();
    return;
  }
  everConnected = true;
  if (!netStarted) {
    netStarted = true;
    configTzTime(TIMEZONE, NTP_SERVER);
    setupOta();
    setupWeb();
  }
  ArduinoOTA.handle();
  web.handleClient();
  mqttLoop(now);
  mxNetLoop(now);
  { struct tm t; fwUpd.loop(now, true, timeValid(&t)); }
  if (fwUpd.pendingVer.length() && !otaActive) runOnlineUpdate();
}

// ---------------- Equalizer am Display ------------------------------------
// Drehen = Band waehlen. Kurz druecken = naechstes Feld (Typ > Frequenz > Q > Gain > An/Aus),
// dort aendert Drehen den Wert (wirkt sofort). Lang druecken / BOOT = zurueck.
EqBand eqB[EQ_BANDS + XO_BANDS];
int eqN = EQ_BANDS, eqSelBand = 0;
uint8_t eqCh = 0;
EqField eqField = F_BAND;
bool eqPending = false;
uint32_t eqLastSend = 0, eqLastInput = 0, eqLastTurn = 0;
float eqFs = 48000;
char eqTitle[20] = "";

static const uint16_t EQ_COL[EQ_BANDS + XO_BANDS] = {
  0x05FF, 0xFCE1, 0x368B, 0xF9AB, 0xBAFE, 0xFEA1, 0x669F, 0xFB4C, 0x5E5F, 0xA42B, 0xE73C, 0xE73C, 0xE73C, 0xE73C};
static const uint8_t PEQ_ORDER[] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 10, 8};
static const char* const PEQ_NAMES[] = {"Aus", "Glocke", "Low-Shelf", "High-Shelf", "Tiefpass", "Hochpass",
                                        "Notch", "Allpass", "Allpass 1.O.", "Low-Shelf 1.O.", "High-Shelf 1.O."};

bool eqHasGain(uint8_t t) { return t == 1 || t == 2 || t == 3 || t == 9 || t == 10; }
bool eqHasQ(uint8_t t) { return t >= 1 && t <= 7; }

void eqTypeName(uint8_t t, char* o, size_t n) {
  if (t <= 10) { snprintf(o, n, "%s", PEQ_NAMES[t]); return; }
  if (t < 32 || t > 63) { snprintf(o, n, "Typ %u", t); return; }
  const char* lh = (t & 1) ? "Hochpass" : "Tiefpass";
  if (t < 40)      snprintf(o, n, "LR%d %s", ((t - 32) / 2 + 1) * 2, lh);
  else if (t < 56) snprintf(o, n, "BW%d %s", (t - 40) / 2 + 1, lh);
  else             snprintf(o, n, "Bessel%d %s", ((t - 56) / 2 + 1) * 2, lh);
}

// Betragsfrequenzgang eines Bandes in dB (RBJ-Biquads, Weichen analytisch genaehert)
float eqBandDb(const EqBand& e, float f) {
  uint8_t t = e.t;
  if (!t || e.byp) return 0;
  if (t >= 32) {
    float x = (t & 1) ? e.f / f : f / e.f;
    if (t < 40) { int k = ((t - 32) / 2 + 1) * 2; return 20 * log10f(1 / (1 + powf(x, k))); }
    int n = t < 56 ? (t - 40) / 2 + 1 : ((t - 56) / 2 + 1) * 2;
    return -10 * log10f(1 + powf(x, 2 * n));
  }
  if (t == 7 || t == 8) return 0;
  float A = powf(10, e.g / 40);
  if (t == 9 || t == 10) {
    float A2 = A * A, x = f / e.f;
    return 10 * log10f(t == 9 ? (x * x + A2) / (x * x + 1) : (A2 * x * x + 1) / (x * x + 1));
  }
  float w0 = 2 * PI * min(e.f, eqFs * 0.49f) / eqFs, cw = cosf(w0), sw = sinf(w0);
  float al = sw / (2 * max(e.q, 0.05f));
  float b0, b1, b2, a0, a1, a2;
  switch (t) {
    case 1: b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; break;
    case 2: { float sq = 2 * sqrtf(A) * al;
      b0 = A * ((A + 1) - (A - 1) * cw + sq); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sq);
      a0 = (A + 1) + (A - 1) * cw + sq; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sq; break; }
    case 3: { float sq = 2 * sqrtf(A) * al;
      b0 = A * ((A + 1) + (A - 1) * cw + sq); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sq);
      a0 = (A + 1) - (A - 1) * cw + sq; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - sq; break; }
    case 4: b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
    case 5: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
    case 6: b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;
    default: return 0;
  }
  float w = 2 * PI * f / eqFs, c = cosf(w), s = sinf(w), c2 = cosf(2 * w), s2 = sinf(2 * w);
  float nr = b0 + b1 * c + b2 * c2, ni = -(b1 * s + b2 * s2), dr = a0 + a1 * c + a2 * c2, di = -(a1 * s + a2 * s2);
  return 10 * log10f(max(1e-12f, (nr * nr + ni * ni) / (dr * dr + di * di)));
}

// Partnerkanal fuer die Kopplung: Eingang L<->R, Ausgaenge 1<->2, 3<->4 ...
int eqPartnerCh(int ch) {
  if (!eqLink) return -1;
  if (ch == 0) return 1;
  if (ch == 1) return 0;
  int nIn = numInputChannels(), o = ch - nIn, p = o ^ 1;
  if (o < 0 || p >= st.numOutputs || !(st.outEnabled & (1u << p))) return -1;
  return nIn + p;
}

void openEqScreen(uint8_t ch) {
  int nIn = numInputChannels();
  eqCh = ch;
  if (ch < nIn) snprintf(eqTitle, sizeof eqTitle, "Eingang %s", ch == 0 ? "L" : "R");
  else snprintf(eqTitle, sizeof eqTitle, "Ausgang %d", ch - nIn + 1);
  uint8_t b[4]; uint16_t n = 0; uint32_t rate = 0;
  if (dspiLink.get(dspi::SYS_SYSTEM_STATUS, 0, b, 16, &n) == dspi::ST_OK && n >= 8) memcpy(&rate, b + 4, 4);
  eqFs = rate ? rate : 48000;
  // Laden dauert einen Moment -> kurz anzeigen
  spr.fillSprite(BG); spr.setTextDatum(MC_DATUM); spr.setTextFont(2); spr.setTextColor(TFT_LIGHTGREY, BG);
  spr.drawString("Lade Equalizer ...", 160, 85); spr.pushSprite(0, 0);
  eqN = 0;
  for (int i = 0; i < EQ_BANDS; i++) eqB[eqN++] = readEqBand(ch, i);
  if (ch >= nIn) for (int i = 0; i < XO_BANDS; i++) eqB[eqN++] = readEqBand(ch, XO_BASE + i);
  eqSelBand = 0; eqField = F_BAND; eqPending = false;
  eqLastInput = millis();
  readDetents();
  screen = SCR_EQ;
  dirty = true;
}

void openEqFromMenu(Item& it) { openEqScreen((uint8_t)it.wVal); }

void eqFlush() {
  if (!eqPending) return;
  const EqBand& e = eqB[eqSelBand];
  writeEqBand(eqCh, e);
  int p = eqPartnerCh(eqCh);
  if (p >= 0) writeEqBand(p, e);
  eqPending = false;
  eqLastSend = millis();
}

void closeEqScreen() {
  eqFlush();
  screen = SCR_MENU;
  enterPage(P_EQCH, 0, retSel[P_EQCH]);
  menuLastInput = millis();
  readDetents();
}

bool eqFieldUsable(EqField f, uint8_t t) {
  switch (f) {
    case F_TYPE: return true;
    case F_FREQ: case F_ON: return t != 0;
    case F_Q: return eqHasQ(t);
    case F_GAIN: return eqHasGain(t);
    default: return false;
  }
}

void eqChangeValue(int d, uint32_t now) {
  EqBand& e = eqB[eqSelBand];
  bool fast = now - eqLastTurn < 60;
  eqLastTurn = now;
  switch (eqField) {
    case F_TYPE: {
      bool xo = e.b >= XO_BASE;
      if (!xo) {
        int n = sizeof PEQ_ORDER, idx = 0;
        for (int i = 0; i < n; i++) if (PEQ_ORDER[i] == e.t) idx = i;
        e.t = PEQ_ORDER[((idx + d) % n + n) % n];
      } else {  // 0 = aus, dann 32..63
        int idx = e.t >= 32 ? e.t - 31 : 0;
        idx = ((idx + d) % 33 + 33) % 33;
        e.t = idx ? idx + 31 : 0;
      }
      break;
    }
    case F_FREQ: e.f = constrain(roundf(e.f * powf(2.0f, d * (fast ? 4 : 1) / 12.0f)), 20.0f, 20000.0f); break;
    case F_Q:    e.q = constrain(e.q * powf(1.1f, d * (fast ? 3 : 1)), 0.1f, 20.0f); break;
    case F_GAIN: e.g = constrain(e.g + d * (fast ? 1.5f : 0.5f), -24.0f, 24.0f); break;
    case F_ON:   if (d & 1) e.byp = !e.byp; break;
    default: break;
  }
  eqPending = true;
}

void eqLoop(uint32_t now) {
  int d = readDetents();
  if (d) {
    eqLastInput = now; lastActivity = now;
    if (eqField == F_BAND) eqSelBand = constrain(eqSelBand + d, 0, eqN - 1);
    else eqChangeValue(d, now);
    dirty = true;
  }
  if (eqPending && now - eqLastSend > 80) eqFlush();

  BtnEv e = btnEnc.poll();
  if (e != EV_NONE) { eqLastInput = now; lastActivity = now; }
  if (e == EV_SHORT) {
    uint8_t t = eqB[eqSelBand].t;
    EqField f = eqField;
    do { f = (f == F_ON) ? F_BAND : (EqField)(f + 1); } while (f != F_BAND && !eqFieldUsable(f, t));
    if (f == F_BAND) eqFlush();
    eqField = f;
    dirty = true;
  } else if (e == EV_LONG) {
    if (eqField != F_BAND) { eqFlush(); eqField = F_BAND; dirty = true; } else { closeEqScreen(); return; }
  }
  if (btnPrev.poll() == EV_SHORT) {
    eqLastInput = now; lastActivity = now;
    if (eqField != F_BAND) { eqFlush(); eqField = F_BAND; dirty = true; } else { closeEqScreen(); return; }
  }
  if (btnNext.poll() == EV_SHORT && eqField == F_BAND) {
    eqLastInput = now; lastActivity = now;
    eqSelBand = (eqSelBand + 1) % eqN; dirty = true;
  }
  if (now - eqLastInput > 60000) { closeEqScreen(); closeMenu(); }  // 1 min ohne Bedienung
}

void drawEqField(int x, int y, int w, const char* txt, bool active, bool usable, uint16_t col = TFT_WHITE) {
  if (active) spr.fillRoundRect(x, y, w, 20, 4, ACC);
  spr.setTextDatum(ML_DATUM);
  spr.setTextColor(active ? BG : (usable ? col : DIM), active ? ACC : BG);
  spr.drawString(usable ? txt : "--", x + 6, y + 10);
}

void drawEqScreen() {
  spr.fillSprite(BG);
  // Kopfzeile
  spr.setTextFont(2);
  spr.setTextDatum(TL_DATUM); spr.setTextColor(ACC, BG);
  char t[40]; snprintf(t, sizeof t, "EQ  %s", eqTitle);
  spr.drawString(t, 6, 3);
  int p = eqPartnerCh(eqCh);
  if (p >= 0) {
    int nIn = numInputChannels();
    if (eqCh < nIn) snprintf(t, sizeof t, "L+R gekoppelt");
    else snprintf(t, sizeof t, "%d+%d gekoppelt", min((int)eqCh, p) - nIn + 1, max((int)eqCh, p) - nIn + 1);
    spr.setTextDatum(TR_DATUM); spr.setTextColor(DIM, BG); spr.drawString(t, 314, 3);
  }

  // Diagramm
  const int GY = 22, GH = 96;
  float R = 12;
  for (int i = 0; i < eqN; i++) if (eqB[i].t && !eqB[i].byp && eqHasGain(eqB[i].t)) R = max(R, fabsf(eqB[i].g) + 3);
  R = min(24.0f, ceilf(R / 6) * 6);
  auto xOf = [](float f) { return (int)(logf(f / 20.0f) / logf(1000.0f) * 319); };
  auto fOf = [](int x) { return 20.0f * powf(1000.0f, x / 319.0f); };
  auto yOf = [&](float db) { return (int)(GY + GH / 2 - db / R * (GH / 2 - 4)); };
  for (float f : {100.0f, 1000.0f, 10000.0f}) spr.drawFastVLine(xOf(f), GY, GH, PANEL);
  for (float db = -R; db <= R; db += 6) spr.drawFastHLine(0, yOf(db), 320, db == 0 ? DIM : PANEL);
  spr.setTextFont(1); spr.setTextDatum(BL_DATUM); spr.setTextColor(DIM, BG);
  spr.drawString("100", xOf(100) + 2, GY + GH - 1); spr.drawString("1k", xOf(1000) + 2, GY + GH - 1); spr.drawString("10k", xOf(10000) + 2, GY + GH - 1);
  char rl[8]; snprintf(rl, sizeof rl, "+%d", (int)R); spr.setTextDatum(TL_DATUM); spr.drawString(rl, 2, GY + 1);

  // Kurven: gewaehltes Band farbig, Summe weiss
  const EqBand& sel = eqB[eqSelBand];
  int px = -1, py = 0, sx = -1, sy = 0;
  for (int x = 0; x < 320; x += 2) {
    float f = fOf(x), tot = 0;
    for (int i = 0; i < eqN; i++) tot += eqBandDb(eqB[i], f);
    int y = constrain(yOf(tot), GY, GY + GH - 1);
    if (sel.t && !sel.byp) {
      int ys = constrain(yOf(eqBandDb(sel, f)), GY, GY + GH - 1);
      if (sx >= 0) spr.drawLine(sx, sy, x, ys, EQ_COL[eqSelBand]);
      sx = x; sy = ys;
    }
    if (px >= 0) { spr.drawLine(px, py, x, y, TFT_WHITE); spr.drawLine(px, py + 1, x, y + 1, TFT_WHITE); }
    px = x; py = y;
  }
  // Baender als Punkte
  for (int i = 0; i < eqN; i++) {
    const EqBand& e = eqB[i];
    if (!e.t) continue;
    int x = constrain(xOf(e.f), 3, 316), y = constrain(yOf(eqHasGain(e.t) ? e.g : 0), GY + 3, GY + GH - 4);
    uint16_t c = e.byp ? DIM : EQ_COL[i];
    if (i == eqSelBand) { spr.fillCircle(x, y, 6, c); spr.drawCircle(x, y, 7, TFT_WHITE); }
    else spr.fillCircle(x, y, 3, c);
  }

  // Werte des gewaehlten Bandes
  const int Y1 = 122, Y2 = 144;
  spr.setTextFont(2);
  char bl[8];
  if (sel.b >= XO_BASE) snprintf(bl, sizeof bl, "W%d", sel.b - XO_BASE + 1); else snprintf(bl, sizeof bl, "B%d", sel.b + 1);
  if (eqField == F_BAND) spr.drawRoundRect(4, Y1, 40, 20, 4, ACC);
  spr.setTextDatum(MC_DATUM); spr.setTextColor(EQ_COL[eqSelBand], BG); spr.drawString(bl, 24, Y1 + 10);
  char v[24];
  eqTypeName(sel.t, v, sizeof v);
  drawEqField(50, Y1, 200, v, eqField == F_TYPE, true);
  drawEqField(256, Y1, 60, sel.byp ? "AUS" : "AN", eqField == F_ON, sel.t != 0, sel.byp ? DIM : ACC);
  if (sel.f >= 1000) snprintf(v, sizeof v, "%.2f kHz", sel.f / 1000); else snprintf(v, sizeof v, "%.0f Hz", sel.f);
  drawEqField(4, Y2, 110, v, eqField == F_FREQ, sel.t != 0);
  snprintf(v, sizeof v, "Q %.2f", sel.q);
  drawEqField(120, Y2, 86, v, eqField == F_Q, eqHasQ(sel.t));
  snprintf(v, sizeof v, "%+.1f dB", sel.g);
  drawEqField(212, Y2, 104, v, eqField == F_GAIN, eqHasGain(sel.t));

  spr.setTextFont(1); spr.setTextDatum(BL_DATUM); spr.setTextColor(DIM, BG);
  spr.drawString(eqField == F_BAND ? "Drehen: Band   Druck: bearbeiten   lang: zurueck"
                                   : "Drehen: Wert   Druck: weiter   lang: fertig", 6, 169);
  spr.pushSprite(0, 0);
}

// ---------------- Anzeige -------------------------------------------------
void drawHeader() {
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(ACC, BG);
  spr.setTextFont(2);
  char line[48];
  if (st.presetName[0]) snprintf(line, sizeof line, "P%u  %s", st.preset + 1, st.presetName);
  else snprintf(line, sizeof line, "Preset %u", st.preset + 1);
  spr.drawString(line, 8, 6);
  for (int i = 0; i < 10; i++) {
    int x = 320 - 10 - (9 - i) * 12, y = 13;
    if (i == st.preset) spr.fillCircle(x, y, 4, ACC);
    else if (st.presetMask & (1u << i)) spr.drawCircle(x, y, 4, TFT_LIGHTGREY);
    else spr.drawCircle(x, y, 2, DIM);
  }
}

// Lautstaerkebalken mit leichtem Farbverlauf: kuehl bei leise, warm Richtung 0 dB.
// Die Farbe haengt an der Position, der Balken legt den Verlauf also nur frei.
uint16_t rgb565(int r, int g, int b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
uint16_t volGradient(float t) {
  static const float pos[] = {0.00f, 0.55f, 0.80f, 0.93f, 1.00f};
  static const uint8_t col[][3] = {{30, 90, 200}, {0, 190, 255}, {50, 215, 170}, {235, 200, 60}, {250, 120, 50}};
  int i = 0;
  while (i < 3 && t > pos[i + 1]) i++;
  float f = constrain((t - pos[i]) / (pos[i + 1] - pos[i]), 0.0f, 1.0f);
  return rgb565(col[i][0] + (col[i + 1][0] - col[i][0]) * f,
                col[i][1] + (col[i + 1][1] - col[i][1]) * f,
                col[i][2] + (col[i + 1][2] - col[i][2]) * f);
}
void drawVolumeBar(int x0, int y0, int W, int H, int w, bool grad = true, uint16_t solid = ACC,
                   uint16_t frame = DIM, bool nightMark = true) {
  if (W < 2 || H < 2) return;
  const int r = min(4, H / 2);
  w = constrain(w, 0, W);   // Schutz gegen ungueltige Werte (NaN -> riesige Schleife)
  spr.drawRoundRect(x0, y0, W, H, r, frame);
  for (int c = 0; c < w; c++) {
    int d = min(c, w - 1 - c);   // Abstand zum naechsten Ende -> runde Enden
    int inset = 0;
    if (d < r) { float k = r - d - 0.5f; inset = (int)roundf(r - sqrtf(r * r - k * k)); }
    uint16_t col = st.mute ? DIM : (grad ? volGradient((float)c / (W - 1)) : solid);
    spr.drawFastVLine(x0 + c, y0 + inset, H - 2 * inset, col);
  }
  if (night.on && nightMark) {  // Markierung fuer das Nacht-Limit
    float f = (constrain((float)cfg.nightLimit, BAR_MIN, VOL_MAX) - BAR_MIN) / (VOL_MAX - BAR_MIN);
    int x = x0 + (int)(f * (W - 1));
    spr.drawFastVLine(x, y0 - 3, H + 6, TFT_WHITE);
  }
}

// Kanalauswahl einer Pegelanzeige: "i1:L i2:R o1-3 o4:SW" (leer = L/R + aktive Ausgaenge)
int meterList(const char* spec, MSel* out, int max) {
  int n = 0, nIn = numInputs();
  while (*spec == ' ') spec++;
  if (!*spec) {
    for (int i = 0; i < numMeters && n < max; i++) {
      out[n].ch = meters[i].ch; out[n].out = i >= 2; strlcpy(out[n].label, meters[i].label, sizeof out[n].label); n++;
    }
    return n;
  }
  const char* p = spec;
  while (*p && n < max) {
    while (*p == ' ' || *p == ',' || *p == ';') p++;
    char k = tolower(*p);
    if (k != 'i' && k != 'o') { while (*p && *p != ' ' && *p != ',' && *p != ';') p++; continue; }
    p++;
    int a = strtol(p, (char**)&p, 10), b = a;
    if (*p == '-') { p++; b = strtol(p, (char**)&p, 10); }
    char lbl[4] = "";
    if (*p == ':') { p++; int l = 0; while (*p && *p != ' ' && *p != ',' && *p != ';') { if (l < 3) lbl[l++] = *p; p++; } lbl[l] = 0; }
    for (int x = a; x <= b && x >= 1 && n < max; x++) {
      bool o = k == 'o';
      int c = o ? nIn + x - 1 : x - 1;
      if (o ? (x > st.numOutputs || c >= numChannels) : x > nIn) continue;
      out[n].ch = c; out[n].out = o;
      if (lbl[0] && a == b) strlcpy(out[n].label, lbl, sizeof out[n].label);
      else if (chName(c)) strlcpy(out[n].label, chName(c), sizeof out[n].label);
      else if (o) snprintf(out[n].label, sizeof out[n].label, "%d", x);
      else snprintf(out[n].label, sizeof out[n].label, "%s", x == 1 ? "L" : x == 2 ? "R" : String(x).c_str());
      n++;
    }
  }
  return n;
}

// Pegelbalken im Bereich x0..x0+w, y0..y0+h (Kanaele aus spec, siehe meterList)
void drawMeters(int x0, int y0, int w, int h, bool labels = true, uint16_t outCol = ACC, const char* spec = "") {
  MSel sel[MAX_CH];
  int nm = meterList(spec, sel, MAX_CH);
  if (!nm || h < 4) return;
  const int gap = 2, groupGap = 6;
  int groups = 0;
  for (int i = 1; i < nm; i++) if (sel[i].out != sel[i - 1].out) groups++;
  int avail = w - gap * (nm - 1) - groups * (groupGap - gap);
  int bw = constrain(avail / nm, 3, 12);
  int total = bw * nm + gap * (nm - 1) + groups * (groupGap - gap);
  int x = x0 + (w - total);  // rechtsbuendig
  auto yOf = [&](float db) {
    float f = (constrain(db, METER_FLOOR_DB, 0.0f) - METER_FLOOR_DB) / -METER_FLOOR_DB;
    return y0 + h - (int)(f * h);
  };
  int yYel = yOf(-12), yRed = yOf(-3);
  spr.setTextFont(1); spr.setTextSize(1);
  spr.setTextDatum(TC_DATUM);
  for (int i = 0; i < nm; i++) {
    if (i && sel[i].out != sel[i - 1].out) x += groupGap - gap;
    const ChLvl& m = chl[sel[i].ch < MAX_CH ? sel[i].ch : 0];
    spr.fillRect(x, y0, bw, h, PANEL);
    int yl = yOf(m.lvl);
    if (yl < y0 + h) {
      // gruen / gelb / rot je nach Hoehe
      int top = yl, bot = y0 + h;
      if (bot > yYel) spr.fillRect(x, max(top, yYel), bw, bot - max(top, yYel), M_GREEN);
      if (top < yYel) spr.fillRect(x, max(top, yRed), bw, yYel - max(top, yRed), M_YELLOW);
      if (top < yRed) spr.fillRect(x, top, bw, yRed - top, M_RED);
    }
    if (m.hold > METER_FLOOR_DB + 1) {
      int yh = yOf(m.hold);
      spr.fillRect(x, yh, bw, 2, m.hold > -0.1f ? M_RED : TFT_WHITE);
    }
    if (sel[i].out) {   // Limiter-Absenkung als oranger Balken von oben
      int o = sel[i].ch - numInputs();
      if (o >= 0 && o < 16 && limGR[o] > 0.2f) spr.fillRect(x, y0, bw, max(2, (int)(min(limGR[o], 24.0f) / -METER_FLOOR_DB * h)), TFT_ORANGE);
    }
    if (chClipped(sel[i].ch, millis())) spr.drawRect(x - 1, y0 - 1, bw + 2, h + 2, M_RED);   // Clip in diesem Kanal
    if (labels) {
      spr.setTextColor(sel[i].out ? outCol : TFT_LIGHTGREY);   // ohne Hintergrund (eigene Layout-Farben)
      spr.drawString(sel[i].label, x + bw / 2, y0 + h + 3);
    }
    x += bw + gap;
  }
}

void drawStandby() {
  spr.fillSprite(BG);
  struct tm t;
  char v[16];
  if (st.mute) snprintf(v, sizeof v, "MUTE"); else snprintf(v, sizeof v, "%.1f dB", st.volume);
  spr.setTextDatum(MC_DATUM);
  if (timeValid(&t)) {
    char clk[8]; strftime(clk, sizeof clk, "%H:%M", &t);
    spr.setTextFont(7);
    spr.setTextColor(DIM, BG);
    spr.drawString(clk, 160, 70);
    spr.setTextFont(2);
    spr.setTextColor(0x2945, BG);
    char line[56]; snprintf(line, sizeof line, "%s   %s", st.presetName, v);
    spr.drawString(line, 160, 128);
  } else {
    spr.setTextFont(4);
    spr.setTextColor(DIM, BG);
    spr.drawString(v, 160, 85);
  }
  if (radioP.on()) {
    char t[96], l[128]; radioP.title(t, sizeof t);
    snprintf(l, sizeof l, "%s%s%s", radioP.stationName(radioP.current()), t[0] ? "  -  " : "", t);
    spr.setTextFont(1); spr.setTextColor(0x2945, BG); spr.setTextDatum(MC_DATUM);
    spr.drawString(l, 160, 143);
  }
  int rem = sleepRemainingMin();
  if (rem) {
    char s[24]; snprintf(s, sizeof s, "Sleep %d min", rem);
    spr.setTextFont(1); spr.setTextColor(0x2945, BG); spr.drawString(s, 160, 155);
  }
  spr.pushSprite(0, 0);
}

// ---------------- Homescreen-Layout (Designer) ----------------------------
// Die Hauptanzeige wird aus einem Layout gezeichnet (siehe Layout.h). Slot 0 ist das
// eingebaute Standardlayout, 1..4 eigene Layouts im FFat. Waehrend der Designer in der
// Web-Oberflaeche offen ist, zeigt das Display die Vorschau (live).

const lay::Layout& layCurrent() {
  return (int32_t)(layPreviewUntil - millis()) > 0 ? layPreview : layActive;
}

void layRefreshNames() {
  for (int s = 0; s <= lay::SLOTS; s++) {
    layUsed[s] = (s == 0);
    if (s == 0) strlcpy(layNames[0], "Standard", sizeof layNames[0]);
    else snprintf(layNames[s], sizeof layNames[s], "Layout %d (leer)", s);
    if (s && fatOk) {
      File f = FFat.open(lay::path(s), "r");
      if (f) {
        String first = f.readStringUntil('\n'); f.close();
        layUsed[s] = true;
        if (first.startsWith("N|")) snprintf(layNames[s], sizeof layNames[s], "%s", first.c_str() + 2);
        else snprintf(layNames[s], sizeof layNames[s], "Layout %d", s);
      }
    }
    layNameList[s] = layNames[s];
  }
}

void layActivate(int slot) {
  static lay::Layout tmp;   // statisch: 2 KB nicht auf den Stack
  mxResetElements();
  if (slot < 0 || slot > lay::SLOTS) slot = 0;
  if (slot && (!fatOk || !lay::load(FFat, slot, tmp))) slot = 0;
  if (!slot) lay::defaults(tmp);
  layActive = tmp;
  laySlot = slot;
  if (prefs.getUChar("lay", 0) != slot) prefs.putUChar("lay", slot);
  dirty = true;
}

void layBegin() {
  fatOk = FFat.begin(false);
  if (!fatOk && esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, nullptr)) {
    // Erster Start mit FAT-Partition: einmalig formatieren (kann einige Sekunden dauern)
    Serial.println("FFat wird eingerichtet ...");
    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM); tft.setFont(&fonts::Font2); tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString("Speicher wird eingerichtet ...", 160, 85);
    analogWrite(PIN_LCD_BL, map(cfg.brightness, 0, 100, 0, 255));
    fatOk = FFat.begin(true);
    analogWrite(PIN_LCD_BL, 0);
    tft.fillScreen(TFT_BLACK);
  }
  if (!fatOk) Serial.println("FFat nicht verfuegbar - nur Standardlayout (Partitionsschema mit FATFS waehlen)");
  else FFat.mkdir("/img");
  layRefreshNames();
  layActivate(prefs.getUChar("lay", 0));
}

// ---- Schriften (Index wie im Designer) ----
const lgfx::IFont* layFont(uint8_t id) {
  switch (id) {
    case 0:  return &fonts::Font0;              // 6x8
    case 1:  return &fonts::Font2;              // 16 px
    case 2:  return &fonts::Font4;              // 26 px
    case 3:  return &fonts::Font7;              // 7-Segment 48 px (nur Ziffern)
    case 4:  return &fonts::FreeSans9pt7b;
    case 5:  return &fonts::FreeSans12pt7b;
    case 6:  return &fonts::FreeSans18pt7b;
    case 7:  return &fonts::FreeSans24pt7b;
    case 8:  return &fonts::FreeSansBold9pt7b;
    case 9:  return &fonts::FreeSansBold12pt7b;
    case 10: return &fonts::FreeSansBold18pt7b;
    case 11: return &fonts::FreeSansBold24pt7b;
    default: return &fonts::Font2;
  }
}

// ---- Platzhalter ----
void layBadges(char* b, size_t n) {
  b[0] = 0;
  int rem = sleepRemainingMin();
  if (apMode) snprintf(b, n, "WLAN-Setup");
  else if (night.on && rem) snprintf(b, n, "Nacht  Sleep %d'", rem);
  else if (night.on) snprintf(b, n, "Nacht");
  else if (rem) snprintf(b, n, "Sleep %d min", rem);
  else if (sleepT.fading) snprintf(b, n, "blendet aus");
}

// Ersetzt {name} durch aktuelle Werte; unbekannte Platzhalter bleiben stehen.
void layExpand(const char* in, char* out, size_t n) {
  size_t o = 0;
  auto put = [&](const char* v) { while (*v && o + 1 < n) out[o++] = *v++; };
  while (*in && o + 1 < n) {
    if (*in != '{') { out[o++] = *in++; continue; }
    const char* e = strchr(in, '}');
    if (!e || e - in > 12) { out[o++] = *in++; continue; }
    char k[14]; size_t kl = e - in - 1; memcpy(k, in + 1, kl); k[kl] = 0;
    char v[112] = "";
    struct tm t;
    if (!strcmp(k, "pnum")) snprintf(v, sizeof v, "%u", st.preset + 1);
    else if (!strcmp(k, "pname")) snprintf(v, sizeof v, "%s", st.presetName);
    else if (!strcmp(k, "source")) {
      if (radioP.on()) {
        if (radioP.state() == radio::PLAYING) snprintf(v, sizeof v, "Radio  %s", radioP.stationName(radioP.current()));
        else if (radioP.state() == radio::ERROR) { char er[48]; radioP.error(er, sizeof er); snprintf(v, sizeof v, "Radio  %s", er); }
        else snprintf(v, sizeof v, "Radio  %s", radioP.stateText());
      } else snprintf(v, sizeof v, "%s", st.source);
    }
    else if (!strcmp(k, "input")) snprintf(v, sizeof v, "%s", st.source);
    else if (!strcmp(k, "station")) { if (radioP.on()) snprintf(v, sizeof v, "%s", radioP.stationName(radioP.current())); }
    else if (!strcmp(k, "title")) { if (radioP.on()) radioP.title(v, sizeof v); }
    else if (!strcmp(k, "rstate")) snprintf(v, sizeof v, "%s", radioP.on() ? radioP.stateText() : "aus");
    else if (!strcmp(k, "badges")) layBadges(v, sizeof v);
    else if (!strcmp(k, "clock")) {
      if (apMode) snprintf(v, sizeof v, "WLAN %s  ->  %s", AP_SSID, WiFi.softAPIP().toString().c_str());
      else if (timeValid(&t)) strftime(v, sizeof v, "%H:%M", &t);
      else snprintf(v, sizeof v, "%s", st.fw);
    }
    else if (!strcmp(k, "time")) { if (timeValid(&t)) strftime(v, sizeof v, "%H:%M", &t); }
    else if (!strcmp(k, "timesec")) { if (timeValid(&t)) strftime(v, sizeof v, "%H:%M:%S", &t); }
    else if (!strcmp(k, "date")) { if (timeValid(&t)) strftime(v, sizeof v, "%d.%m.%Y", &t); }
    else if (!strcmp(k, "weekday")) {
      static const char* const WD[] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
      if (timeValid(&t)) snprintf(v, sizeof v, "%s", WD[t.tm_wday % 7]);
    }
    else if (!strcmp(k, "vol")) {
      float sh = isnan(volTarget) ? st.volume : volTarget;
      if (st.mute) snprintf(v, sizeof v, "MUTE"); else if (isfinite(sh)) snprintf(v, sizeof v, "%.1f", sh);
    }
    else if (!strcmp(k, "cpu")) snprintf(v, sizeof v, "%u", (unsigned)max(st.cpu0, st.cpu1));
    else if (!strcmp(k, "mode")) snprintf(v, sizeof v, "%s", USE_MASTER_VOLUME ? "Master" : "User");
    else if (!strcmp(k, "temp")) { if (!isnan(sinfo.tempC)) snprintf(v, sizeof v, "%.1f", sinfo.tempC); }
    else if (!strcmp(k, "ip")) { if (WiFi.status() == WL_CONNECTED) snprintf(v, sizeof v, "%s", WiFi.localIP().toString().c_str()); }
    else if (!strcmp(k, "rssi")) { if (WiFi.status() == WL_CONNECTED) snprintf(v, sizeof v, "%d", WiFi.RSSI()); }
    else if (!strcmp(k, "fw")) snprintf(v, sizeof v, "%s", st.fw);
    else if (!strcmp(k, "buf")) snprintf(v, sizeof v, "%d", radioP.bufferPct());
    else { put("{"); put(k); put("}"); in = e + 1; continue; }
    put(v);
    in = e + 1;
  }
  out[o] = 0;
}

// ---- Bilder (PNG im FFat, einmal dekodiert und im PSRAM zwischengespeichert) ----
constexpr uint16_t IMG_KEY = 0x0821;   // Schluesselfarbe fuer transparente Bereiche
struct ImgCache { char name[40] = ""; int16_t w = 0, h = 0; LGFX_Sprite* spr = nullptr; bool failed = false; };
ImgCache imgCache[16];             // Zustandsbilder brauchen mehrere Bilder gleichzeitig
LGFX_Sprite layBg(&tft);           // Hintergrundebene (siehe layBackground)
bool layBgReady = false;
uint32_t layBgHash = 0, imgGen = 0;

void imgCacheClear() {
  imgGen++;   // Hintergrundebene neu zeichnen
  for (auto& c : imgCache) { if (c.spr) { c.spr->deleteSprite(); delete c.spr; } c = ImgCache(); }
}

bool pngSize(const char* path, int& w, int& h) {
  File f = FFat.open(path, "r");
  if (!f) return false;
  uint8_t b[24]; bool ok = f.read(b, 24) == 24 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G';
  f.close();
  if (!ok) return false;
  w = (b[16] << 24) | (b[17] << 16) | (b[18] << 8) | b[19];
  h = (b[20] << 24) | (b[21] << 16) | (b[22] << 8) | b[23];
  return w > 0 && h > 0 && w < 4096 && h < 4096;
}

LGFX_Sprite* imgGet(const char* name, int w, int h) {
  if (!fatOk || !name[0]) return nullptr;
  for (auto& c : imgCache)
    if (!strcmp(c.name, name) && (w <= 0 || c.w == w) && (h <= 0 || c.h == h)) return c.failed ? nullptr : c.spr;
  // freien (oder aeltesten) Platz nehmen
  static int next = 0;
  ImgCache& c = imgCache[next]; next = (next + 1) % 16;
  if (c.spr) { c.spr->deleteSprite(); delete c.spr; }
  c = ImgCache();
  strlcpy(c.name, name, sizeof c.name);
  char path[56]; snprintf(path, sizeof path, "/img/%s", name);
  int ow, oh;
  if (!pngSize(path, ow, oh)) { c.failed = true; return nullptr; }
  if (w <= 0 || h <= 0) { w = ow; h = oh; }
  w = min(w, 1024); h = min(h, 240);   // breit: Bildstreifen fuer Animationen
  c.w = w; c.h = h;
  c.spr = new LGFX_Sprite(&tft);
  c.spr->setPsram(true);
  c.spr->setColorDepth(16);
  if (!c.spr->createSprite(w, h)) { delete c.spr; c.spr = nullptr; c.failed = true; return nullptr; }
  c.spr->fillSprite(IMG_KEY);
  c.spr->drawPngFile(FFat, path, 0, 0, w, h, 0, 0, w / (float)ow, h / (float)oh);
  return c.spr;
}

// ---- Kontrast-Effekte: Schatten / Schein / Hinterlegung ----
constexpr uint8_t FX_A_SHADOW = 150, FX_A_GLOW = 110, FX_A_BACK = 165;   // Deckkraft 0..255
// Kasten-Effekt (Grafiken; bei Texten nur die Hinterlegung)
void fxBox(const lay::El& e, int x, int y, int w, int h) {
  if (!e.fx || w <= 0 || h <= 0) return;
  int s = e.fxs;
  if (e.fx == lay::FX_SHADOW) spr.fillRectAlpha(x + s + 1, y + s + 1, w, h, FX_A_SHADOW, e.fxc);
  else if (e.fx == lay::FX_GLOW) spr.fillRectAlpha(x - s - 1, y - s - 1, w + 2 * s + 2, h + 2 * s + 2, FX_A_GLOW, e.fxc);
  else spr.fillRectAlpha(x - s - 2, y - s - 1, w + 2 * s + 4, h + 2 * s + 2, FX_A_BACK, e.fxc);
}
// Text mit Schatten (versetzt) bzw. Schein (rundum), danach der Text selbst; Datum wie gesetzt
void fxText(const lay::El& e, const char* t, int x, int y, uint16_t col) {
  int s = e.fxs;
  if (e.fx == lay::FX_SHADOW) { spr.setTextColor(e.fxc); spr.drawString(t, x + s, y + s); }
  else if (e.fx == lay::FX_GLOW) {
    spr.setTextColor(e.fxc);
    for (int dy = -s; dy <= s; dy += s)
      for (int dx = -s; dx <= s; dx += s)
        if (dx || dy) spr.drawString(t, x + dx, y + dy);
  }
  spr.setTextColor(col);
  spr.drawString(t, x, y);
}
// Linke obere Ecke eines Textes aus Ankerpunkt und Ausrichtung
void textBox(uint8_t datum, int x, int y, int tw, int fh, int& bx, int& by) {
  int hx = datum & 3, vy = datum >> 2;
  bx = x - (hx == 1 ? tw / 2 : hx == 2 ? tw : 0);
  by = y - (vy == 1 ? fh / 2 : vy == 2 ? fh : 0);
}

// ---- Elemente zeichnen ----
void layText(const lay::El& e) {
  char t[160]; layExpand(e.text, t, sizeof t);
  if (!t[0]) return;
  spr.setFont(layFont(e.font));
  spr.setTextSize(max(1, (int)e.size));
  uint16_t col = e.c1;
  if ((e.flags & lay::F3) && radioP.on()) col = radioP.state() == radio::ERROR ? TFT_ORANGE : ACC;
  int tw = spr.textWidth(t), fh = spr.fontHeight();
  bool marq = (e.flags & lay::F1) && e.w > 0 && tw > e.w;
  int hx = e.datum & 3, vy = e.datum >> 2;          // 0 links/oben, 1 Mitte, 2 rechts/unten
  int bw = marq ? e.w : tw;
  int bx = e.x - (hx == 1 ? bw / 2 : hx == 2 ? bw : 0);
  int by = e.y - (vy == 1 ? fh / 2 : vy == 2 ? fh : 0);
  if (e.fx == lay::FX_BACKDROP) fxBox(e, bx, by, bw, fh);
  if (e.flags & lay::F2) spr.fillRect(bx - 3, by - 2, bw + 6, fh + 4, e.c2);
  spr.setTextDatum(TL_DATUM);
  if (marq) {
    const int gap = 40;
    int off = (millis() / 40) % (tw + gap);
    spr.setClipRect(bx - 3, by - 3, bw + 6, fh + 6);
    fxText(e, t, bx - off, by, col);
    fxText(e, t, bx - off + tw + gap, by, col);
    spr.clearClipRect();
  } else {
    fxText(e, t, bx, by, col);
  }
}

void layVolume(const lay::El& e) {
  float shown = isnan(volTarget) ? st.volume : volTarget;
  if (!isfinite(shown)) shown = VOL_MIN;
  spr.setTextDatum(e.datum);
  if (st.mute || shown <= -128.0f) {
    spr.setFont(&fonts::Font4); spr.setTextSize(2 * max(1, (int)e.size));
    if (e.fx == lay::FX_BACKDROP) { int bx, by, tw = spr.textWidth("MUTE"), fh = spr.fontHeight(); textBox(e.datum, e.x, e.y, tw, fh, bx, by); fxBox(e, bx, by, tw, fh); }
    fxText(e, "MUTE", e.x, e.y, e.c2);
    return;
  }
  const lgfx::IFont* f = layFont(e.font);
  spr.setFont(f); spr.setTextSize(max(1, (int)e.size));
  char v[12]; snprintf(v, sizeof v, "%.1f", shown);
  int tw = spr.textWidth(v), fh = spr.fontHeight();
  // Hinterlegung: Lage aus der Zahl allein (so wird sie ausgerichtet), "dB" steht rechts daneben
  if (e.fx == lay::FX_BACKDROP) { int bx, by; textBox(e.datum, e.x, e.y, tw, fh, bx, by); fxBox(e, bx, by, tw + ((e.flags & lay::F1) ? 24 : 0), fh); }
  fxText(e, v, e.x, e.y, e.c1);
  if (e.flags & lay::F1) {
    int hx = e.datum & 3, vy = e.datum >> 2;
    int right = e.x + (hx == 0 ? tw : hx == 1 ? tw / 2 : 0);
    int bottom = e.y + (vy == 0 ? fh : vy == 1 ? fh / 2 : 0);
    spr.setFont(&fonts::Font2); spr.setTextSize(1);
    spr.setTextColor(TFT_LIGHTGREY);
    spr.setTextDatum(BL_DATUM);
    spr.drawString("dB", right + 4, bottom);
  }
}

bool layVisible(const lay::El& e) {
  if (e.cond == lay::C_RADIO_ON) return radioP.on();
  if (e.cond == lay::C_RADIO_OFF) return !radioP.on();
  return true;
}

// Umriss einer Grafik fuer den Kontrast-Effekt; false = keiner
bool elBox(const lay::El& e, int& x, int& y, int& w, int& h) {
  switch (e.type) {
    case lay::T_METERS: x = e.x; y = e.y; w = max(10, (int)e.w); h = max(8, (int)e.h) + ((e.flags & lay::F1) ? 11 : 0); return true;
    case lay::T_VOLBAR: case lay::T_RECT: x = e.x; y = e.y; w = e.w; h = e.h; return true;
    case lay::T_SPECTRUM: x = e.x; y = e.y; w = max(20, (int)e.w); h = max(10, (int)e.h); return true;
    case lay::T_WIFI: x = e.x; y = e.y; w = max(8, (int)e.w); h = max(6, (int)e.h); return true;
    case lay::T_MATRIX: x = e.x; y = e.y; w = e.w; h = e.h; return e.w > 0 && e.h > 0;
    case lay::T_STATE: return stateBox(layCurrent(), e, x, y, w, h);
    case lay::T_DOTS: { int r = max(1, (int)e.size); x = e.x - r; y = e.y - r; w = 27 * r + 2 * r + 1; h = 2 * r + 1; return true; }
    case lay::T_RADIOICON: { int sz = max(4, (int)e.size); x = e.x; y = e.y - sz / 2; w = sz; h = sz; return true; }
    case lay::T_IMAGE: { LGFX_Sprite* im = imgGet(e.text, e.w, e.h); if (!im) return false; x = e.x; y = e.y; w = im->width(); h = im->height(); return true; }
    default: return false;
  }
}

// halbtransparenter Kreis (zeilenweise mit fillRectAlpha)
void fxCircle(int cx, int cy, int r, uint8_t alpha, uint16_t col) {
  for (int dy = -r; dy <= r; dy++) {
    int dx = (int)sqrtf((float)(r * r - dy * dy) + 0.5f);
    spr.fillRectAlpha(cx - dx, cy + dy, 2 * dx + 1, 1, alpha, col);
  }
}

void elFx(const lay::El& e) {
  if (!e.fx || e.type == lay::T_TEXT || e.type == lay::T_VOLUME) return;
  if (e.type == lay::T_DOTS) {   // jeder Preset-Punkt einzeln statt eines Kastens
    int r = max(1, (int)e.size), step = r * 3, s = e.fxs;
    for (int j = 0; j < 10; j++) {
      int x = e.x + j * step;
      if (e.fx == lay::FX_SHADOW) fxCircle(x + s, e.y + s, r, FX_A_SHADOW, e.fxc);
      else if (e.fx == lay::FX_GLOW) fxCircle(x, e.y, r + s, FX_A_GLOW, e.fxc);
      else fxCircle(x, e.y, r + s + 1, FX_A_BACK, e.fxc);
    }
    return;
  }
  if (e.type == lay::T_LINE && e.fx != lay::FX_BACKDROP) {
    int s = e.fxs;
    if (e.fx == lay::FX_SHADOW) {
      if (e.size > 1) spr.drawWideLine(e.x + s, e.y + s, e.x + e.w + s, e.y + e.h + s, e.size / 2.0f, e.fxc);
      else spr.drawLine(e.x + s, e.y + s, e.x + e.w + s, e.y + e.h + s, e.fxc);
    } else {
      spr.drawWideLine(e.x, e.y, e.x + e.w, e.y + e.h, max(1, (int)e.size) / 2.0f + s, e.fxc);
    }
    return;
  }
  int x, y, w, h;
  if (e.type == lay::T_LINE) { x = min(e.x, (int16_t)(e.x + e.w)); y = min(e.y, (int16_t)(e.y + e.h)); w = abs(e.w) + 1; h = abs(e.h) + 1; fxBox(e, x, y, w, h); return; }
  if (elBox(e, x, y, w, h)) fxBox(e, x, y, w, h);
}

void drawLayout(const lay::Layout& L, int from = 0, int to = -1) {
  if (to < 0 || to > L.n) to = L.n;
  for (int i = from; i < to; i++) {
    const lay::El& e = L.el[i];
    if (!layVisible(e)) continue;
    spr.setTextSize(1);   // jedes Element startet mit normaler Schriftgroesse (z. B. nach "MUTE" in doppelter Groesse)
    elFx(e);
    switch (e.type) {
      case lay::T_TEXT: layText(e); break;
      case lay::T_VOLUME: layVolume(e); break;
      case lay::T_METERS: drawMeters(e.x, e.y, max(10, (int)e.w), max(8, (int)e.h), e.flags & lay::F1, e.c1, e.text); break;
      case lay::T_VOLBAR: {
        float shown = isnan(volTarget) ? st.volume : volTarget;
        if (!isfinite(shown)) shown = VOL_MIN;
        float f = (constrain(shown, BAR_MIN, VOL_MAX) - BAR_MIN) / (VOL_MAX - BAR_MIN);
        drawVolumeBar(e.x, e.y, e.w, e.h, (int)(f * e.w), e.flags & lay::F1, e.c1, e.c2, e.flags & lay::F2);
        break;
      }
      case lay::T_DOTS: {
        int r = max(1, (int)e.size), step = r * 3;
        for (int k = 0; k < 10; k++) {
          int x = e.x + k * step;
          if (k == st.preset) spr.fillCircle(x, e.y, r, e.c1);
          else if (st.presetMask & (1u << k)) spr.drawCircle(x, e.y, r, e.c2);
          else spr.drawCircle(x, e.y, max(1, r / 2), DIM);
        }
        break;
      }
      case lay::T_RADIOICON: drawRadioIcon(e.x, e.y, max(4, (int)e.size), e.c1, e.c2); break;
      case lay::T_RECT:
        if (e.w > 0 && e.h > 0) {
          if (e.flags & lay::F1) spr.fillRoundRect(e.x, e.y, e.w, e.h, e.size, e.c1);
          else spr.drawRoundRect(e.x, e.y, e.w, e.h, e.size, e.c1);
        }
        break;
      case lay::T_LINE:
        if (e.size > 1) spr.drawWideLine(e.x, e.y, e.x + e.w, e.y + e.h, e.size / 2.0f, e.c1);
        else spr.drawLine(e.x, e.y, e.x + e.w, e.y + e.h, e.c1);
        break;
      case lay::T_IMAGE: {
        LGFX_Sprite* im = imgGet(e.text, e.w, e.h);
        if (im) im->pushSprite(&spr, e.x, e.y, IMG_KEY);
        break;
      }
      case lay::T_SPECTRUM: drawSpectrum(e); break;
      case lay::T_WIFI: drawWifi(e); break;
      case lay::T_STATE: drawStateImg(L, i, e); break;
      case lay::T_MATRIX: drawMatrixEl(i, e); break;
      default: break;
    }
  }
}

// ---- Hintergrundebene ----
// Feste Elemente am Anfang des Layouts (Bilder, Rechtecke, Linien, Texte ohne Platzhalter) werden nur
// einmal in eine eigene Ebene gezeichnet und danach je Bild am Stueck kopiert. Ohne das kostet z. B. ein
// bildschirmfuellendes Bild mit Transparenz bei jedem Pegel-Update die volle Zeichenzeit.

bool layStatic(const lay::El& e) {
  switch (e.type) {
    case lay::T_RECT: case lay::T_LINE: case lay::T_IMAGE: return true;
    case lay::T_TEXT: return !strchr(e.text, '{') && !(e.flags & (lay::F1 | lay::F3));
    default: return false;
  }
}

uint32_t layHash(const lay::Layout& L, int n) {
  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t v) { for (int k = 0; k < 4; k++) { h ^= (v >> (8 * k)) & 0xFF; h *= 16777619u; } };
  mix(L.bg); mix(n); mix(imgGen); mix(radioP.on());
  for (int i = 0; i < n; i++) {
    const lay::El& e = L.el[i];
    mix(e.type | (e.font << 8) | (e.size << 16) | (e.datum << 24));
    mix(e.cond | (e.flags << 8) | (e.fx << 16) | (e.fxs << 24));
    mix((uint16_t)e.x | ((uint32_t)(uint16_t)e.y << 16)); mix((uint16_t)e.w | ((uint32_t)(uint16_t)e.h << 16));
    mix(e.c1 | ((uint32_t)e.c2 << 16)); mix(e.fxc);
    for (const char* p = e.text; *p; p++) { h ^= (uint8_t)*p; h *= 16777619u; }
  }
  return h;
}

// Zeichnet den Hintergrund in spr; Rueckgabe = Anzahl der schon gezeichneten Elemente
int layBackground(const lay::Layout& L) {
  int ns = 0;
  while (ns < L.n && layStatic(L.el[ns])) ns++;
  if (!ns) { spr.fillSprite(L.bg); return 0; }
  if (!layBg.getBuffer()) {
    layBg.setPsram(true); layBg.setColorDepth(16);
    if (!layBg.createSprite(320, 170)) { spr.fillSprite(L.bg); return 0; }
  }
  const size_t bytes = 320 * 170 * 2;
  uint32_t h = layHash(L, ns);
  if (!layBgReady || h != layBgHash) {
    spr.fillSprite(L.bg);
    drawLayout(L, 0, ns);
    memcpy(layBg.getBuffer(), spr.getBuffer(), bytes);
    layBgHash = h; layBgReady = true;
  } else {
    memcpy(spr.getBuffer(), layBg.getBuffer(), bytes);
  }
  return ns;
}

void drawMain() {
  if (!st.online) {
    spr.fillSprite(BG);
    drawHeader();
    spr.setTextDatum(MC_DATUM);
    spr.setTextColor(TFT_ORANGE, BG);
    spr.setTextFont(4);
    bool old = dspiLink.proto == dspi::PROTO_LEGACY, odd = dspiLink.proto == dspi::PROTO_INCOMPATIBLE;
    spr.drawString(old ? "DSPi-Firmware zu alt" : odd ? "DSPi-Protokoll unbekannt" : "DSPi nicht erreichbar", 160, 80);
    spr.setTextFont(2);
    spr.setTextColor(TFT_LIGHTGREY, BG);
    spr.drawString(old ? "1.1.6 erkannt - bitte DSPi auf 1.1.7 updaten"
                 : odd ? "Bedienteil-Firmware passt nicht zur DSPi"
                       : "UART an GP4/GP5 aktiviert? TX/RX gekreuzt?", 160, 112);
    // WLAN-Zustand trotzdem anzeigen, damit Webinterface/OTA erreichbar sind
    char w[48];
    if (apMode) snprintf(w, sizeof w, "Setup-WLAN %s  ->  %s", AP_SSID, WiFi.softAPIP().toString().c_str());
    else if (WiFi.status() == WL_CONNECTED) snprintf(w, sizeof w, "WLAN ok  ->  http://%s", WiFi.localIP().toString().c_str());
    else snprintf(w, sizeof w, "WLAN verbindet ...");
    spr.drawString(w, 160, 140);
    spr.pushSprite(0, 0);
    return;
  }

  const lay::Layout& L = layCurrent();
  int ns = layBackground(L);    // feste Elemente am Anfang kommen aus der Hintergrundebene
  drawLayout(L, ns);
  spr.setTextSize(1);

  // Clip-Warnung: roter Rand blinkt
  uint32_t now = millis();
  if ((int32_t)(clipUntil - now) > 0 && (now / 150) % 2 == 0) {
    for (int i = 0; i < 3; i++) spr.drawRect(i, i, 320 - 2 * i, 170 - 2 * i, M_RED);
  }

  spr.pushSprite(0, 0);
}

void drawMenu() {
  spr.fillSprite(BG);
  spr.setTextDatum(TL_DATUM);
  spr.setTextFont(2);
  spr.setTextColor(ACC, BG);
  char title[32];
  if (page == P_MAIN) snprintf(title, sizeof title, "Menue");
  else if (page == P_OUTPUT) snprintf(title, sizeof title, "Menue > Ausgang %u", pageOut + 1);
  else snprintf(title, sizeof title, "Menue > %s", PAGE_TITLE[page]);
  spr.drawString(title, 8, 6);
  spr.setTextDatum(TR_DATUM);
  if (toast[0]) {
    spr.setTextColor(TFT_WHITE, BG);
    spr.drawString(toast, 312, 6);
  } else if (tt.running) {
    spr.setTextColor(M_RED, BG);
    spr.drawString("Testton laeuft", 312, 6);
  } else if (page != P_STATUS) {
    spr.setTextColor(DIM, BG);
    spr.drawString(menuEdit ? "Druck = OK, lang = Abbruch" : "lang = zurueck", 312, 6);
  }

  const int rows = 5, rowH = 26, y0 = 30;
  if (menuSel < menuTop) menuTop = menuSel;
  if (menuSel >= menuTop + rows) menuTop = menuSel - rows + 1;

  for (int r = 0; r < rows; r++) {
    int i = menuTop + r;
    if (i >= numItems) break;
    const Item& it = items[i];
    int y = y0 + r * rowH;
    bool sel = (i == menuSel);
    if (sel) {
      spr.fillRoundRect(4, y, 304, rowH - 3, 4, PANEL);
      spr.fillRect(4, y + 3, 3, rowH - 9, ACC);
    }
    spr.setTextFont(2);
    spr.setTextDatum(ML_DATUM);
    spr.setTextColor(sel ? TFT_WHITE : TFT_LIGHTGREY, sel ? PANEL : BG);
    spr.drawString(it.name, 14, y + rowH / 2 - 1);

    if (it.kind != K_BACK) {
      char v[28]; formatValue(it, v, sizeof v);
      uint16_t col = it.kind == K_INFO ? TFT_WHITE : TFT_LIGHTGREY;
      if (it.kind == K_TOGGLE && it.ok) col = it.val ? ACC : DIM;
      if (sel && menuEdit) {
        col = ACC;
        char e[32]; snprintf(e, sizeof e, "< %s >", v); strcpy(v, e);
      }
      spr.setTextDatum(MR_DATUM);
      spr.setTextColor(col, sel ? PANEL : BG);
      spr.drawString(v, 300, y + rowH / 2 - 1);
    }
  }

  // Scrollbalken
  if (numItems > rows) {
    int trackH = rows * rowH - 3;
    int barH = max(10, trackH * rows / numItems);
    int barY = y0 + (trackH - barH) * menuTop / (numItems - rows);
    spr.fillRect(313, y0, 3, trackH, PANEL);
    spr.fillRect(313, barY, 3, barH, DIM);
  }
  spr.pushSprite(0, 0);
}

void drawUi() {
  if (otaActive) return;
  if (mxShown()) { drawMatrixScreen(); return; }
  if (standby) {
    if (cfg.standbyBright) drawStandby();
    return;
  }
  if (screen == SCR_MENU) drawMenu();
  else if (screen == SCR_EQ) drawEqScreen();
  else drawMain();
}

// ---------------- Startanimation ------------------------------------------
// Eine Tonwelle laeuft ueber das Display, schwillt an und klingt ab; aus der
// Mittellinie waechst dabei der DSPi-Schriftzug heraus. Dauer ca. 3 s, jede
// Taste bricht ab. WLAN und Radio verbinden sich waehrenddessen im Hintergrund.
uint16_t blend565(uint16_t a, uint16_t b, float t) {
  t = constrain(t, 0.0f, 1.0f);
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return ((int)(ar + (br - ar) * t) << 11) | ((int)(ag + (bg - ag) * t) << 5) | (int)(ab + (bb - ab) * t);
}
static float easeInOut(float t) { t = constrain(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); }

void playIntro() {
  // 0-0,9 s Welle laeuft herein, bis 1,5 s oeffnet sich der Schriftzug, bis 2,3 s steht
  // er mit den Linien links/rechts, danach blenden die Linien aus (Ende 3,0 s)
  const uint32_t T_GROW = 900, T_FORM = 1500, T_TEXT = 2300, T_END = 3000;
  const int cy = 78;
  spr.setFont(&fonts::FreeSansBold24pt7b);
  spr.setTextSize(1.5f);
  const int tw = spr.textWidth("DSPi"), th = spr.fontHeight();
  const int tx0 = 160 - tw / 2 - 8, tx1 = 160 + tw / 2 + 8;
  uint32_t t0 = millis();
  int prevY = cy;
  for (;;) {
    uint32_t t = millis() - t0;
    if (t > T_END) break;
    if (!digitalRead(PIN_ENC_SW) || !digitalRead(PIN_KEY_NEXT) || !digitalRead(PIN_KEY_PREV)) break;
    // Hintergrundbeleuchtung weich einblenden
    analogWrite(PIN_LCD_BL, map(constrain((int)t, 0, 300), 0, 300, 0, map(cfg.brightness, 0, 100, 0, 255)));

    float reveal = easeInOut(t / (float)T_GROW);                       // Welle laeuft von links herein
    float amp = 40.0f * easeInOut(t / 600.0f) * (1 - easeInOut((t - (float)T_GROW) / (T_FORM - T_GROW + 400)));
    float band = easeInOut((t - (float)T_GROW) / (T_FORM - T_GROW));   // Schriftzug oeffnet sich aus der Linie
    float fadeLine = 1 - easeInOut((t - (float)T_TEXT) / (T_END - T_TEXT));
    float ph = t * 0.009f;

    spr.fillSprite(BG);
    int xmax = (int)(319 * reveal);
    for (int x = 0; x <= xmax; x += 2) {
      float env = sinf(PI * x / 319.0f);
      float w = 0.65f * sinf(2 * PI * x / 82.0f - ph) + 0.35f * sinf(2 * PI * x / 37.0f - 1.7f * ph);
      int y = cy + (int)(amp * env * w);
      uint16_t col = blend565(BG, volGradient(x / 319.0f), fadeLine * (x > xmax - 24 ? (xmax - x) / 24.0f : 1));
      if (x) { spr.drawLine(x - 2, prevY, x, y, col); spr.drawLine(x - 2, prevY + 1, x, y + 1, col); }
      prevY = y;
    }
    if (band > 0) {
      int h = (int)(band * (th + 10));
      spr.fillRect(tx0, cy - h / 2, tx1 - tx0, h, BG);                 // Welle hinter dem Schrift-Band ausblenden
      spr.setClipRect(0, cy - h / 2, 320, h);
      spr.setTextDatum(MC_DATUM);
      spr.setTextColor(blend565(TFT_WHITE, ACC, band), BG);
      spr.drawString("DSPi", 160, cy + 2);
      spr.clearClipRect();
    }
    spr.pushSprite(0, 0);
  }
  spr.setFont(&fonts::Font2);
  spr.setTextSize(1);
  applyBrightness();
}

// ---------------- Setup / Loop --------------------------------------------
void setup() {
  pinMode(PIN_LCD_POWER, OUTPUT); digitalWrite(PIN_LCD_POWER, HIGH);
  Serial.begin(115200);
  Serial1.begin(DSPI_BAUD, SERIAL_8N1, PIN_UART_RX, PIN_UART_TX);

  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  pinMode(PIN_KEY_NEXT, INPUT_PULLUP);
  pinMode(PIN_KEY_PREV, INPUT_PULLUP);
  attachInterrupt(PIN_ENC_A, encIsr, CHANGE);
  attachInterrupt(PIN_ENC_B, encIsr, CHANGE);

  prefs.begin("dspi-bt", false);
  loadSettings();
  loadUiCfg();
  mxLoad();
  fwUpd.load();
  readResetReason();
  histAlloc(histDay, 1440, 60); histAlloc(histWeek, 1008, 600);
  histAccReset(accMin); histAccReset(accTen);
  Serial.printf("DSPi-Bedienteil Firmware %s\n", FW_VERSION);

  tft.init();
  tft.setRotation(1);  // quer, USB rechts; 3 = um 180 Grad gedreht
  tft.fillScreen(TFT_BLACK);
  analogWrite(PIN_LCD_BL, 0);       // Startanimation blendet die Beleuchtung selbst ein
  spr.setColorDepth(16);
  // Bildpuffer (109 KB) ins PSRAM: im internen RAM fehlt er sonst fuer HTTPS (Online-Update,
  // TLS braucht rund 45 KB am Stueck) und die S/PDIF-DMA-Puffer.
  spr.setPsram(true);
  if (!spr.createSprite(320, 170)) { spr.setPsram(false); spr.createSprite(320, 170); }
  Serial.printf("RAM intern frei %u, groesster Block %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));

  netSetup();                       // verbindet im Hintergrund
  radioP.begin(PIN_SPDIF, prefs);   // spielt weiter, wenn es vor dem Ausschalten lief
  layBegin();                       // Homescreen-Layouts (FFat)
  playIntro();
  st.online = connectDspi();
  lastActivity = millis();
  drawUi();
}

void loop() {
  static uint32_t lastState = 0, lastSource = 0, lastSend = 0, lastTurn = 0, lastRetry = 0, lastStandbyDraw = 0;
  uint32_t now = millis();

  netLoop(now);
  if (otaActive) return;
  histSample(now);                 // Verlauf auch im Standby und ohne DSPi
  // millis() statt now: lastWebPoll wird in netLoop() gesetzt und kann daher juenger als now sein
  if (tt.running && toneFromWeb && (int32_t)(millis() - lastWebPoll) > 10000) { stopTone(); toneFromWeb = false; dirty = true; }
  if (!tt.running) toneFromWeb = false;

  if (st.online) radioService(now);
  if (st.online && !otaActive) {   // Erweiterungen.ino
    handleNotifications();
    limPoll(now);
    rtaService(now, layCurrent(), screen == SCR_MAIN && !standby);
  }
  // Matrix-Regen: Ablauf, und im Vollbild uebernimmt er Anzeige und Tasten (MatrixRegen.ino)
  mxTick(now);
  if (mxs.on && screen == SCR_MAIN && mxService(now)) return;
  static bool previewWas = false;
  bool previewNow = (int32_t)(layPreviewUntil - millis()) > 0;
  if (previewNow != previewWas) { previewWas = previewNow; dirty = true; }

  if (!st.online) {
    screen = SCR_MAIN;
    if (standby) wake();
    readDetents();
    if (now - lastRetry > 2000) {
      lastRetry = now;
      st.online = connectDspi();
      dirty = true;   // auch ohne DSPi neu zeichnen (WLAN-Zeile)
    }
    if (dirty) { drawUi(); dirty = false; }
    return;
  }

  // ---- Standby: erste Bedienung weckt nur das Display ----
  if (standby) {
    bool input = readDetents() != 0;
    if (btnEnc.poll() != EV_NONE) input = true;
    if (btnNext.poll() != EV_NONE) input = true;
    if (btnPrev.poll() != EV_NONE) input = true;
    if (input) { cancelSleepFadeOnInput(); wake(); }
    sleepLoop(now);
    if (now - lastMeterPoll >= METER_POLL_MS && (int32_t)(millis() - lastWebMeters) < 3000) pollMeters();
    if (now - lastState > STATE_POLL_MS * 2) { lastState = now; pollState(); }
    if (now - lastStandbyDraw > 1000 || dirty) { lastStandbyDraw = now; dirty = false; drawUi(); }
    return;
  }

  uint16_t sbMin = STANDBY_MIN[cfg.standbyIdx];
  bool idle = sbMin && (int32_t)(millis() - lastActivity) > (int32_t)(sbMin * 60000UL) && !tt.running;

  if (screen == SCR_EQ) {
    eqLoop(now);
    sleepLoop(now);
    if (idle && screen == SCR_EQ) { closeEqScreen(); closeMenu(); enterStandby(); }
    if (dirty) { drawUi(); dirty = false; }
    return;
  }

  if (screen == SCR_MENU) {
    uint32_t before = menuLastInput;
    menuLoop(now);
    if (menuLastInput != before) lastActivity = now;
    sleepLoop(now);
    if (idle && screen == SCR_MENU) { closeMenu(); enterStandby(); }
    if (dirty) { drawUi(); dirty = false; }
    return;
  }

  // Encoder -> Ziel-Lautstaerke
  int d = readDetents();
  if (d) {
    lastActivity = now;
    cancelSleepFadeOnInput();
    float step = (now - lastTurn < 40) ? 3.0f : 1.0f;  // einfache Beschleunigung
    lastTurn = now;
    float base = isnan(volTarget) ? st.volume : volTarget;
    if (base < VOL_MIN) base = VOL_MIN;               // aus -128 (Mute-Sentinel) zurueck
    volTarget = constrain(roundf(base) + d * step, VOL_MIN, maxVolume());
    dirty = true;
  }

  // Gedrosselt senden (max. ~30/s), jeweils den neuesten Wert
  if (!isnan(volTarget)) {
    if (volTarget != volSent && now - lastSend > 30) {
      lastSend = now;
      if (sendVolume(volTarget)) {
        volSent = volTarget;
        st.volume = volTarget;
      } else if (dspiLink.lastStatus < dspi::VC_ERR_UNKNOWN) {
        st.online = false; dirty = true;
      } else {
        volTarget = NAN; volSent = NAN;   // Wert abgelehnt -> nicht endlos wiederholen
      }
    }
    if (volTarget == volSent && now - lastTurn > 400) { volTarget = NAN; volSent = NAN; }
  }

  BtnEv e = btnEnc.poll();
  if (e != EV_NONE) lastActivity = now;
  if (e == EV_SHORT) {
    softMute(!st.mute);
  } else if (e == EV_LONG) {
    openMenu();
    return;
  }
  BtnEv en = btnNext.poll(), ep = btnPrev.poll();
  if (en == EV_SHORT) { lastActivity = now; stepPreset(+1); }
  if (ep == EV_SHORT) { lastActivity = now; stepPreset(-1); }
  if (en == EV_LONG)  { lastActivity = now; if (radioP.on()) radioP.step(+1); else radioP.play(); }
  if (ep == EV_LONG)  { lastActivity = now; radioP.toggle(); }

  sleepLoop(now);
  if (now - lastMeterPoll >= METER_POLL_MS) pollMeters();
  // mit Benachrichtigungen meldet die DSPi Aenderungen selbst - dann nur noch selten nachfragen
  if (isnan(volTarget) && now - lastState > (notifyOn ? 3000 : STATE_POLL_MS)) { lastState = now; pollState(); }
  if (now - lastSource > SOURCE_POLL_MS) { lastSource = now; pollSource(); }
  mxSaverCheck(now);
  if (mxs.on) return;
  if (idle) enterStandby();
  static uint32_t lastMarquee = 0;
  if (radioP.on() && now - lastMarquee > 40) { lastMarquee = now; dirty = true; }

  if (dirty) { drawUi(); dirty = false; }
}
