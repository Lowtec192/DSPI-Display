// Erweiterungen.ino - Funktionen der DSPi-Firmware ab 1.1.7, die das Bedienteil zusaetzlich nutzt:
//   Namen (Geraet, Eingaenge, Kanaele), Benachrichtigungen ueber UART, Clip-Merker je Kanal,
//   Limiter, Effekte (Psycho-Bass, Subharmonic, Roehre, Stereo-Breite, Upmixer, Crossfeed-Preset),
//   LG Sound Sync, IR-Fernbedienung (Control Surfaces) und Spektrumanalyse (RTA).
// Die Arduino-IDE haengt diese Datei hinter DSPi_Bedienteil.ino, alle globalen Variablen von dort
// sind hier bekannt.

// ======================= Namen ===========================================

void readNames() {
  uint8_t b[32]; uint16_t n = 0;
  memset(srcNames, 0, sizeof srcNames); memset(chNames, 0, sizeof chNames);
  if (dspiLink.get(dspi::SYS_DEVICE_NAME, 0, b, 32, &n) == dspi::ST_OK) { memcpy(devName, b, min((int)n, 31)); devName[min((int)n, 31)] = 0; }
  for (int s = 0; s < 7; s++) {
    if (dspiLink.get(dspi::INPUT_SOURCE_NAME, s, b, 32, &n) == dspi::ST_OK && n) { memcpy(srcNames[s], b, min((int)n, 31)); srcNames[s][31] = 0; }
  }
  for (int c = 0; c < numChannels && c < MAX_CH; c++) {
    if (dspiLink.get(dspi::ROUTE_CHANNEL_NAME, c, b, 32, &n) == dspi::ST_OK && n) { memcpy(chNames[c], b, min((int)n, 31)); chNames[c][31] = 0; }
  }
}
const char* chName(int c) { return (c >= 0 && c < MAX_CH && chNames[c][0]) ? chNames[c] : nullptr; }
const char* srcName(int s) { return (s >= 0 && s < 7 && srcNames[s][0]) ? srcNames[s] : nullptr; }

// ======================= Benachrichtigungen ==============================
// Die DSPi schickt Aenderungen (Lautstaerke am PC, Preset, Eingang ...) von sich aus, wenn in der
// DSPi Console bei der UART-Steuerung "Benachrichtigungen" eingeschaltet ist. Ohne bleibt es beim Abfragen.

void readNotifyCfg() {
  uint8_t b[8]; uint16_t n = 0;
  if (dspiLink.get(dspi::XPORT_UART_CONFIG, 0, b, 8, &n) == dspi::ST_OK && n >= 4) notifyOn = b[3] != 0;
}

// liegt [want, want+len) im geaenderten Bereich [off, off+size)? -> Zeiger auf die neuen Bytes
const uint8_t* notifyField(uint16_t off, uint16_t size, const uint8_t* v, uint16_t want, uint16_t len) {
  if (want < off || want + len > off + size) return nullptr;
  return v + (want - off);
}

void handleNotifications() {
  dspiLink.pump();
  dspi::Link::Notify n;
  bool preset = false, source = false, names = false;
  while (dspiLink.popNotify(n)) {
    if (n.len < 4 || n.d[0] != 2) continue;
    notifyLast = millis();
    if (notifySeq >= 0 && (uint8_t)(n.d[3] - notifySeq) > 1) preset = true;   // Luecke -> alles neu lesen
    notifySeq = n.d[3];
    switch (n.d[1]) {
      case 0x02: {   // PARAM_CHANGED: Offset im WireBulkParams, Groesse, Quelle, Wert
        if (n.len < 12) break;
        uint16_t off = n.d[4] | (n.d[5] << 8), size = n.d[6] | (n.d[7] << 8);
        const uint8_t* v = n.d + 12;
        if (size > n.len - 12) size = n.len - 12;
        const uint8_t* p;
        float f;
        if ((p = notifyField(off, size, v, USE_MASTER_VOLUME ? 4700 : 4748, 4))) {
          memcpy(&f, p, 4);
          if (isfinite(f) && isnan(volTarget) && !sleepT.fading) { st.volume = f; dirty = true; }
        }
        if ((p = notifyField(off, size, v, 4752, 1))) { st.mute = *p; dirty = true; }
        if ((p = notifyField(off, size, v, 17, 1))) st.loudness = *p;
        if ((p = notifyField(off, size, v, 4648, 1))) st.leveller = *p;
        if (notifyField(off, size, v, 4716, 1)) source = true;
        if (off >= 4088 && off < 4632) names = true;            // Kanalnamen
        if (off < 708 && off + size > 132) matrixGen++;          // Kreuzungspunkte der Matrix
        if (off >= 5876 || (off >= 32 && off < 48) || (off >= 4732 && off < 4748)) fxChanged = true;
        break;
      }
      case 0x03: case 0x04: preset = true; break;              // Parameter neu / Preset geladen
      case 0x05: case 0x0E: source = true; break;              // Eingangsformat
      case 0x0A:                                               // IR-Anlernen fertig
        if (n.len >= 12) { irLearnState = n.d[4]; irLearnProto = n.d[5]; memcpy(&irLearnCode, n.d + 8, 4); }
        break;
      case 0x0F: case 0x10: names = true; break;
      default: break;
    }
  }
  if (preset) {
    readPresetInfo(); readOutputs(); readNames(); limReadConfig();
    float v; if (dspiLink.getFloat(REQ_GET_VOL, &v) == dspi::ST_OK && isfinite(v) && isnan(volTarget)) st.volume = v;
    fxChanged = true; dirty = true; matrixGen++;
  } else if (names) { readNames(); buildMeters(); dirty = true; }
  if (source) { pollSource(); dirty = true; }
}

