// MatrixRegen.ino - "digitaler Regen" wie im Film
//
// Vollbild (manuell, per Web/MQTT, als Bildschirmschoner) und als Designer-Element.
// Mit anderen Geraeten synchron ueber das gemeinsame UDP-Protokoll docs/matrix-sync.md:
// uebers Netz gehen nur Start/Stopp/Takt, den Regen rechnet jedes Geraet selbst
// (MatrixRain.h). Globale Variablen mxs/mxcfg stehen in DSPi_Bedienteil.ino.

static const uint8_t MX_SAVER_MIN[] = {1, 2, 5, 10, 15, 30, 60};
NetworkUDP mxUdp;
bool mxUdpOn = false;
uint32_t mxUdpIp = 0;
char mxRecent[6][9];
uint8_t mxRecentI = 0;
MxPeer mxPeers[12];
struct MxResend { char buf[512]; uint16_t len = 0; uint8_t left = 0; uint32_t next = 0; } mxRs;
uint32_t mxHelloAt = 0, mxBeatTx = 0, mxLastDraw = 0, mxSaverAct = 0xFFFFFFFF;
float mxBeatAvg = 0;
uint64_t mxElReveal[lay::MAX_EL];
uint8_t mxLvl = 0; uint32_t mxLvlAt = 0, mxPkAt = 0;   // Musiktakt (eigene Pegel oder empfangen)

// ---------------- Einstellungen ----------------
void mxLoad() {
  mxcfg.sync = prefs.getBool("mxsync", true);
  mxcfg.bcast = prefs.getBool("mxbc", false);
  prefs.getString("mxnet", mxcfg.net, sizeof mxcfg.net);
  prefs.getString("mxgrp", mxcfg.grp, sizeof mxcfg.grp);
  mxcfg.dur = prefs.getUShort("mxdur", 60);
  mxcfg.spd = constrain(prefs.getUShort("mxspd", 100), 25, 400);
  mxcfg.dens = constrain(prefs.getUChar("mxdens", 40), 1, 100);
  mxcfg.col = prefs.getULong("mxcol", 0x00FF41) & 0xFFFFFF;
  prefs.getString("mxtxt", mxcfg.txt, sizeof mxcfg.txt);
  mxcfg.saver = min((int)prefs.getUChar("mxsav", 0), 2);
  mxcfg.saverIdx = min((int)prefs.getUChar("mxsavm", 2), (int)sizeof MX_SAVER_MIN - 1);
  mxcfg.beat = prefs.getBool("mxbeat", true);
  mxcfg.scale = constrain(prefs.getUChar("mxsc", 2), 1, 3);
}

void mxSave() {
  prefs.putBool("mxsync", mxcfg.sync);
  prefs.putBool("mxbc", mxcfg.bcast);
  prefs.putString("mxnet", mxcfg.net);
  prefs.putString("mxgrp", mxcfg.grp);
  prefs.putUShort("mxdur", mxcfg.dur);
  prefs.putUShort("mxspd", mxcfg.spd);
  prefs.putUChar("mxdens", mxcfg.dens);
  prefs.putULong("mxcol", mxcfg.col);
  prefs.putString("mxtxt", mxcfg.txt);
  prefs.putUChar("mxsav", mxcfg.saver);
  prefs.putUChar("mxsavm", mxcfg.saverIdx);
  prefs.putBool("mxbeat", mxcfg.beat);
  prefs.putUChar("mxsc", mxcfg.scale);
}

uint16_t mxRgb565(uint32_t c) { return ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x1F); }

// ---------------- Zeichnen ----------------
// Zellraster: Zeichen 5 x 7 Punkte in Groesse s, dazwischen 1 Pixel Abstand
void mxGlyph(int x, int y, int s, uint8_t g, uint16_t col) {
  const uint8_t* b = mx::MX_GLYPH[g % mx::NG];
  for (int r = 0; r < 7; r++) {
    uint8_t row = b[r];
    int c = 0;
    while (c < 5) {   // waagerechte Laeufe am Stueck zeichnen
      if (!(row & (0x10 >> c))) { c++; continue; }
      int c0 = c;
      while (c < 5 && (row & (0x10 >> c))) c++;
      spr.fillRect(x + c0 * s, y + r * s, (c - c0) * s, s, col);
    }
  }
}

