// OnlineUpdate.h - Firmware-Update des Bedienteils direkt von den GitHub-Releases
// (Aufbau wie beim Statusdisplay-Projekt)
//
// Jedes Release (legt die CI an, siehe .github/workflows/firmware.yml) enthaelt release.json:
//   {"version":"0.3.0","files":{"tdisplay-s3":{"file":"dspi-bedienteil-0.3.0-tdisplay-s3.bin","size":...,"sha256":"..."}}}
// Pruefen:      GET https://github.com/<FW_REPO>/releases/latest/download/release.json (Hintergrund-Task),
//               von Hand ("Jetzt pruefen") und, wenn eingeschaltet, einmal am Tag.
// Installieren: release.json der Version holen, die .bin laden, dabei SHA-256 rechnen und mit
//               release.json vergleichen - erst bei passender Summe wird sie aktiviert.
// HTTPS mit echter Zertifikatspruefung (GithubCerts.h), deshalb erst mit gestellter Uhr (NTP).
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <SHA2Builder.h>       // SHA-256 aus dem Core (Hash-Bibliothek)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include "GithubCerts.h"
#include <esp_heap_caps.h>

#ifndef FW_BOARD
#define FW_BOARD "tdisplay-s3"     // Schluessel in release.json
#endif

namespace oupd {

enum : uint8_t {
  E_SIZE = 2, E_ABORT = 3, E_VERIFY = 4,
  E_NET = 10, E_NO_RELEASE = 11, E_NO_FILE = 12, E_SHA = 13, E_TIME = 14, E_BUSY = 15,
};

inline const char* errText(uint8_t e) {
  switch (e) {
    case E_NET: return "GitHub nicht erreichbar (Internet oder Zertifikat)";
    case E_NO_RELEASE: return "kein Release fuer diese Version auf GitHub";
    case E_NO_FILE: return "im Release keine Datei fuer das Bedienteil";
    case E_SHA: return "Pruefsumme passt nicht - nicht installiert";
    case E_TIME: return "Uhrzeit noch nicht gestellt (NTP)";
    case E_BUSY: return "anderer Abruf laeuft, gleich nochmal";
    case E_SIZE: return "Groesse passt nicht / kein Platz";
    case E_ABORT: return "Abbruch beim Laden";
    case E_VERIFY: return "Pruefung fehlgeschlagen";
    default: return e ? "Fehler" : "";
  }
}

struct ReleaseInfo { String version, file, sha256; uint32_t size = 0; };

// "3.9" < "3.10" < "3.10.1"; fehlende Teile = 0
inline int cmpVer(const String& a, const String& b) {
  unsigned ia = 0, ib = 0;
  while (ia < a.length() || ib < b.length()) {
    long na = 0, nb = 0;
    while (ia < a.length() && a[ia] != '.') { if (isdigit((unsigned char)a[ia])) na = na * 10 + (a[ia] - '0'); ia++; }
    while (ib < b.length() && b[ib] != '.') { if (isdigit((unsigned char)b[ib])) nb = nb * 10 + (b[ib] - '0'); ib++; }
    if (na != nb) return na < nb ? -1 : 1;
    ia++; ib++;
  }
  return 0;
}

// Wert zu "key" ab Position from (String oder Zahl); leer, wenn nicht gefunden
inline String jsonVal(const String& s, const char* key, int from = 0, int to = -1) {
  String k = String("\"") + key + "\"";
  int p = s.indexOf(k, from);
  if (p < 0 || (to >= 0 && p > to)) return "";
  p = s.indexOf(':', p + k.length());
  if (p < 0) return "";
  p++;
  while (p < (int)s.length() && isspace((unsigned char)s[p])) p++;
  if (p >= (int)s.length()) return "";
  if (s[p] == '"') { int e = s.indexOf('"', p + 1); return e < 0 ? "" : s.substring(p + 1, e); }
  int e = p;
  while (e < (int)s.length() && (isdigit((unsigned char)s[e]) || s[e] == '.')) e++;
  return s.substring(p, e);
}

// release.json auswerten; Rueckgabe Fehlertext, leer = ok
inline String parse(const String& body, ReleaseInfo& out) {
  if (!body.length() || body[0] != '{') return "keine release.json";
  out.version = jsonVal(body, "version");
  if (!out.version.length() || out.version.length() > 12) return "release.json ohne Version";
  int b = body.indexOf(String("\"") + FW_BOARD + "\"");
  if (b < 0) return "keine Datei fuer das Bedienteil";
  int e = body.indexOf('}', b);
  out.file = jsonVal(body, "file", b, e);
  out.size = jsonVal(body, "size", b, e).toInt();
  out.sha256 = jsonVal(body, "sha256", b, e);
  out.sha256.toLowerCase();
  if (!out.file.length() || out.file.indexOf('/') >= 0 || !out.size || out.sha256.length() != 64)
    return "release.json unvollstaendig";
  return "";
}

inline String urlLatest() { return String("https://github.com/") + FW_REPO + "/releases/latest/download/release.json"; }
inline String urlRelease(const String& v, const String& file) {
  return String("https://github.com/") + FW_REPO + "/releases/download/v" + v + "/" + file;
}

// TLS mit den Wurzeln aus GithubCerts.h, Umleitung github.com -> release-assets.githubusercontent.com
inline void prepare(WiFiClientSecure& c, HTTPClient& http) {
  c.setCACert(GITHUB_ROOT_CAS);
  http.setTimeout(15000);
  http.setConnectTimeout(10000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(5);
  http.setUserAgent("dspi-bedienteil/" FW_VERSION);
  http.useHTTP10(true);  // kein chunked encoding
}

// Genauer Grund des letzten Verbindungsfehlers (TLS-Meldung + freies internes RAM) fuer Web/Seriell
inline String& netDetail() { static String d; return d; }
inline void noteNetError(WiFiClientSecure& c, int code) {
  char e[96] = "";
  c.lastError(e, sizeof e);
  char d[200];
  snprintf(d, sizeof d, "HTTP %d, TLS: %s, RAM intern %u kB frei, Block %u kB", code, e[0] ? e : "-",
           (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
  netDetail() = d;
  Serial.printf("[Update] Verbindung fehlgeschlagen: %s\n", d);
}

// kleiner HTTPS-GET (release.json); Rueckgabe HTTP-Status oder negativer Fehler
inline int githubGet(const String& url, String& body, size_t maxLen) {
  WiFiClientSecure c;
  HTTPClient http;
  prepare(c, http);
  if (!http.begin(c, url)) return -100;
  int code = http.GET();
  if (code < 0) noteNetError(c, code); else netDetail() = "";
  if (code == 200) {
    Stream* s = http.getStreamPtr();
    int total = http.getSize();
    uint32_t t0 = millis();
    char buf[256];
    while (millis() - t0 < 15000) {
      int a = s->available();
      if (a > 0) {
        int n = s->readBytes(buf, min(a, (int)sizeof buf));
        if (body.length() + n > maxLen) { code = -101; break; }
        body.concat(buf, n);
        if (total > 0 && (int)body.length() >= total) break;
      } else if (!c.connected() || (total > 0 && (int)body.length() >= total)) {
        break;
      } else {
        delay(5);
      }
    }
  }
  http.end();
  return code;
}

class Updater {
 public:
  bool daily = true;               // einmal am Tag nach neuer Version schauen
  uint8_t lastErr = 0;
  String lastErrVer, pendingVer;   // pendingVer: Installation angefordert (Web), loop() fuehrt sie aus

  void load() {
    if (!mutex) mutex = xSemaphoreCreateMutex();
    Preferences p;
    if (p.begin("oupd", true)) { daily = p.getBool("daily", true); p.end(); }
  }
  void setDaily(bool on) {
    daily = on;
    Preferences p; p.begin("oupd", false); p.putBool("daily", daily); p.end();
  }
  void checkNow() { force = true; }
  bool checking() const { return busy; }
  bool newer() const { return latest.version.length() && cmpVer(latest.version, FW_VERSION) > 0; }
  const ReleaseInfo& info() const { return latest; }
  const String& error() const { return err; }
  bool everChecked() const { return checked; }
  uint32_t checkedAgoS(uint32_t now) const { return (now - checkedAt) / 1000; }

  // aus loop(): Ergebnis des Pruef-Tasks uebernehmen, taeglich bzw. auf Wunsch pruefen
  void loop(uint32_t now, bool online, bool timeOk) {
    if (ready) {
      lock();
      String body = resBody, e = resErr;
      resBody = ""; resErr = "";
      ready = false;
      unlock();
      busy = false; checked = true; checkedAt = now;
      ReleaseInfo r;
      if (!e.length()) e = parse(body, r);
      err = e;
      if (!e.length()) latest = r;
      if (e.length()) Serial.printf("[Update] Pruefen: %s\n", e.c_str());
      else Serial.printf("[Update] neueste Version %s (laeuft: %s)%s\n", r.version.c_str(), FW_VERSION, newer() ? " - Update verfuegbar" : "");
    }
    if (busy || !strlen(FW_REPO) || !online || !timeOk) return;
    bool due = force;
    if (!due && daily) due = !checked ? now > 90000UL : now - checkedAt > (err.length() ? 3600000UL : 86400000UL);
    if (due) start();
  }

  // Blockierend: laedt, prueft, schreibt; bei Erfolg Neustart. progress(pct) zeigt den Stand an.
  template <typename P, typename F>
  uint8_t install(const String& version, bool timeOk, P progress, F failShow) {
    Serial.printf("[Update] Installiere %s\n", version.c_str());
    auto fail = [&](uint8_t e) -> uint8_t {
      Serial.printf("[Update] %s fehlgeschlagen: %s\n", version.c_str(), errText(e));
      lastErr = e; lastErrVer = version;
      failShow(errText(e));
      return e;
    };
    progress(0);
    if (!timeOk) return fail(E_TIME);
    if (busy) return fail(E_BUSY);
    String body;
    int code = githubGet(urlRelease(version, "release.json"), body, 2048);
    if (code == 404) return fail(E_NO_RELEASE);
    if (code != 200) return fail(E_NET);
    ReleaseInfo r;
    if (parse(body, r).length()) return fail(r.version.length() ? E_NO_FILE : E_NO_RELEASE);

    WiFiClientSecure c;
    HTTPClient http;
    prepare(c, http);
    if (!http.begin(c, urlRelease(version, r.file))) return fail(E_NET);
    code = http.GET();
    if (code < 0) noteNetError(c, code);
    if (code != 200) { http.end(); return fail(code == 404 ? E_NO_FILE : E_NET); }
    int len = http.getSize();
    if (len <= 0 || (uint32_t)len != r.size || !Update.begin(len)) { http.end(); return fail(E_SIZE); }
    SHA256Builder sha;
    sha.begin();
    uint8_t e = 0;
    {
      Stream* st = http.getStreamPtr();
      static uint8_t buf[2048];
      int got = 0, lastPct = -1;
      uint32_t lastData = millis();
      while (got < len) {
        int a = st->available();
        if (a > 0) {
          int n = st->readBytes((char*)buf, min(min(a, (int)sizeof buf), len - got));
          if (n <= 0) { e = E_ABORT; break; }
          sha.add(buf, n);
          if (Update.write(buf, n) != (size_t)n) { e = E_ABORT; break; }
          got += n;
          lastData = millis();
          int pct = (int)((int64_t)got * 100 / len);
          if (pct != lastPct) { lastPct = pct; progress(pct); }
        } else {
          if (millis() - lastData > 20000) { e = E_ABORT; break; }
          delay(2);
        }
      }
    }
    sha.calculate();
    http.end();
    if (!e) {
      String hex = sha.toString();
      hex.toLowerCase();
      if (r.sha256 != hex) e = E_SHA;
    }
    if (e) { Update.abort(); return fail(e); }
    if (!Update.end(true)) return fail(E_VERIFY);
    Serial.printf("[Update] %s installiert, Neustart\n", version.c_str());
    progress(100);
    delay(500);
    ESP.restart();
    return 0;
  }

 private:
  ReleaseInfo latest;
  String err, resBody, resErr;
  uint32_t checkedAt = 0;
  bool checked = false, force = false;
  volatile bool busy = false, ready = false;
  SemaphoreHandle_t mutex = nullptr;
  void lock() { if (mutex) xSemaphoreTake(mutex, portMAX_DELAY); }
  void unlock() { if (mutex) xSemaphoreGive(mutex); }

  void start() {
    force = false;
    busy = true;
    if (xTaskCreate(taskFn, "oupd", 12288, this, 1, nullptr) != pdPASS) {  // TLS braucht viel Stack
      busy = false; checked = true; checkedAt = millis();
      err = "kein Speicher fuer den Abruf";
    }
  }
  // vTaskDelete(nullptr) kehrt nicht zurueck -> Arbeit in run(), damit Strings/Clients vorher abgebaut sind
  static void taskFn(void* arg) { ((Updater*)arg)->run(); vTaskDelete(nullptr); }
  void run() {
    String body, e;
    int code = githubGet(urlLatest(), body, 2048);
    if (code == 404) e = "noch kein Release auf GitHub";
    else if (code != 200) e = code < 0 ? String("GitHub nicht erreichbar (") + code + ")" : "HTTP " + String(code);
    lock(); resBody = body; resErr = e; ready = true; unlock();
  }
};

}  // namespace oupd