// ======================= Clip-Merker je Kanal =============================

// aus pollMeters(): gemerkte Clip-Bits auswerten und in der DSPi zuruecksetzen
void clipFlags(uint32_t flags, uint32_t now) {
  if (!flags) return;
  for (int c = 0; c < MAX_CH && c < numChannels; c++) if (flags & (1u << c)) chClipAt[c] = now;
  histClipMask |= flags;
  dspiLink.action(dspi::MEAS_CLIP_CLEAR);
}
bool chClipped(int c, uint32_t now) { return c >= 0 && c < MAX_CH && chClipAt[c] && now - chClipAt[c] < 1500; }

// ======================= Limiter ==========================================

void limReadConfig() {
  limMask = 0;
  for (int o = 0; o < st.numOutputs && o < 16; o++) {
    float f = 0;
    if (dspiLink.getFloat(dspi::DYN_LIMITER_ENABLE, o, &f) == dspi::ST_OK && f != 0) limMask |= 1u << o;
  }
}
void limPoll(uint32_t now) {
  if (!limMask) { memset(limGR, 0, sizeof limGR); return; }
  if (now - limLastPoll < 100) return;
  limLastPoll = now;
  uint8_t b[32]; uint16_t n = 0;
  if (dspiLink.get(dspi::DYN_LIMITER_METERS, 0, b, sizeof b, &n) != dspi::ST_OK) return;
  for (int o = 0; o < 16; o++) limGR[o] = (o * 2 + 1 < n && (limMask & (1u << o))) ? (b[o * 2] | (b[o * 2 + 1] << 8)) / 100.0f : 0;
}

// ======================= Effekte (Tabelle fuer Web und MQTT-freie Steuerung) ==
static const FxDef FX_DEFS[] = {
  {"psy.on",    dspi::FX_PSYBASS_ENABLE,    0, 0, 0, 1},
  {"psy.cut",   dspi::FX_PSYBASS_CUTOFF,    1, 0, 30, 300},
  {"psy.harm",  dspi::FX_PSYBASS_HARMONICS, 1, 0, -24, 12},
  {"psy.drive", dspi::FX_PSYBASS_DRIVE,     1, 0, 0, 18},
  {"psy.char",  dspi::FX_PSYBASS_CHARACTER, 1, 0, 0, 100},
  {"psy.orig",  dspi::FX_PSYBASS_ORIGINAL,  1, 0, -60, 0},
  {"sub.on",    dspi::FX_SUBHARM_ENABLE,    0, 0, 0, 1},
  {"sub.low",   dspi::FX_SUBHARM_LOW,       1, 0, -30, 12},
  {"sub.high",  dspi::FX_SUBHARM_HIGH,      1, 0, -30, 12},
  {"sub.top",   dspi::FX_SUBHARM_TOP,       1, 0, -30, 12},
  {"sub.boost", dspi::FX_SUBHARM_BOOST,     1, 0, 0, 6},
  {"tube.on",   dspi::FX_TUBE_ENABLE,       1, 0, 0, 1},
  {"tube.type", dspi::FX_TUBE_TYPE,         1, 0, 0, 16},
  {"tube.drive",dspi::FX_TUBE_DRIVE,        1, 0, -30, 24},
  {"tube.mix",  dspi::FX_TUBE_MIX,          1, 0, 0, 100},
  {"spat.on",   dspi::FX_SPATIAL_ENABLE,    0, 0, 0, 1},
  {"spat.mode", dspi::FX_SPATIAL_MODE,      0, 0, 0, 1},
  {"spat.width",dspi::FX_SPATIAL_WIDTH,     1, 0, 0, 200},
  {"spat.bass", dspi::FX_SPATIAL_BASS_WIDTH,1, 0, 0, 200},
  {"cf.preset", dspi::FX_CROSSFEED_PRESET,  0, 0, 0, 3},
  {"lg.on",     dspi::INPUT_LG_ENABLE,      0, 0, 0, 1},
  {"up.on",     dspi::FX_UPMIX_ENABLE,      1, 0, 0, 1},     // nur RP2350
  {"up.center", dspi::FX_UPMIX_CENTER_MODE, 1, 0, 0, 2},
  {"up.sur",    dspi::FX_UPMIX_SURROUND_MODE,1, 0, 0, 2},
  {"up.str",    dspi::FX_UPMIX_STRENGTH,    1, 0, 0, 100},
};
constexpr int FX_N = sizeof FX_DEFS / sizeof FX_DEFS[0];

bool fxRead(const FxDef& d, float& v) {
  if (d.f32) return dspiLink.getFloat(d.cmd, d.wv, &v) == dspi::ST_OK;
  uint8_t u; if (dspiLink.getU8(d.cmd, d.wv, &u) != dspi::ST_OK) return false;
  v = u; return true;
}
int fxWrite(const FxDef& d, float v) {
  v = constrain(v, d.mn, d.mx);
  if (d.f32) return dspiLink.setFloat(d.cmd, d.wv, v);
  uint8_t u = (uint8_t)lroundf(v);
  return dspiLink.set(d.cmd, d.wv, &u, 1);
}