// Zeichnet den Regen in den Rahmen (x0, y0, w, h). t = ms seit Start, gain = Helligkeit 0..1.
// txt erscheint in der mittleren Zeile, sobald ein Tropfen die Spalte durchlaufen hat (reveal).
void mxRender(int x0, int y0, int w, int h, int s, const mx::Params& p, int32_t t, uint16_t col,
              const char* txt, uint64_t* reveal, float gain) {
  s = constrain(s, 1, 3);
  const int cw = 5 * s + 1, ch = 7 * s + 1;
  int W = w / cw, H = h / ch;
  if (W < 1 || H < 1) return;
  if (W > 64) W = 64;
  const int ox = x0 + (w - W * cw) / 2 + 1, oy = y0 + (h - H * ch) / 2 + 1;
  gain = constrain(gain, 0.0f, 1.0f);
  const uint16_t head = blend565(TFT_BLACK, blend565(col, TFT_WHITE, 0.7f), gain);
  int tl = txt ? min((int)strlen(txt), W) : 0;
  const int trow = H / 2, tc0 = (W - tl) / 2;
  spr.setClipRect(x0, y0, w, h);
  for (int c = 0; c < W; c++) {
    mx::forDrops(p, c, H, t, [&](int32_t y, int L) {
      for (int k = L - 1; k >= 0; k--) {   // Schweif zuerst, Kopf zuletzt (oben drauf)
        int32_t row = y - k;
        if (row < 0 || row >= H) continue;
        uint8_t g;
        uint16_t cc;
        if (k == 0) {
          g = mx::hash(p.seed ^ 0x5BD1E995U, c, row, (uint32_t)t / 70) % mx::NG;
          cc = head;
        } else {
          uint32_t ph = mx::mix(c * 7919u + row * 104729u + p.seed);
          uint32_t per = 300 + ph % 900;
          g = mx::mix(ph ^ (((uint32_t)t + ph % per) / per)) % mx::NG;
          float in = 1.0f - (float)k / L;   // Schweif wird nach oben schnell dunkel
          cc = blend565(TFT_BLACK, col, (0.1f + 0.9f * in * in) * gain);
        }
        mxGlyph(ox + c * cw, oy + row * ch, s, g, cc);
      }
      if (reveal && tl && c >= tc0 && c < tc0 + tl && y >= trow) *reveal |= 1ull << c;
    });
  }
  if (tl && reveal) {
    spr.setFont(&fonts::Font0);
    spr.setTextSize(s);
    spr.setTextDatum(TL_DATUM);
    uint16_t tc = blend565(TFT_BLACK, blend565(col, TFT_WHITE, 0.45f), gain);
    for (int i = 0; i < tl; i++) {
      int c = tc0 + i;
      if (!(*reveal & (1ull << c))) continue;
      int x = ox + c * cw, y = oy + trow * ch;
      spr.fillRect(x - 1, y - 1, cw, ch, TFT_BLACK);
      char ch1 = txt[i];
      if ((uint8_t)ch1 < 32 || (uint8_t)ch1 > 126) ch1 = '?';
      spr.setTextColor(tc);
      spr.drawChar(ch1, x, y);
    }
    spr.setTextSize(1);
    spr.setFont(&fonts::Font2);
  }
  spr.clearClipRect();
}

// Helligkeit fuer das Vollbild: Ausblenden und Musiktakt
float mxGain(uint32_t now) {
  float g = 1.0f;
  if (mxs.fading && mxs.fadeMs) g = 1.0f - (float)(now - mxs.fadeT0) / mxs.fadeMs;
  if (mxcfg.beat && now - mxLvlAt < 600) {
    float b = 0.55f + 0.45f * mxLvl / 255.0f;
    uint32_t dp = now - mxPkAt;
    if (dp < 250) b += 0.35f * (1.0f - dp / 250.0f);
    g *= min(b, 1.0f);
  }
  return constrain(g, 0.0f, 1.0f);
}

