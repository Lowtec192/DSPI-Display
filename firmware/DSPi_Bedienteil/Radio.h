// Radio.h - Webradio fuer das Bedienteil: Stream aus dem Netz -> MP3/AAC-Decoder -> S/PDIF -> DSPi
//
// Laeuft komplett in einer eigenen FreeRTOS-Task auf Core 0. Die Bedienung (Display,
// Web, MQTT, UART zur DSPi) auf Core 1 darf also ruhig mal blockieren, ohne dass der
// Ton aussetzt. Zwischen Netz und Decoder liegt ein Ringpuffer im PSRAM (~2,7 s bei
// 192 kbit/s), der kurze WLAN-Aussetzer ueberbrueckt.
//
// Die Haupt-.ino greift nur ueber die oeffentlichen Methoden zu (Wunsch setzen, Zustand
// lesen). Die DSPi selbst wird von hier aus NICHT angesprochen; das Umschalten des
// Eingangs auf S/PDIF erledigt radioService() in der .ino.
//
// Bibliotheken: arduino-audio-tools und arduino-libhelix (pschatzmann, als ZIP von GitHub)
#pragma once

#define USE_AUDIOTOOLS_NS false   // kein "using namespace audio_tools" (Namenskonflikte)
#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"
#include "AudioTools/AudioCodecs/CodecAACHelix.h"
#include "AudioTools/AudioLibs/SPDIFOutput.h"
#include "AudioTools/Communication/AudioHttp.h"
#include <Preferences.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <atomic>

namespace radio {

constexpr int MAX_STATIONS = 16;
constexpr size_t RING_SIZE   = 64 * 1024;  // Puffer fuer komprimierte Daten (PSRAM)
constexpr size_t PREBUF      = 24 * 1024;  // erst ab ~1 s Vorrat abspielen
constexpr uint32_t STALL_MS  = 8000;       // so lange ohne Daten -> neu verbinden
constexpr uint32_t RETRY_MS  = 10000;      // Wartezeit nach Fehler

struct Station { char name[28]; char url[160]; };

enum State : uint8_t { OFF, CONNECTING, BUFFERING, PLAYING, ERROR };
static const char* const STATE_TEXT[] = {"aus", "verbinde ...", "puffert ...", "spielt", "Fehler"};

// Einfacher Ringpuffer; wird nur von der Radio-Task benutzt, braucht also keine Sperren.
struct Ring {
  uint8_t* buf = nullptr; size_t cap = 0, head = 0, tail = 0, used = 0;
  bool init(size_t n) {
    buf = (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) buf = (uint8_t*)malloc(n / 4), n /= 4;   // ohne PSRAM: kleiner Notpuffer
    cap = buf ? n : 0; return buf != nullptr;
  }
  void clear() { head = tail = used = 0; }
  size_t free() const { return cap - used; }
  size_t write(const uint8_t* d, size_t n) {
    n = min(n, free());
    for (size_t i = 0; i < n; i++) { buf[head] = d[i]; head = (head + 1) % cap; }
    used += n; return n;
  }
  size_t read(uint8_t* d, size_t n) {
    n = min(n, used);
    for (size_t i = 0; i < n; i++) { d[i] = buf[tail]; tail = (tail + 1) % cap; }
    used -= n; return n;
  }
};

// Pegelstufe zwischen Decoder und S/PDIF: 16-Bit-PCM mit festem Faktor (nur Absenken).
// Viele Sender sind sehr laut gemastert; so bleibt Reserve fuer EQ/Loudness in der DSPi.
class GainStream : public audio_tools::AudioStream {
 public:
  explicit GainStream(audio_tools::AudioStream& o) : out(o) {}
  void setDb(float db) { factor = (int32_t)(powf(10.0f, db / 20.0f) * 32768.0f); }
  void setAudioInfo(audio_tools::AudioInfo i) override { audio_tools::AudioStream::setAudioInfo(i); out.setAudioInfo(i); }
  size_t write(const uint8_t* data, size_t len) override {
    int32_t f = factor;
    if (f >= 32768) return out.write(data, len);
    const int16_t* in = (const int16_t*)data;
    size_t n = len / 2, done = 0;
    while (done < n) {
      size_t k = min(n - done, sizeof buf / sizeof buf[0]);
      for (size_t i = 0; i < k; i++) buf[i] = (int16_t)((in[done + i] * f) >> 15);
      out.write((const uint8_t*)buf, k * 2);
      done += k;
    }
    return len;
  }
  int availableForWrite() override { return out.availableForWrite(); }
 private:
  audio_tools::AudioStream& out;
  volatile int32_t factor = 32768;
  int16_t buf[256];
};

class Player {
 public:
  // ---------------- Start ----------------
  void begin(int spdifPin, Preferences& p) {
    prefs = &p;
    pin = spdifPin;
    // Meldungen der AudioTools im seriellen Monitor (Fehlersuche)
    audio_tools::AudioToolsLogger.begin(Serial, audio_tools::AudioToolsLogLevel::Warning);
    mux = portMUX_INITIALIZER_UNLOCKED;
    loadStations();
    autoInput = prefs->getBool("rAuto", true);
    gainDb = prefs->getFloat("rGain", -2.0f);
    if (!isfinite(gainDb) || gainDb > 0 || gainDb < -12) gainDb = -2.0f;   // kaputten Wert reparieren
    gain.setDb(gainDb);
    cur = constrain(prefs->getUChar("rCur", 0), 0, max(0, numStations - 1));
    ring.init(RING_SIZE);
    self = this;
    xTaskCreatePinnedToCore(taskFn, "radio", 16384, this, 5, &task, 0);
    if (prefs->getBool("rOn", false) && numStations) play(cur);   // nach Neustart weiterspielen
  }