// GET /api/fx: alle Effekte, LG Sound Sync, Limiter je aktivem Ausgang
void sendFx() {
  static char* buf = (char*)ps_malloc(3072);   // im PSRAM: internes RAM wird fuer HTTPS gebraucht
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 3072);
  j.add("{");
  j.boolean("online", st.online);
  j.boolean("rp2350", st.platform == 1);
  j.boolean("notify", notifyOn);
  if (st.online) {
    j.add("\"v\":{");
    bool first = true;
    for (int i = 0; i < FX_N; i++) {
      const FxDef& d = FX_DEFS[i];
      if (!strncmp(d.key, "up.", 3) && st.platform != 1) continue;
      float v;
      if (!fxRead(d, v)) continue;
      j.add("%s\"%s\":%.2f", first ? "" : ",", d.key, v);
      first = false;
    }
    j.add("},");
    uint8_t b[32]; uint16_t n = 0;
    if (dspiLink.get(dspi::INPUT_LG_STATUS, 0, b, 16, &n) == dspi::ST_OK && n >= 4)
      j.add("\"lg\":{\"present\":%u,\"vol\":%d,\"mute\":%u},", b[1], b[2] == 0xFF ? -1 : b[2], b[3]);
    if (st.platform == 1 && dspiLink.get(dspi::FX_UPMIX_STATUS, 0, b, 16, &n) == dspi::ST_OK && n >= 2)
      j.add("\"upst\":{\"run\":%u,\"why\":%u},", b[0], b[1]);
    j.add("\"lim\":[");
    first = true;
    for (int o = 0; o < st.numOutputs && o < 16; o++) {
      if (!(st.outEnabled & (1u << o))) continue;
      float en = 0, thr = -1, rel = 100, lk = 0;
      dspiLink.getFloat(dspi::DYN_LIMITER_ENABLE, o, &en);
      dspiLink.getFloat(dspi::DYN_LIMITER_THRESHOLD, o, &thr);
      dspiLink.getFloat(dspi::DYN_LIMITER_RELEASE, o, &rel);
      dspiLink.getFloat(dspi::DYN_LIMITER_LINK, o, &lk);
      if (en != 0) limMask |= 1u << o; else limMask &= ~(1u << o);
      j.add("%s{\"o\":%d,\"on\":%s,\"thr\":%.1f,\"rel\":%.0f,\"link\":%.0f}", first ? "" : ",", o, en != 0 ? "true" : "false", thr, rel, lk);
      first = false;
    }
    j.add("],");
    // Preamp je Eingangskanal
    j.add("\"pre\":[");
    int nIn = st.platform ? 8 : 2;
    for (int c = 0; c < nIn; c++) { float f = 0; dspiLink.getFloat(dspi::ROUTE_PREAMP, c, &f); j.add("%s%.1f", c ? "," : "", f); }
    j.add("],");
  }
  j.add("\"seq\":%lu}", (unsigned long)notifyLast);
  fxChanged = false;
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", buf);
}

// POST /api/fx  k=psy.cut&v=80   |  k=lim.thr&o=2&v=-3   |  k=pre&c=3&v=-6
void handleFxSet() {
  if (!st.online) { web.send(503, "text/plain", "DSPi nicht verbunden"); return; }
  String k = web.arg("k");
  float v = web.arg("v").toFloat();
  int r = dspi::VC_ERR_UNKNOWN;
  if (k.startsWith("lim.")) {
    int o = web.arg("o").toInt();
    if (o < 0 || o >= st.numOutputs) { web.send(400, "text/plain", "Ausgang?"); return; }
    dspi::Cmd c = k == "lim.on" ? dspi::DYN_LIMITER_ENABLE : k == "lim.thr" ? dspi::DYN_LIMITER_THRESHOLD
                : k == "lim.rel" ? dspi::DYN_LIMITER_RELEASE : k == "lim.link" ? dspi::DYN_LIMITER_LINK : 0;
    if (c) r = dspiLink.setFloat(c, (uint16_t)o, v);
    if (c == dspi::DYN_LIMITER_ENABLE || c == dspi::DYN_LIMITER_LINK) limReadConfig();
  } else if (k == "pre") {
    int c = web.arg("c").toInt();
    if (c >= 0 && c < (st.platform ? 8 : 2)) r = dspiLink.setFloat(dspi::ROUTE_PREAMP, (uint16_t)c, constrain(v, -30.0f, 12.0f));
  } else {
    for (int i = 0; i < FX_N; i++) if (k == FX_DEFS[i].key) { r = fxWrite(FX_DEFS[i], v); break; }
  }
  if (r == dspi::ST_OK) web.send(200, "text/plain", "ok");
  else { char t[48]; snprintf(t, sizeof t, "abgelehnt (Code 0x%02X)", r & 0xFF); web.send(400, "text/plain", t); }
}

// ======================= IR-Fernbedienung (Control Surfaces) ==============
// Ein IR-Empfaenger (TSOP/VS1838) an einem freien GPIO der DSPi; bis zu 16 angelernte Tasten,
// jede loest eine Aktion aus (Noun + Action wie bei einem Taster). Gespeichert wird in der DSPi.
int8_t irSlot = -2;             // Binding-Slot des Empfaengers (-1 keiner, -2 noch nicht gesucht)
uint8_t irPin = 0xFF;