void drawMatrixScreen() {
  uint32_t now = millis();
  mxLastDraw = now;
  spr.fillSprite(TFT_BLACK);
  mxRender(0, 0, 320, 170, mxcfg.scale, mxs.p, (int32_t)(now - mxs.t0ms), mxs.col565, mxs.txt, &mxs.reveal, mxGain(now));
  spr.pushSprite(0, 0);
}

bool mxShown() { return mxs.on && screen == SCR_MAIN && !standby && !otaActive; }

// Designer-Element: laeuft dauerhaft mit festem Zufallswert je Element
void drawMatrixEl(int idx, const lay::El& e) {
  if (e.w < 6 || e.h < 8) return;
  mx::Params p;
  p.seed = 0xC0FFEEu + idx * 7919u;
  p.dens = constrain(e.c2 & 0xFF, 1, 100);
  p.spd = constrain((e.c2 >> 8) * 5, 25, 400);
  uint32_t now = millis();
  float g = 1.0f;
  if ((e.flags & lay::F1) && now - mxLvlAt < 600) g = 0.4f + 0.6f * mxLvl / 255.0f;
  int32_t t = (int32_t)(now & 0x3FFFFFFF);
  if (idx < 0 || idx >= lay::MAX_EL) return;
  mxRender(e.x, e.y, e.w, e.h, max(1, (int)e.size), p, t, e.c1, e.text, &mxElReveal[idx], g);
}
void mxResetElements() { memset(mxElReveal, 0, sizeof mxElReveal); }

// ---------------- Ablauf ----------------
int mxRows() { int s = constrain(mxcfg.scale, 1, 3); return 170 / (7 * s + 1); }

void mxEnd() {
  if (!mxs.on) return;
  bool back = mxs.wasStandby;
  mxs.on = false;
  mxSaverAct = lastActivity;   // Bildschirmschoner erst nach neuer Bedienung wieder
  dirty = true;
  Serial.println("Matrix: Ende");
  if (back) enterStandby();
}

void mxFade(uint32_t ms) {
  if (!mxs.on) return;
  if (!ms) { mxEnd(); return; }
  if (mxs.fading) return;
  mxs.fading = true; mxs.fadeT0 = millis(); mxs.fadeMs = min(ms, (uint32_t)10000);
}

// laeuft in jedem loop(): Ende erkennen, Musiktakt aus den eigenen Pegeln
void mxTick(uint32_t now) {
  if (mxs.on) {
    int32_t t = (int32_t)(now - mxs.t0ms);
    if (mx::finished(mxs.p, mxRows(), t)) mxEnd();
    else if (mxs.fading && now - mxs.fadeT0 >= mxs.fadeMs) mxEnd();
  }
  if (st.online && numChannels) {
    static uint32_t last = 0;
    if (now - last >= 50) {
      last = now;
      float db = max(chl[0].lvl, chl[1].lvl);
      uint8_t lvl = (uint8_t)constrain((db + 48.0f) / 48.0f * 255.0f, 0.0f, 255.0f);
      bool pk = lvl > mxBeatAvg + 35 && now - mxPkAt > 180;
      mxBeatAvg += (lvl - mxBeatAvg) * 0.05f;
      mxLvl = lvl; mxLvlAt = now;
      if (pk) mxPkAt = now;
      if (mxs.on && mxs.shared && mxcfg.beat && mxUdpOn && now - mxBeatTx >= 50) {
        mxBeatTx = now;
        char b[96];
        snprintf(b, sizeof b, "{\"p\":\"mx\",\"v\":1,\"cmd\":\"beat\",\"id\":\"%s\",\"lvl\":%u,\"pk\":%d%s}",
                 mxs.id, lvl, pk ? 1 : 0, mxNetField());
        mxSendNow(b, strlen(b));
      }
    }
  }
}