  // ---------------- Bedienung (von Core 1 aus) ----------------
  void play(int idx) {
    if (idx < 0 || idx >= numStations) return;
    cur = idx;
    reqStation = idx;
    reqSeq++;
    wantOn = true;
    persist();
  }
  void play() { play(cur); }
  void stop() { reqStation = -1; reqSeq++; wantOn = false; persist(); }
  void toggle() { if (wantOn) stop(); else play(cur); }
  void step(int dir) {
    if (!numStations) return;
    play((cur + numStations + dir) % numStations);
  }
  void setAutoInput(bool on) { autoInput = on; prefs->putBool("rAuto", on); }
  // Radio-Pegel in dB (-12 .. 0), wirkt sofort und nur auf das Radio
  void setGainDb(float db) {
    if (!isfinite(db)) return;
    db = constrain(roundf(db * 2) / 2, -12.0f, 0.0f);
    gainDb = db; gain.setDb(db);
    if (prefs->getFloat("rGain", -2.0f) != db) prefs->putFloat("rGain", db);
    ver++;
  }
  float gainDbValue() const { return gainDb; }

  // ---------------- Zustand ----------------
  bool on() const { return wantOn; }
  State state() const { return st; }
  const char* stateText() const { return STATE_TEXT[st]; }
  int current() const { return cur; }
  int count() const { return numStations; }
  bool autoIn() const { return autoInput; }
  int bufferPct() const { return ring.cap ? (int)(ring.used * 100 / ring.cap) : 0; }
  uint32_t version() const { return ver.load(); }      // aendert sich bei allem, was angezeigt wird
  const char* stationName(int i) const { return (i >= 0 && i < numStations) ? stations[i].name : ""; }
  const char* const* nameList() { for (int i = 0; i < numStations; i++) names[i] = stations[i].name; return names; }
  void title(char* out, size_t n) { portENTER_CRITICAL(&mux); strlcpy(out, titleBuf, n); portEXIT_CRITICAL(&mux); }
  void error(char* out, size_t n) { portENTER_CRITICAL(&mux); strlcpy(out, errBuf, n); portEXIT_CRITICAL(&mux); }
  const char* codec() const { return codecName; }