// Wartet, bis die DSPi eine CS-Aenderung uebernommen hat; Rueckgabe CS-Statuscode (0 = ok)
int csWait(uint8_t* stOut = nullptr) {
  uint8_t b[41]; uint16_t n = 0;
  for (int i = 0; i < 100; i++) {
    delay(15);
    if (dspiLink.get(dspi::CS_STATUS, 0, b, 41, &n) != dspi::ST_OK || n < 41) continue;
    if (b[0] == 0x16) continue;   // PENDING
    if (stOut) memcpy(stOut, b, 41);
    return b[0];
  }
  return 0x1B;  // BUSY / keine Antwort
}
const char* csText(int c) {
  switch (c) {
    case 0x00: return "ok"; case 0x01: return "GPIO nicht nutzbar"; case 0x02: return "GPIO schon belegt";
    case 0x10: return "ungueltiger Platz"; case 0x12: return "Aktion nicht verfuegbar"; case 0x13: return "Aktion passt nicht";
    case 0x14: return "ungueltiger Wert"; case 0x1B: return "DSPi beschaeftigt"; case 0x1C: return "Flash-Fehler";
    case 0x1D: return "schon ein IR-Empfaenger eingerichtet"; case 0x1E: return "kein IR-Empfaenger"; default: return "Fehler";
  }
}
void irFindSlot() {
  irSlot = -1; irPin = 0xFF;
  uint8_t b[24]; uint16_t n = 0;
  for (int s = 0; s < 16; s++)
    if (dspiLink.get(dspi::CS_BINDING, s, b, 24, &n) == dspi::ST_OK && n == 24 && b[0] == 7) { irSlot = s; irPin = b[4]; return; }
}

void sendIr() {
  static char* buf = (char*)ps_malloc(2048);   // im PSRAM: internes RAM wird fuer HTTPS gebraucht
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 2048);
  uint8_t b[24]; uint16_t n = 0;
  j.add("{");
  if (web.hasArg("learn")) {   // nur Anlern-Status (schnell, waehrend des Anlernens alle 300 ms)
    if (dspiLink.get(dspi::CS_IR_LEARN_STATUS, 0, b, 8, &n) == dspi::ST_OK && n >= 8) {
      irLearnState = b[0]; irLearnProto = b[1]; memcpy(&irLearnCode, b + 4, 4);
    }
    j.add("\"state\":%u,\"proto\":%u,\"code\":%lu}", irLearnState, irLearnProto, (unsigned long)irLearnCode);
    web.sendHeader("Cache-Control", "no-store"); web.send(200, "application/json", buf); return;
  }
  if (!st.online) { web.send(503, "application/json", "{\"online\":false}"); return; }
  irFindSlot();
  j.add("\"online\":true,\"slot\":%d,\"pin\":%d,\"volNoun\":%d,\"cmds\":[", irSlot, irSlot >= 0 ? irPin : -1, USE_MASTER_VOLUME ? 1 : 0);
  bool first = true;
  for (int s = 0; s < 16; s++) {
    if (dspiLink.get(dspi::CS_IR_CMD, s, b, 16, &n) != dspi::ST_OK || n < 16 || !b[5]) continue;
    int16_t val; memcpy(&val, b + 6, 2); uint32_t code; memcpy(&code, b + 12, 4);
    j.add("%s{\"n\":%d,\"noun\":%u,\"act\":%u,\"flags\":%u,\"val\":%d,\"proto\":%u,\"code\":%lu}", first ? "" : ",",
          s, b[0], b[1], b[2], val, b[5], (unsigned long)code);
    first = false;
  }
  j.add("]}");
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", buf);
}

// POST /api/ir  action=rx&pin=N (pin<0 = entfernen) | learn | cancel | set&n=&noun=&act=&flags=&val=&proto=&code= | del&n=
void handleIrSet() {
  if (!st.online) { web.send(503, "text/plain", "DSPi nicht verbunden"); return; }
  String a = web.arg("action");
  char t[64];
  int r;
  if (a == "learn") {
    irLearnState = 1;
    r = dspiLink.action(dspi::CS_IR_LEARN_ARM);
    if (r != dspi::ST_OK) { irLearnState = 0; web.send(400, "text/plain", r == dspi::VC_ERR_STATE ? "kein IR-Empfaenger eingerichtet" : "Anlernen nicht moeglich"); return; }
    web.send(200, "text/plain", "ok"); return;
  }
  if (a == "cancel") { dspiLink.action(dspi::CS_IR_LEARN_CANCEL); irLearnState = 0; web.send(200, "text/plain", "ok"); return; }
  if (a == "rx") {
    int pin = web.arg("pin").toInt();
    if (irSlot == -2) irFindSlot();
    int slot = irSlot;
    if (slot < 0) {   // freien Slot suchen
      uint8_t b[24]; uint16_t n = 0;
      for (int s = 0; s < 16 && slot < 0; s++)
        if (dspiLink.get(dspi::CS_BINDING, s, b, 24, &n) == dspi::ST_OK && n == 24 && b[0] == 0) slot = s;
    }
    if (slot < 0) { web.send(400, "text/plain", "alle 16 Plaetze der DSPi belegt"); return; }
    uint8_t rec[24] = {0};
    if (pin >= 0 && pin < 48) { rec[0] = 7; rec[4] = pin; rec[5] = 0xFF; }
    r = dspiLink.set(dspi::CS_BINDING, slot, rec, 24);
    uint8_t stb[41];
    int c = r == dspi::ST_OK ? csWait(stb) : 0x14;
    if (c == 0 && stb[6 + slot]) c = stb[6 + slot];   // Apply-Status des Slots
    if (c == 0) { dspiLink.action(dspi::CS_SAVE); c = csWait(); }
    irFindSlot();
    snprintf(t, sizeof t, "%s", csText(c));
    web.send(c == 0 ? 200 : 400, "text/plain", t); return;
  }
  if (a == "set" || a == "del") {
    int s = web.arg("n").toInt();
    if (s < 0 || s > 15) { web.send(400, "text/plain", "Platz?"); return; }
    uint8_t rec[16] = {0};
    if (a == "set") {
      rec[0] = web.arg("noun").toInt(); rec[1] = web.arg("act").toInt(); rec[2] = web.arg("flags").toInt();
      int16_t val = web.arg("val").toInt(); memcpy(rec + 6, &val, 2);
      rec[5] = web.arg("proto").toInt();
      uint32_t code = strtoul(web.arg("code").c_str(), nullptr, 10); memcpy(rec + 12, &code, 4);
      if (!rec[5] || !code) { web.send(400, "text/plain", "keine Taste angelernt"); return; }
    }
    r = dspiLink.set(dspi::CS_IR_CMD, s, rec, 16);
    uint8_t stb[41];
    int c = r == dspi::ST_OK ? csWait(stb) : 0x14;
    if (c == 0 && stb[25 + s]) c = stb[25 + s];
    if (c == 0) { dspiLink.action(dspi::CS_SAVE); c = csWait(); }
    web.send(c == 0 ? 200 : 400, "text/plain", csText(c)); return;
  }
  web.send(400, "text/plain", "unbekannt");
}