// Vollbild aktiv: Bedienung beendet den Regen (nur hier bzw. fuer alle, wenn von hier gestartet)
bool mxService(uint32_t now) {
  if (standby) { mxs.wasStandby = false; mxEnd(); return false; }   // z. B. Sleep-Timer abgelaufen
  bool input = readDetents() != 0;
  if (btnEnc.poll() != EV_NONE) input = true;
  if (btnNext.poll() != EV_NONE) input = true;
  if (btnPrev.poll() != EV_NONE) input = true;
  if (input) {
    lastActivity = now;
    mxs.wasStandby = false;
    if (st.online) cancelSleepFadeOnInput();
    if (mxs.mine && mxs.shared) mxSendStop(mxs.id, 500);
    mxEnd();
    mxSaverAct = lastActivity;
    return true;
  }
  if (st.online) {
    static uint32_t lastSt = 0;
    if (now - lastMeterPoll >= METER_POLL_MS) pollMeters();
    if (now - lastSt > 3000) { lastSt = now; pollState(); }
    sleepLoop(now);
  }
  if (mxShown() && now - mxLastDraw >= 33) drawMatrixScreen();
  return true;
}

// Bildschirmschoner: nach der eingestellten Zeit ohne Bedienung, endet spaetestens beim Standby
void mxSaverCheck(uint32_t now) {
  if (!mxcfg.saver || mxs.on || tt.running || lastActivity == mxSaverAct) return;
  uint32_t idleMs = now - lastActivity, need = MX_SAVER_MIN[mxcfg.saverIdx] * 60000UL;
  if (idleMs < need) return;
  uint32_t durS = 0;
  uint16_t sb = STANDBY_MIN[cfg.standbyIdx];
  if (sb) {
    uint32_t sbMs = sb * 60000UL;
    if (sbMs <= idleMs + 5000) return;
    durS = (sbMs - idleMs) / 1000;
  }
  mxSaverAct = lastActivity;
  mxStart(mxcfg.saver == 2, durS, true);
}

// ---------------- Netz ----------------
int64_t mxEpochMs() { struct timeval tv; gettimeofday(&tv, nullptr); return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000; }
bool mxTimeOk() { struct tm t; return timeValid(&t); }

const char* mxNetField() {
  static char b[48];
  if (!mxcfg.net[0]) return "";
  char e[24]; jsonEscape(e, sizeof e, mxcfg.net);
  snprintf(b, sizeof b, ",\"net\":\"%s\"", e);
  return b;
}

const char* mxSrcName() { return devName[0] ? devName : DEVICE_NAME; }

void mxSendNow(const char* b, size_t n) {
  if (!mxUdpOn) return;
  IPAddress to = mxcfg.bcast ? WiFi.broadcastIP() : IPAddress(mx::GROUP[0], mx::GROUP[1], mx::GROUP[2], mx::GROUP[3]);
  if (!mxUdp.beginPacket(to, mx::PORT)) return;
  mxUdp.write((const uint8_t*)b, n);
  mxUdp.endPacket();
}

// start/stop: sofort und noch zweimal im Abstand von 150 ms
void mxSend3(const char* b) {
  size_t n = strlen(b);
  if (n >= sizeof mxRs.buf) return;
  mxSendNow(b, n);
  memcpy(mxRs.buf, b, n + 1); mxRs.len = n; mxRs.left = 2; mxRs.next = millis() + 150;
}

void mxSendStop(const char* id, uint32_t fade) {
  char b[128];
  snprintf(b, sizeof b, "{\"p\":\"mx\",\"v\":1,\"cmd\":\"stop\",\"id\":\"%s\",\"fade\":%lu%s}", id, (unsigned long)fade, mxNetField());
  mxSend3(b);
}

void mxSendHello() {
  char b[200], s[40], g[24];
  jsonEscape(s, sizeof s, mxSrcName()); jsonEscape(g, sizeof g, mxcfg.grp);
  snprintf(b, sizeof b, "{\"p\":\"mx\",\"v\":1,\"cmd\":\"hello\",\"src\":\"%s\",\"kind\":\"bedienteil\",\"grp\":\"%s\",\"ver\":\"%s\"%s}",
           s, g, FW_VERSION, mxNetField());
  mxSendNow(b, strlen(b));
}