  // ---------------- Senderliste ----------------
  // Textformat, eine Zeile pro Sender:  Name | URL   (nur URL geht auch)
  void listText(String& out) {
    out = "";
    for (int i = 0; i < numStations; i++) { out += stations[i].name; out += " | "; out += stations[i].url; out += "\n"; }
  }
  // Neue Senderliste uebernehmen und speichern. Liefert Anzahl oder -1 (Grund in err).
  int setListText(const char* text, char* err, size_t errLen) {
    static Station tmp[MAX_STATIONS];
    int n = parse(text, tmp, err, errLen);
    if (n < 0) return -1;
    portENTER_CRITICAL(&mux);
    memcpy(stations, tmp, sizeof(Station) * n);
    numStations = n;
    portEXIT_CRITICAL(&mux);
    String s; listText(s);
    prefs->putString("rList", s);
    if (cur >= numStations) cur = 0;
    if (!numStations && wantOn) stop();
    ver++;
    return n;
  }

 private:
  // ---- Konfiguration / gemeinsame Daten ----
  Preferences* prefs = nullptr;
  int pin = 21;
  Station stations[MAX_STATIONS];
  const char* names[MAX_STATIONS];
  volatile int numStations = 0, cur = 0;
  volatile bool wantOn = false, autoInput = true;
  volatile float gainDb = -2.0f;
  volatile int reqStation = -1;
  std::atomic<uint32_t> reqSeq{0}, ver{0};   // von beiden Kernen hochgezaehlt
  volatile State st = OFF;
  portMUX_TYPE mux;
  char titleBuf[96] = "", errBuf[64] = "";
  const char* codecName = "";

  // ---- nur in der Radio-Task benutzt ----
  TaskHandle_t task = nullptr;
  static Player* self;
  uint32_t doneSeq = 0;
  bool active = false, prebuffered = false, spdifOn = false;
  int playing = -1;
  uint32_t tNet = 0, tStart = 0, retryAt = 0;
  Ring ring;
  audio_tools::ICYStream* url = nullptr;
  audio_tools::SPDIFOutput spdif;
  audio_tools::MP3DecoderHelix mp3;
  audio_tools::AACDecoderHelix aac;
  GainStream gain{spdif};
  audio_tools::EncodedAudioStream dec{&gain, &mp3};
  uint8_t netBuf[2048], decBuf[512];

  static void trim(char* s) {
    char* a = s; while (*a == ' ' || *a == '\t' || *a == '\r') a++;
    memmove(s, a, strlen(a) + 1);
    size_t n = strlen(s); while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) s[--n] = 0;
  }
  static void hostName(const char* url, char* out, size_t n) {
    const char* h = strstr(url, "://"); h = h ? h + 3 : url;
    size_t i = 0; while (h[i] && h[i] != '/' && h[i] != ':' && i < n - 1) { out[i] = h[i]; i++; }
    out[i] = 0;
  }

  void loadStations() {
    String s = prefs->getString("rList", "");
    char err[64];
    int n = parse(s.c_str(), stations, err, sizeof err);
    numStations = n < 0 ? 0 : n;
  }

  // Zerlegt "Name | URL"-Zeilen. Leere Zeilen und Zeilen mit # werden ignoriert.
  static int parse(const char* text, Station* out, char* err, size_t errLen) {
    int n = 0, line = 0;
    const char* p = text;
    while (*p) {
      line++;
      const char* e = strchr(p, '\n'); if (!e) e = p + strlen(p);
      char l[200]; size_t len = min((size_t)(e - p), sizeof l - 1);
      memcpy(l, p, len); l[len] = 0;
      p = *e ? e + 1 : e;
      trim(l);
      if (!l[0] || l[0] == '#') continue;
      if (n >= MAX_STATIONS) { snprintf(err, errLen, "Maximal %d Sender", MAX_STATIONS); return -1; }
      char* bar = strchr(l, '|');
      char* u = bar ? bar + 1 : l;
      if (bar) *bar = 0;
      trim(u);
      if (strncmp(u, "http://", 7) && strncmp(u, "https://", 8)) {
        snprintf(err, errLen, "Zeile %d: URL muss mit http:// oder https:// beginnen", line); return -1;
      }
      if (strlen(u) >= sizeof out[0].url) { snprintf(err, errLen, "Zeile %d: URL zu lang", line); return -1; }
      strlcpy(out[n].url, u, sizeof out[n].url);
      out[n].name[0] = 0;
      if (bar) { trim(l); strlcpy(out[n].name, l, sizeof out[n].name); }
      if (!out[n].name[0]) hostName(out[n].url, out[n].name, sizeof out[n].name);
      n++;
    }
    return n;
  }