// ======================= Spektrumanalyse (RTA) ============================
// Gewuenschte Kanaele kommen aus den Spektrum-Elementen des Layouts und aus dem Webinterface
// (EQ-Ansicht). Die DSPi misst an einem Abgriff (0 Eingaenge nach EQ, 1 Ausgaenge) mehrere Kanaele.
RtaCh (*rtaData)[16] = nullptr;  // [Abgriff][Kanal], im PSRAM
uint8_t rtaOrder = 0;            // Standard-FFT-Groesse der DSPi
int8_t rtaTap = -1; uint16_t rtaMaskSet = 0;
int8_t rtaWebTap = -1; uint16_t rtaWebMask = 0; uint32_t rtaWebUntil = 0;
uint32_t rtaLastPoll = 0; uint8_t rtaNext = 0;

// "i1" -> Abgriff 0, Kanal 0;  "o3" -> Abgriff 1, Kanal 2
bool rtaParse(const char* spec, int& tap, int& ch) {
  while (*spec == ' ') spec++;
  char k = tolower(*spec);
  if (k != 'i' && k != 'o') { tap = 0; ch = 0; return true; }
  tap = k == 'o'; ch = atoi(spec + 1) - 1;
  return ch >= 0 && ch < 16;
}

void rtaService(uint32_t now, const lay::Layout& L, bool layoutVisible) {
  int tap = -1; uint16_t mask = 0;
  if (layoutVisible)
    for (int i = 0; i < L.n; i++) {
      const lay::El& e = L.el[i];
      if (e.type != lay::T_SPECTRUM || !layVisible(e)) continue;
      int t, c; if (!rtaParse(e.text, t, c)) continue;
      if (tap < 0) tap = t;
      if (t == tap) mask |= 1u << c;
    }
  if ((int32_t)(rtaWebUntil - now) > 0 && rtaWebTap >= 0) {   // Webinterface hat Vorrang
    if (tap != rtaWebTap) { tap = rtaWebTap; mask = 0; }
    mask |= rtaWebMask;
  }
  if (tap < 0 || !mask) return;   // niemand will ein Spektrum; die DSPi stoppt nach 5 s von selbst
  if (!rtaData) { rtaData = (RtaCh(*)[16])ps_calloc(2 * 16, sizeof(RtaCh)); if (!rtaData) return; }
  if (now - rtaLastPoll < 70) return;
  rtaLastPoll = now;
  if (!rtaCentresOk) {
    uint8_t b[64]; uint16_t n = 0;
    if (dspiLink.get(dspi::MEAS_RTA_CAPS, 0, b, 16, &n) == dspi::ST_OK && n >= 6) rtaOrder = b[5];
    if (dspiLink.get(dspi::MEAS_RTA_BAND_CENTRES, 0, b, 64, &n) == dspi::ST_OK) {
      for (int i = 0; i < 32 && i * 2 + 1 < n; i++) rtaCentre[i] = b[i * 2] | (b[i * 2 + 1] << 8);
      if (dspiLink.get(dspi::MEAS_RTA_BAND_CENTRES, 1, b, 64, &n) == dspi::ST_OK)
        for (int i = 0; i < 5 && i * 2 + 1 < n; i++) rtaCentre[32 + i] = b[i * 2] | (b[i * 2 + 1] << 8);
      rtaCentresOk = true;
    }
  }
  if (tap != rtaTap || mask != rtaMaskSet) {
    uint8_t c[12] = {3, (uint8_t)tap, (uint8_t)(mask & 0xFF), (uint8_t)(mask >> 8), rtaOrder ? rtaOrder : (uint8_t)(st.platform ? 10 : 9), 0, 80, 0, 20, 0, 0, 0};
    if (dspiLink.set(dspi::MEAS_RTA_CONFIG, 0, c, 12) == dspi::ST_OK) { rtaTap = tap; rtaMaskSet = mask; }
    return;
  }
  // je Aufruf einen Kanal lesen (reihum)
  for (int k = 0; k < 16; k++) {
    int c = (rtaNext + k) % 16;
    if (!(mask & (1u << c))) continue;
    rtaNext = c + 1;
    uint8_t b[82]; uint16_t n = 0;
    if (dspiLink.get(dspi::MEAS_RTA_BANDS, c, b, 82, &n) == dspi::ST_OK && n >= 82) {
      RtaCh& r = rtaData[tap][c];
      r.valid = min((int)b[3], RTA_BANDS);
      memcpy(r.avg, b + 8, RTA_BANDS); memcpy(r.pk, b + 45, RTA_BANDS);
      r.at = now;
      dirty = true;
    }
    break;
  }
}
float rtaDb(uint8_t v) { return (v - 243) / 2.0f; }   // 0,5-dB-Schritte, 243 = 0 dBFS