// ---- kleine JSON-Leser fuer flache Objekte ----
const char* mxKey(const char* js, const char* k) {
  char pat[16]; snprintf(pat, sizeof pat, "\"%s\"", k);
  size_t pl = strlen(pat);
  for (const char* p = strstr(js, pat); p; p = strstr(p + 1, pat)) {
    if (p > js && p[-1] == '\\') continue;
    const char* q = p + pl;
    while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
    if (*q != ':') continue;
    q++;
    while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
    return q;
  }
  return nullptr;
}
bool mxNum(const char* js, const char* k, int64_t& out) {
  const char* v = mxKey(js, k);
  if (!v) return false;
  char* e; double d = strtod(v, &e);
  if (e == v || !isfinite(d)) return false;
  out = (int64_t)d;
  return true;
}
bool mxStr(const char* js, const char* k, char* out, size_t n) {
  const char* v = mxKey(js, k);
  if (!v || *v != '"' || !n) return false;
  v++;
  size_t o = 0;
  auto put = [&](char c) { if (o + 1 < n) out[o++] = c; };
  while (*v && *v != '"') {
    char c = *v++;
    if (c != '\\') { put(c); continue; }
    c = *v++;
    if (!c) break;
    if (c == 'n' || c == 't' || c == 'r') { put(' '); continue; }
    if (c == 'u') {
      unsigned u = 0;
      for (int i = 0; i < 4 && isxdigit((uint8_t)*v); i++, v++) u = u * 16 + (isdigit((uint8_t)*v) ? *v - '0' : (tolower(*v) - 'a' + 10));
      if (u < 0x80) put((char)u);
      else if (u < 0x800) { if (o + 2 < n) { put(0xC0 | (u >> 6)); put(0x80 | (u & 0x3F)); } }
      else if (o + 3 < n) { put(0xE0 | (u >> 12)); put(0x80 | ((u >> 6) & 0x3F)); put(0x80 | (u & 0x3F)); }
      continue;
    }
    put(c);   // \" \\ \/
  }
  out[o] = 0;
  return true;
}

bool mxSeen(const char* id) {
  for (auto& r : mxRecent) if (!strcmp(r, id)) return true;
  strlcpy(mxRecent[mxRecentI], id, sizeof mxRecent[0]);
  mxRecentI = (mxRecentI + 1) % 6;
  return false;
}

// Start ausfuehren - fuer empfangene und fuer eigene Pakete derselbe Weg
void mxOnStart(const char* js, bool own, bool shared) {
  char id[9];
  if (!mxStr(js, "id", id, sizeof id) || !id[0]) return;
  if (mxSeen(id)) return;
  char grp[17] = "*";
  mxStr(js, "grp", grp, sizeof grp);
  if (strcmp(grp, "*") && (!mxcfg.grp[0] || strcmp(grp, mxcfg.grp))) return;
  int64_t t0 = 0, dur = 0, seed = 1, spd = 100, dens = 60;
  mxNum(js, "t0", t0); mxNum(js, "dur", dur); mxNum(js, "seed", seed);
  mxNum(js, "spd", spd); mxNum(js, "dens", dens);
  if (dur < 0) dur = 0;
  int32_t offset = 500;
  if (t0 > 0 && mxTimeOk()) {
    int64_t d = t0 - mxEpochMs();
    if (d > -86400000LL && d < 86400000LL) offset = (int32_t)d;   // sonst gilt t0 als ungueltig
  }
  if (dur > 0 && -offset > dur * 1000) return;   // schon vorbei
  bool wasSb = mxs.on ? mxs.wasStandby : standby;   // Display war im Standby -> danach wieder dorthin
  mxs = MxSession();
  strlcpy(mxs.id, id, sizeof mxs.id);
  mxs.p.seed = (uint32_t)seed;
  mxs.p.spd = constrain((int)spd, 25, 400);
  mxs.p.dens = constrain((int)dens, 1, 100);
  mxs.p.durMs = (uint32_t)min(dur, (int64_t)2000000) * 1000;
  mxs.t0ms = millis() + offset;
  char col[10] = "";
  mxs.colRgb = 0x00FF41;
  if (mxStr(js, "col", col, sizeof col) && col[0] == '#' && strlen(col) == 7) mxs.colRgb = strtoul(col + 1, nullptr, 16);
  mxs.col565 = mxRgb565(mxs.colRgb);
  mxStr(js, "txt", mxs.txt, sizeof mxs.txt);
  mxStr(js, "src", mxs.src, sizeof mxs.src);
  mxs.mine = own; mxs.shared = shared;
  mxs.on = true;
  mxs.wasStandby = wasSb;
  if (standby) { standby = false; applyBrightness(); }
  if (screen == SCR_MAIN) mxLastDraw = 0;
  dirty = true;
  Serial.printf("Matrix: Start %s von %s (%s), t0 in %ld ms\n", mxs.id, mxs.src, shared ? "alle" : "lokal", (long)offset);
}