  void persist() {
    if (prefs->getBool("rOn", false) != wantOn) prefs->putBool("rOn", wantOn);
    if (prefs->getUChar("rCur", 0) != cur) prefs->putUChar("rCur", cur);
    ver++;
  }

  void setState(State s) { if (st != s) { st = s; ver++; } }
  void setError(const char* t) {
    portENTER_CRITICAL(&mux); strlcpy(errBuf, t, sizeof errBuf); portEXIT_CRITICAL(&mux);
    Serial.printf("Radio: %s\n", t);
    setState(ERROR); ver++;
  }
  void setTitle(const char* t) {
    portENTER_CRITICAL(&mux); strlcpy(titleBuf, t, sizeof titleBuf); portEXIT_CRITICAL(&mux);
    ver++;
  }

  static void onMeta(audio_tools::MetaDataType type, const char* str, int len) {
    if (type == audio_tools::Title && str && *str) {
      char t[96]; size_t n = min((size_t)len, sizeof t - 1); memcpy(t, str, n); t[n] = 0;
      self->setTitle(t);
    }
  }

  // ---- Task ----
  static void taskFn(void* arg) { static_cast<Player*>(arg)->run(); }

  void closeStream() {
    if (url) { url->end(); delete url; url = nullptr; }
    if (active) dec.end();
    active = false; prebuffered = false; ring.clear();
  }

  // Liest eine .m3u/.pls-Antwort und liefert die erste http(s)-Adresse
  static bool playlistUrl(audio_tools::ICYStream& in, char* out, size_t n) {
    char line[200]; size_t len = 0; uint32_t t0 = millis();
    while (millis() - t0 < 4000) {
      if (in.available() <= 0) { if (!in) break; vTaskDelay(pdMS_TO_TICKS(10)); continue; }
      uint8_t c; if (in.readBytes(&c, 1) != 1) continue;
      if (c == '\n' || c == '\r') {
        line[len] = 0; len = 0;
        char* h = strstr(line, "http");
        if (h && (!strncmp(h, "http://", 7) || !strncmp(h, "https://", 8))) {
          trim(h); strlcpy(out, h, n); return true;
        }
      } else if (len < sizeof line - 1) line[len++] = c;
    }
    line[len] = 0;
    char* h = strstr(line, "http");
    if (h) { trim(h); strlcpy(out, h, n); return true; }
    return false;
  }

  void stopAll() {
    closeStream();
    if (spdifOn) { spdif.end(); spdifOn = false; }
    playing = -1; codecName = "";
    setTitle("");
    portENTER_CRITICAL(&mux); errBuf[0] = 0; portEXIT_CRITICAL(&mux);
    setState(OFF);
  }