// Spektrum-Element am Display: Balken je Terzband, optional Spitzen (F1)
void drawSpectrum(const lay::El& e) {
  int tap, ch; if (!rtaParse(e.text, tap, ch) || !rtaData) return;
  const RtaCh& r = rtaData[tap][ch];
  int w = max(20, (int)e.w), h = max(10, (int)e.h);
  int nb = r.valid ? r.valid : RTA_BANDS;
  bool fresh = r.at && millis() - r.at < 1000;
  const float floorDb = -72.0f;
  float bw = (float)w / nb;
  for (int i = 0; i < nb; i++) {
    int x0 = e.x + (int)(i * bw), x1 = e.x + (int)((i + 1) * bw) - 1;
    if (x1 < x0) x1 = x0;
    float db = fresh ? rtaDb(r.avg[i]) : floorDb;
    int bh = (int)(constrain((db - floorDb) / -floorDb, 0.0f, 1.0f) * h);
    if (bh > 0) spr.fillRect(x0, e.y + h - bh, x1 - x0 + 1, bh, e.c1);
    if ((e.flags & lay::F1) && fresh) {
      int ph = (int)(constrain((rtaDb(r.pk[i]) - floorDb) / -floorDb, 0.0f, 1.0f) * h);
      if (ph > 0) spr.drawFastHLine(x0, e.y + h - ph, x1 - x0 + 1, e.c2);
    }
  }
}

// /api/rta?tap=0&ch=1  - Webinterface meldet Bedarf (gilt 3 s)
void handleRtaWant() {
  int tap = web.arg("tap").toInt(), ch = web.arg("ch").toInt();
  if (tap < 0 || tap > 1 || ch < 0 || ch > 15) { web.send(400, "text/plain", "?"); return; }
  rtaWebTap = tap; rtaWebMask = 1u << ch; rtaWebUntil = millis() + 3000;
  web.send(200, "text/plain", "ok");
}
// fuer /api/state: frische Spektren als Hex [Abgriff, Kanal, Baender, "avg", "pk"]
void jsonRta(Json& j) {
  j.add("\"rta\":[");
  if (!rtaData) { j.add("],"); return; }
  bool first = true;
  uint32_t now = millis();
  for (int t = 0; t < 2; t++)
    for (int c = 0; c < 16; c++) {
      const RtaCh& r = rtaData[t][c];
      if (!r.at || now - r.at > 1000) continue;
      static const char* HX = "0123456789abcdef";
      char a[RTA_BANDS * 2 + 1], p[RTA_BANDS * 2 + 1];
      for (int i = 0; i < RTA_BANDS; i++) { a[i * 2] = HX[r.avg[i] >> 4]; a[i * 2 + 1] = HX[r.avg[i] & 15]; p[i * 2] = HX[r.pk[i] >> 4]; p[i * 2 + 1] = HX[r.pk[i] & 15]; }
      a[RTA_BANDS * 2] = p[RTA_BANDS * 2] = 0;
      j.add("%s[%d,%d,%u,\"%s\",\"%s\"]", first ? "" : ",", t, c, r.valid, a, p);
      first = false;
    }
  j.add("],");
}

// ======================= Web-Endpunkte ====================================
void setupWebExtras() {
  web.on("/api/fx", HTTP_GET, []() { markWeb(); sendFx(); });
  web.on("/api/fx", HTTP_POST, []() { markWeb(); handleFxSet(); });
  web.on("/api/ir", HTTP_GET, []() { markWeb(); sendIr(); });
  web.on("/api/ir", HTTP_POST, []() { markWeb(); handleIrSet(); });
  web.on("/api/rta", []() { markWeb(); handleRtaWant(); });
  web.on("/api/matrix", HTTP_GET, []() { markWeb(); sendMatrix(); });
  web.on("/api/matrix", HTTP_POST, []() { markWeb(); handleMatrixSet(); });
}