void mxHandle(const char* js, uint32_t from) {
  char p[8];
  if (!mxStr(js, "p", p, sizeof p) || strcmp(p, "mx")) return;
  char net[17] = "";
  mxStr(js, "net", net, sizeof net);
  if (strcmp(net, mxcfg.net)) return;
  char cmd[12];
  if (!mxStr(js, "cmd", cmd, sizeof cmd)) return;
  if (!strcmp(cmd, "start")) mxOnStart(js, false, true);
  else if (!strcmp(cmd, "stop")) {
    char id[9] = ""; int64_t fade = 1000;
    mxStr(js, "id", id, sizeof id); mxNum(js, "fade", fade);
    if (mxs.on && (!strcmp(id, "*") || !strcmp(id, mxs.id))) mxFade((uint32_t)constrain(fade, (int64_t)0, (int64_t)10000));
  } else if (!strcmp(cmd, "beat")) {
    char id[9] = ""; int64_t lvl = 0, pk = 0;
    mxStr(js, "id", id, sizeof id); mxNum(js, "lvl", lvl); mxNum(js, "pk", pk);
    // eigene Pegel haben Vorrang
    if (mxs.on && !strcmp(id, mxs.id) && !(st.online && numChannels)) {
      mxLvl = constrain((int)lvl, 0, 255); mxLvlAt = millis();
      if (pk) mxPkAt = millis();
    }
  } else if (!strcmp(cmd, "hello")) {
    MxPeer n = {};
    mxStr(js, "src", n.src, sizeof n.src); mxStr(js, "kind", n.kind, sizeof n.kind);
    mxStr(js, "grp", n.grp, sizeof n.grp); mxStr(js, "ver", n.ver, sizeof n.ver);
    n.ip = from; n.seen = millis();
    int slot = -1;
    for (int i = 0; i < 12; i++) if (mxPeers[i].seen && mxPeers[i].ip == from && !strcmp(mxPeers[i].src, n.src)) slot = i;
    if (slot < 0) for (int i = 0; i < 12; i++) if (!mxPeers[i].seen || millis() - mxPeers[i].seen > 180000) { slot = i; break; }
    if (slot >= 0) mxPeers[slot] = n;
  }
}

// Start von hier: shared = fuer alle Geraete (wenn Sync an), sonst nur dieses Display
bool mxStart(bool shared, uint32_t durS, bool saver) {
  shared = shared && mxcfg.sync && mxUdpOn;
  char id[9]; snprintf(id, sizeof id, "%08lx", (unsigned long)esp_random());
  int64_t t0 = mxTimeOk() ? mxEpochMs() + 500 : 0;
  char txt[72], src[48];
  jsonEscape(txt, sizeof txt, mxcfg.txt); jsonEscape(src, sizeof src, mxSrcName());
  char b[480];
  snprintf(b, sizeof b,
           "{\"p\":\"mx\",\"v\":1,\"cmd\":\"start\",\"id\":\"%s\",\"t0\":%lld,\"dur\":%lu,\"seed\":%lu,\"spd\":%u,\"dens\":%u,"
           "\"col\":\"#%06lX\",\"txt\":\"%s\",\"grp\":\"*\",\"src\":\"%s\"%s}",
           id, (long long)t0, (unsigned long)durS, (unsigned long)esp_random(), mxcfg.spd, mxcfg.dens,
           (unsigned long)mxcfg.col, txt, src, mxNetField());
  if (shared) mxSend3(b);
  mxOnStart(b, true, shared);
  mxs.saver = saver;
  if (!saver) mxSaverAct = lastActivity;
  return shared;
}