  void startStream(int idx) {
    closeStream();
    playing = idx;
    setTitle("");
    portENTER_CRITICAL(&mux); errBuf[0] = 0; portEXIT_CRITICAL(&mux);
    if (WiFi.status() != WL_CONNECTED) { setError("kein WLAN"); retryAt = millis() + 3000; return; }
    char u[sizeof stations[0].url];
    portENTER_CRITICAL(&mux); strlcpy(u, stations[idx].url, sizeof u); portEXIT_CRITICAL(&mux);
    setState(CONNECTING);
    Serial.printf("Radio: verbinde %s\n", u);

    const char* ct = nullptr;
    for (int hop = 0; ; hop++) {
      url = new audio_tools::ICYStream(2048);
      url->setMetadataCallback(onMeta);
      url->setTimeout(5000);
      if (!url->begin(u)) {
        setError("Sender nicht erreichbar");
        delete url; url = nullptr; retryAt = millis() + RETRY_MS; return;
      }
      ct = url->getReplyHeader("Content-Type");
      // Playlist (.m3u/.pls) statt Stream? Dann die erste Adresse daraus nehmen.
      bool isList = (ct && (strcasestr(ct, "mpegurl") || strcasestr(ct, "scpls"))) ||
                    strcasestr(u, ".m3u") || strcasestr(u, ".pls");
      if (!isList) break;
      char next[sizeof stations[0].url] = "";
      bool found = playlistUrl(*url, next, sizeof next);
      url->end(); delete url; url = nullptr;
      if (!found || hop >= 2) { setError("Playlist ohne Stream-Adresse"); retryAt = millis() + 60000; return; }
      strlcpy(u, next, sizeof u);
      Serial.printf("Radio: Playlist -> %s\n", u);
    }
    // Decoder nach Content-Type waehlen (MP3 ist Standard)
    bool isAac = ct && (strstr(ct, "aac") || strstr(ct, "mp4"));
    if (ct && !isAac && !strstr(ct, "mpeg") && !strstr(ct, "mp3") && !strstr(ct, "octet")) {
      char e[64]; snprintf(e, sizeof e, "Format nicht unterstuetzt (%s)", ct);
      setError(e); url->end(); delete url; url = nullptr; retryAt = millis() + 60000; return;
    }
    dec.setDecoder(isAac ? (audio_tools::AudioDecoder*)&aac : (audio_tools::AudioDecoder*)&mp3);
    codecName = isAac ? "AAC" : "MP3";

    if (!spdifOn) {
      auto c = spdif.defaultConfig();
      c.pin_data = pin; c.sample_rate = 44100; c.channels = 2; c.bits_per_sample = 16;
      // DMA-Puffer: buffer_size zaehlt in I2S-Frames (8 Byte). Standard waeren 30 x 384 = 92 KB
      // internes RAM, das neben Display-Sprite und WLAN nicht frei ist. 8 x 384 = 24 KB (~35 ms)
      // reichen, weil der eigentliche Vorrat im Ringpuffer (PSRAM) liegt.
      c.buffer_count = 8; c.buffer_size = 384;
      Serial.printf("Radio: starte S/PDIF an GPIO%d, freier Heap intern %u, groesster Block %u\n", pin,
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA),
                    (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
      spdifOn = spdif.begin(c);
      if (!spdifOn) {
        Serial.println("Radio: spdif.begin() fehlgeschlagen - Meldungen darueber beachten (i2s_...)");
        setError("S/PDIF-Ausgang startet nicht"); closeStream(); retryAt = millis() + RETRY_MS; return;
      }
    }
    dec.begin();
    active = true;
    prebuffered = false;
    tNet = tStart = millis();
    setState(BUFFERING);
  }

  void run() {
    for (;;) {
      // Wuensche von der Bedienung uebernehmen
      uint32_t seq = reqSeq.load();
      if (seq != doneSeq) {
        doneSeq = seq;
        int want = reqStation;
        if (want < 0) stopAll();
        else startStream(want);
        continue;
      }
      uint32_t now = millis();
      if (!active) {
        if (wantOn && st == ERROR && (int32_t)(now - retryAt) >= 0) startStream(cur);   // erneut versuchen
        vTaskDelay(pdMS_TO_TICKS(20));
        continue;
      }

      bool work = false;
      // 1) Netz -> Ringpuffer (mehrere Happen, damit auch 320 kbit/s locker nachkommen)
      for (int k = 0; k < 4; k++) {
        int av = url->available();
        if (av <= 0 || ring.free() == 0) break;
        size_t n = url->readBytes(netBuf, min((size_t)av, min(ring.free(), sizeof netBuf)));
        if (!n) break;
        ring.write(netBuf, n); tNet = now; work = true;
      }
      // 2) Vorpuffern, dann Ringpuffer -> Decoder -> S/PDIF (blockiert im Takt der Wiedergabe)
      if (!prebuffered && (ring.used >= PREBUF || (ring.used > 0 && now - tStart > 4000))) {
        prebuffered = true; setState(PLAYING);
      }
      if (prebuffered) {
        if (ring.used) {
          size_t n = ring.read(decBuf, sizeof decBuf);
          dec.write(decBuf, n);
          work = true;
        } else {
          prebuffered = false; tStart = now; setState(BUFFERING);   // Puffer leer -> neu vorpuffern
        }
      }
      // 3) Verbindung haengt oder wurde geschlossen -> neu verbinden
      if (now - tNet > STALL_MS || (!*url && ring.used == 0)) {
        Serial.println("Radio: keine Daten, verbinde neu");
        startStream(playing >= 0 ? playing : cur);
        continue;
      }
      if (!work) vTaskDelay(1);
    }
  }
};

inline Player* Player::self = nullptr;

}  // namespace radio