// ======================= WLAN-Symbol ======================================
// Stufe 0..4 aus dem RSSI; die Anzeige laeuft weich hinterher. Verbindet = Lauflicht, Hotspot = "AP",
// getrennt = blinkendes rotes X.
float wifiShown = 0; uint32_t wifiT = 0;
int wifiLevelOf(int rssi) { return rssi >= -55 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : rssi >= -85 ? 1 : 0; }
// 0..4 Stufe, 5 getrennt, 6 verbindet, 7 Hotspot (auch Quelle "wifi" der Zustandsbilder)
int wifiState() {
  if (apMode) return 7;
  if (WiFi.status() == WL_CONNECTED) return wifiLevelOf(WiFi.RSSI());
  return ncfg.ssid[0] ? 6 : 5;
}
uint16_t mix565(uint16_t a, uint16_t b, float t) {
  t = constrain(t, 0.0f, 1.0f);
  int r = ((a >> 11) & 31) + (int)((((b >> 11) & 31) - ((a >> 11) & 31)) * t);
  int g = ((a >> 5) & 63) + (int)((((b >> 5) & 63) - ((a >> 5) & 63)) * t);
  int bl = (a & 31) + (int)(((b & 31) - (a & 31)) * t);
  return (r << 11) | (g << 5) | bl;
}
void drawWifi(const lay::El& e) {
  uint32_t now = millis();
  float dt = wifiT ? min(0.5f, (now - wifiT) / 1000.0f) : 0; wifiT = now;
  int ws = wifiState(), w = max(8, (int)e.w), h = max(6, (int)e.h);
  float target = ws <= 4 ? ws : 0;
  if (wifiShown < target) wifiShown = min(target, wifiShown + 4 * dt); else wifiShown = max(target, wifiShown - 4 * dt);
  uint16_t on = e.c1;
  if ((e.flags & lay::F3) && ws <= 4) on = ws >= 3 ? 0x07E0 : ws == 2 ? 0xFFE0 : 0xFB20;
  // Anteil 0..1 je Stufe (1..4); beim Verbinden ein Lauflicht
  auto amount = [&](int i) -> float {
    if (ws == 6) return ((now / 250) % 5) == (uint32_t)i ? 1.0f : 0.0f;
    if (ws > 4) return 0;
    return constrain(wifiShown - (i - 1), 0.0f, 1.0f);
  };
  if (e.flags & lay::F1) {   // Balken
    int gap = max(1, w / 12), bw = max(1, (w - 3 * gap) / 4);
    for (int i = 1; i <= 4; i++) {
      int bh = h * i / 4, x = e.x + (i - 1) * (bw + gap), y = e.y + h - bh;
      float a = amount(i);
      spr.fillRect(x, y, bw, bh, e.c2);
      if (a > 0) { int fh = max(1, (int)(bh * a)); spr.fillRect(x, y + bh - fh, bw, fh, on); }
    }
  } else {                   // Faecher: Punkt + drei Boegen
    int cx = e.x + w / 2, cy = e.y + h - 1, th = max(1, h / 7);
    float r1 = h / 4.0f;
    spr.fillCircle(cx, cy - th / 2, max(1, (int)(r1 * 0.55f)), mix565(e.c2, on, amount(1)));
    for (int i = 2; i <= 4; i++) {
      int ro = (int)(h * i / 4.0f), ri = max(0, ro - th);
      spr.fillArc(cx, cy, ro, ri, 225, 315, mix565(e.c2, on, amount(i)));
    }
  }
  spr.setTextFont(1); spr.setTextSize(1);
  if (ws == 7) { spr.setTextDatum(MC_DATUM); spr.setTextColor(e.c1); spr.drawString("AP", e.x + w / 2, e.y + h / 2); }
  if (ws == 5 && (now / 500) % 2 == 0) {
    spr.drawWideLine(e.x + 1, e.y + 1, e.x + w - 2, e.y + h - 2, 1.0f, M_RED);
    spr.drawWideLine(e.x + w - 2, e.y + 1, e.x + 1, e.y + h - 2, 1.0f, M_RED);
  }
  if ((e.flags & lay::F2) && WiFi.status() == WL_CONNECTED) {
    char t[12]; snprintf(t, sizeof t, "%d dBm", WiFi.RSSI());
    spr.setTextDatum(BL_DATUM); spr.setTextColor(e.c1); spr.drawString(t, e.x + w + 3, e.y + h);
  }
}

// ======================= Zustandsbild =====================================
// Quelle -> Zahl; feste Zustaende sind Zahlen (z. B. Mute 0/1), die Tabelle gilt "ab Wert".
bool stateValue(const char* src, float& v) {
  if (!strcmp(src, "wifi")) { v = wifiState(); return true; }
  if (!strcmp(src, "radio")) { radio::State r = radioP.state(); v = !radioP.on() ? 0 : r == radio::ERROR ? 2 : r == radio::PLAYING ? 1 : 3; return true; }
  if (!strcmp(src, "mute")) { v = st.mute; return true; }
  if (!strcmp(src, "input")) { if (st.srcIdx == 0xFF) return false; v = st.srcIdx; return true; }
  if (!strcmp(src, "preset")) { v = st.preset + 1; return true; }
  if (!strcmp(src, "clip")) { uint32_t now = millis(); bool c = (int32_t)(clipUntil - now) > 0; for (int i = 0; i < MAX_CH && !c; i++) c = chClipped(i, now); v = c; return true; }
  if (!strcmp(src, "lim")) { float m = 0; for (int o = 0; o < 16; o++) m = max(m, limGR[o]); v = m; return true; }
  if (!strcmp(src, "rssi")) { v = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : -100; return true; }
  if (!strcmp(src, "vol")) { v = st.mute ? -128 : (isnan(volTarget) ? st.volume : volTarget); return true; }
  if (!strcmp(src, "lvl")) { v = max(chl[0].lvl, chl[1].lvl); return true; }
  if (!strcmp(src, "cpu")) { v = max(st.cpu0, st.cpu1); return true; }
  if (!strcmp(src, "temp")) { if (isnan(sinfo.tempC)) return false; v = sinfo.tempC; return true; }
  if (!strcmp(src, "rbuf")) { v = radioP.on() ? radioP.bufferPct() : 0; return true; }
  return false;
}
int8_t stCur[lay::MAX_EL];   // aktuelle Zeile je Element (fuer die Hysterese)