// Stopp von Web/MQTT: ein gemeinsamer Durchlauf endet ueberall
void mxStopUser() {
  if (!mxs.on) return;
  if (mxs.shared && mxUdpOn) mxSendStop(mxs.id, 1000);
  mxFade(1000);
}

void mxNetLoop(uint32_t now) {
  if (!mxcfg.sync) {
    if (mxUdpOn) { mxUdp.stop(); mxUdpOn = false; }
    return;
  }
  uint32_t ip = (uint32_t)WiFi.localIP();
  if (!mxUdpOn || ip != mxUdpIp) {   // nach Neuverbinden neu anmelden (IGMP)
    if (mxUdpOn) mxUdp.stop();
    mxUdpOn = mxUdp.beginMulticast(IPAddress(mx::GROUP[0], mx::GROUP[1], mx::GROUP[2], mx::GROUP[3]), mx::PORT);
    mxUdpIp = ip;
    mxHelloAt = now + 1500;
    if (!mxUdpOn) return;
  }
  static char* rx = (char*)ps_malloc(600);
  for (int k = 0; k < 6 && rx; k++) {
    int n = mxUdp.parsePacket();
    if (n <= 0) break;
    uint32_t from = (uint32_t)mxUdp.remoteIP();
    int r = mxUdp.read(rx, 599);
    if (r <= 0 || n > 512) continue;
    rx[r] = 0;
    if (from == ip) continue;   // eigenes Paket (Loopback) - wurde schon direkt ausgefuehrt
    mxHandle(rx, from);
  }
  if (mxRs.left && (int32_t)(now - mxRs.next) >= 0) {
    mxSendNow(mxRs.buf, mxRs.len);
    mxRs.left--; mxRs.next = now + 150;
  }
  if ((int32_t)(now - mxHelloAt) >= 0) { mxHelloAt = now + 60000; mxSendHello(); }
}

// ---------------- Web ----------------
void sendRain() {
  static char* buf = (char*)ps_malloc(3072);
  if (!buf) { web.send(500, "text/plain", "kein Speicher"); return; }
  Json j(buf, 3072);
  uint32_t now = millis();
  j.add("{\"cfg\":{");
  j.boolean("sync", mxcfg.sync); j.boolean("bcast", mxcfg.bcast);
  j.str("net", mxcfg.net); j.str("grp", mxcfg.grp);
  j.add("\"dur\":%u,\"spd\":%u,\"dens\":%u,\"col\":\"#%06lX\",", mxcfg.dur, mxcfg.spd, mxcfg.dens, (unsigned long)mxcfg.col);
  j.str("txt", mxcfg.txt);
  j.add("\"saver\":%u,\"saverIdx\":%u,\"scale\":%u,", mxcfg.saver, mxcfg.saverIdx, mxcfg.scale);
  j.boolean("beat", mxcfg.beat, false);
  j.add("},\"saverMin\":[");
  for (size_t i = 0; i < sizeof MX_SAVER_MIN; i++) j.add("%s%u", i ? "," : "", MX_SAVER_MIN[i]);
  j.add("],\"standbyMin\":%u,", STANDBY_MIN[cfg.standbyIdx]);
  j.boolean("udp", mxUdpOn); j.boolean("time", mxTimeOk());
  j.add("\"run\":{");
  j.boolean("on", mxs.on);
  if (mxs.on) {
    j.add("\"t\":%ld,\"dur\":%lu,", (long)(int32_t)(now - mxs.t0ms), (unsigned long)(mxs.p.durMs / 1000));
    j.str("src", mxs.src); j.str("id", mxs.id);
    j.boolean("shared", mxs.shared); j.boolean("mine", mxs.mine); j.boolean("saver", mxs.saver);
  }
  j.boolean("shown", mxShown(), false);
  j.add("},\"peers\":[");
  bool first = true;
  for (auto& p : mxPeers) {
    if (!p.seen || now - p.seen > 180000) continue;
    char s[40], k[24], g[24], v[16];
    jsonEscape(s, sizeof s, p.src); jsonEscape(k, sizeof k, p.kind); jsonEscape(g, sizeof g, p.grp); jsonEscape(v, sizeof v, p.ver);
    j.add("%s{\"src\":\"%s\",\"kind\":\"%s\",\"grp\":\"%s\",\"ver\":\"%s\",\"ip\":\"%s\",\"age\":%lu}", first ? "" : ",",
          s, k, g, v, IPAddress(p.ip).toString().c_str(), (unsigned long)((now - p.seen) / 1000));
    first = false;
  }
  j.add("]}");
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", buf);
}

void handleRainPost() {
  String a = web.arg("action");
  if (a == "start") {
    bool all = web.arg("scope") != "local";
    if (all && !mxcfg.sync) { web.send(400, "text/plain", "Synchronisieren ist ausgeschaltet"); return; }
    if (all && !mxUdpOn) { web.send(400, "text/plain", "UDP nicht bereit (WLAN?)"); return; }
    mxStart(all, mxcfg.dur, false);
    web.send(200, "text/plain", "ok");
  } else if (a == "stop") {
    mxStopUser();
    web.send(200, "text/plain", "ok");
  } else if (a == "cfg") {
    if (web.hasArg("sync")) mxcfg.sync = web.arg("sync") == "1";
    if (web.hasArg("bcast")) mxcfg.bcast = web.arg("bcast") == "1";
    if (web.hasArg("net")) strlcpy(mxcfg.net, web.arg("net").c_str(), sizeof mxcfg.net);
    if (web.hasArg("grp")) strlcpy(mxcfg.grp, web.arg("grp").c_str(), sizeof mxcfg.grp);
    if (web.hasArg("dur")) mxcfg.dur = constrain(web.arg("dur").toInt(), 0, 36000);
    if (web.hasArg("spd")) mxcfg.spd = constrain(web.arg("spd").toInt(), 25, 400);
    if (web.hasArg("dens")) mxcfg.dens = constrain(web.arg("dens").toInt(), 1, 100);
    if (web.hasArg("col")) { String c = web.arg("col"); if (c.length() == 7 && c[0] == '#') mxcfg.col = strtoul(c.c_str() + 1, nullptr, 16) & 0xFFFFFF; }
    if (web.hasArg("txt")) {   // nur druckbare ASCII-Zeichen, die kann jedes Geraet darstellen
      String t = web.arg("txt"); size_t o = 0;
      for (size_t i = 0; i < t.length() && o < sizeof mxcfg.txt - 1; i++) if (t[i] >= 32 && t[i] < 127) mxcfg.txt[o++] = t[i];
      mxcfg.txt[o] = 0;
    }
    if (web.hasArg("saver")) mxcfg.saver = constrain(web.arg("saver").toInt(), 0, 2);
    if (web.hasArg("saverIdx")) mxcfg.saverIdx = constrain(web.arg("saverIdx").toInt(), 0, (int)sizeof MX_SAVER_MIN - 1);
    if (web.hasArg("beat")) mxcfg.beat = web.arg("beat") == "1";
    if (web.hasArg("scale")) mxcfg.scale = constrain(web.arg("scale").toInt(), 1, 3);
    mxSave();
    mxSaverAct = 0xFFFFFFFF;
    mxHelloAt = millis();   // geaenderte Gruppe gleich melden
    web.send(200, "text/plain", "gespeichert");
  } else web.send(400, "text/plain", "unbekannte Aktion");
}

// Teil der Zustandsabfrage: damit spiegelt die Live-Ansicht im Browser den Regen
void jsonRain(Json& j) {
  if (!mxShown()) return;
  uint32_t now = millis();
  j.add("\"rain\":{\"t\":%ld,\"seed\":%lu,\"spd\":%u,\"dens\":%u,\"dur\":%lu,\"col\":\"#%06lX\",\"sc\":%u,\"g\":%.2f,",
        (long)(int32_t)(now - mxs.t0ms), (unsigned long)mxs.p.seed, mxs.p.spd, mxs.p.dens, (unsigned long)mxs.p.durMs,
        (unsigned long)mxs.colRgb, mxcfg.scale, mxGain(now));
  j.str("txt", mxs.txt, false);
  j.add("},");
}

void mxSetupWeb() {
  web.on("/api/rain", HTTP_GET, []() { markWeb(); sendRain(); });
  web.on("/api/rain", HTTP_POST, []() { markWeb(); handleRainPost(); });
}