// waehlt die Tabellenzeile: groesste Schwelle <= Wert; nach unten erst Hysterese unterschreiten
int stateRow(const lay::Layout& L, int idx, const lay::El& e) {
  float v;
  if (!e.rn || !stateValue(e.text, v)) return -1;
  int best = -1;   // Zeile mit der groessten Schwelle <= Wert (Reihenfolge der Zeilen egal)
  for (int r = 0; r < e.rn; r++) { int16_t th = L.rows[e.r0 + r].th; if (v >= th && (best < 0 || th > L.rows[e.r0 + best].th)) best = r; }
  int cur = idx < lay::MAX_EL ? stCur[idx] : -1;
  if (cur >= 0 && cur < e.rn && best < cur && e.font && v > L.rows[e.r0 + cur].th - e.font) best = cur;   // Hysterese
  if (idx < lay::MAX_EL) stCur[idx] = best;
  return best;
}
bool stateBox(const lay::Layout& L, const lay::El& e, int& x, int& y, int& w, int& h) {
  for (int r = 0; r < e.rn; r++) {
    const lay::Row& row = L.rows[e.r0 + r];
    LGFX_Sprite* im = imgGet(row.file, 0, 0);
    if (im) { x = e.x; y = e.y; w = im->width() / max(1, (int)row.frames); h = im->height(); return true; }
  }
  return false;
}
void drawStateImg(const lay::Layout& L, int idx, const lay::El& e) {
  int r = stateRow(L, idx, e);
  if (r < 0) return;
  const lay::Row& row = L.rows[e.r0 + r];
  LGFX_Sprite* im = imgGet(row.file, 0, 0);
  if (!im) return;
  if (row.frames <= 1) { im->pushSprite(&spr, e.x, e.y, IMG_KEY); return; }
  int fw = im->width() / row.frames;
  int fps = max(1, (int)e.size);
  int fr = (millis() * fps / 1000) % row.frames;
  spr.setClipRect(e.x, e.y, fw, im->height());
  im->pushSprite(&spr, e.x - fr * fw, e.y, IMG_KEY);
  spr.clearClipRect();
}
// fuer /api/state: Zustand der Quellen, damit die Vorschau im Browser dieselbe Zeile waehlt
void jsonStates(Json& j) {
  static const char* SRC[] = {"wifi", "radio", "mute", "input", "preset", "clip", "lim", "rssi", "vol", "lvl", "cpu", "temp", "rbuf"};
  j.add("\"sv\":{");
  bool first = true;
  for (const char* s : SRC) { float v; if (!stateValue(s, v)) continue; j.add("%s\"%s\":%.1f", first ? "" : ",", s, v); first = false; }
  j.add("},");
}

// ======================= Routing-Matrix ===================================
// ROUTE.MATRIX_ROUTE, wValue = (Eingang << 8) | Ausgang, 8 Byte: an, Phase gedreht, 2x reserviert, f32 dB
int matrixInputs() { return st.platform ? 8 : 2; }

void sendMatrix() {
  if (!st.online) { web.send(503, "application/json", "{\"online\":false}"); return; }
  static char* buf = (char*)ps_malloc(6144);
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 6144);
  int nIn = matrixInputs(), nOut = st.numOutputs;
  // Die Zeilen sind die Eingangskanaele 1..8; sie werden von der gerade gewaehlten Quelle gespeist
  // (USB, S/PDIF, I2S ...). Wie viele davon die Quelle liefert, steht in INPUT.STATUS.
  uint8_t is[12]; uint16_t isn = 0; int src = st.srcIdx == 0xFF ? 0 : st.srcIdx, act = 2;
  if (dspiLink.get(dspi::INPUT_STATUS, 0, is, 12, &isn) == dspi::ST_OK && isn >= 2) { src = is[0]; act = is[1]; }
  j.add("{\"online\":true,\"nIn\":%d,\"nOut\":%d,\"outEn\":%u,\"gen\":%lu,\"src\":%d,\"act\":%d,\"x\":[", nIn, nOut, st.outEnabled, (unsigned long)matrixGen, src, act);
  for (int i = 0; i < nIn; i++) {
    j.add("%s[", i ? "," : "");
    for (int o = 0; o < nOut; o++) {
      uint8_t b[8]; uint16_t n = 0; float g = 0;
      bool ok = dspiLink.get(dspi::ROUTE_MATRIX_ROUTE, (uint16_t)((i << 8) | o), b, 8, &n) == dspi::ST_OK && n == 8;
      if (ok) memcpy(&g, b + 4, 4);
      if (ok) j.add("%s[%u,%u,%.1f]", o ? "," : "", b[0], b[1], g); else j.add("%snull", o ? "," : "");
    }
    j.add("]");
  }
  j.add("]}");
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", buf);
}

// POST /api/matrix  in=&out=&en=&ph=&g=   |  action=revert (gespeichertes Preset neu laden)
void handleMatrixSet() {
  if (!st.online) { web.send(503, "text/plain", "DSPi nicht verbunden"); return; }
  if (web.arg("action") == "revert") {
    loadPreset(st.preset);   // wie die Preset-Knoepfe: laden, warten, Anzeige auffrischen
    matrixGen++;
    web.send(200, "text/plain", "ok");
    return;
  }
  int i = web.arg("in").toInt(), o = web.arg("out").toInt();
  if (i < 0 || i >= matrixInputs() || o < 0 || o >= st.numOutputs) { web.send(400, "text/plain", "Kreuzungspunkt?"); return; }
  uint8_t b[8] = {0};
  b[0] = web.arg("en").toInt() ? 1 : 0;
  b[1] = web.arg("ph").toInt() ? 1 : 0;
  float g = constrain(web.arg("g").toFloat(), -60.0f, 12.0f);
  memcpy(b + 4, &g, 4);
  int r = dspiLink.set(dspi::ROUTE_MATRIX_ROUTE, (uint16_t)((i << 8) | o), b, 8);
  if (r == dspi::ST_OK) { matrixGen++; web.send(200, "text/plain", "ok"); }
  else { char t[40]; snprintf(t, sizeof t, "abgelehnt (Code 0x%02X)", r & 0xFF); web.send(400, "text/plain", t); }
}
