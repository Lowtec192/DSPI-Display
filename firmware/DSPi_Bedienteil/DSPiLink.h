// DSPiLink.h - UART-Client fuer die Steuerschnittstelle der DSPi-Firmware (ab 1.1.7)
//
// Ab Firmware 1.1.7 hat jeder Befehl eine zweiteilige Adresse: die Seite (Page) im
// High-Byte von wIndex und die Befehlsnummer in bRequest. Hier wird ein Befehl als
// 16-Bit-ID (page << 8) | cmd gefuehrt. Quelle: DSPi-Repo,
// Documentation/Features/vendor_protocol_client_update.md und
// vendor_protocol_migration_guide.md (Abschnitt 13.1 "ESP32 front panel").
//
// Frame Host -> DSPi:  A5 type bReq wVal(LE16) wIdx(LE16) wLen(LE16) [payload] crc(LE16)
//                      wIdx = page << 8 (Low-Byte 0)
// Frame DSPi -> Host:  A5 type status len(LE16) [payload] crc(LE16)
// CRC16-CCITT-FALSE (poly 0x1021, init 0xFFFF), ueber alles NACH dem Sync-Byte.
//
// WICHTIG: Vor jedem anderen Befehl muss probe() erfolgreich gewesen sein. Firmware 1.1.6
// ignoriert die Page und wuerde sonst fremde alte Befehle ausfuehren (u. a. Werksreset).
// Der Link sperrt deshalb alle Anfragen, solange der Probe nicht "DSPi" geliefert hat.
#pragma once
#include <stdint.h>
#include <string.h>

namespace dspi {

typedef uint16_t Cmd;   // (page << 8) | cmd  -- NIE auf uint8_t verkuerzen, sonst fehlt die Page

// --- Befehle (Documentation/protocol/dspi_commands.json) --------------------
// SYS
constexpr Cmd SYS_PROTOCOL_INFO   = 0x0110;  // G 16: "DSPi", major, minor, pages, flags, maxSet, maxGet
constexpr Cmd SYS_PLATFORM        = 0x0120;  // G 7: platform, major, (minor<<4)|patch, n_out, minor, patch, beta
constexpr Cmd SYS_SYSTEM_STATUS   = 0x0140;  // G 16: u32 clk_sys, u32 rate, u16 core mV, i16 temp c°C, u8 cpu0, u8 cpu1
constexpr Cmd SYS_USB_AUDIO_STATUS= 0x0141;  // G 16: ... [12] = USB-Alt-Setting
constexpr Cmd SYS_BUFFER_STATS    = 0x0142;  // G 44
// STORE (Presets)
constexpr Cmd STORE_PRESET_SAVE   = 0x0210;  // S0, wValue = Slot
constexpr Cmd STORE_PRESET_LOAD   = 0x0211;  // S0, wValue = Slot
constexpr Cmd STORE_PRESET_NAME   = 0x0213;  // G 32, wValue = Slot
constexpr Cmd STORE_PRESET_ACTIVE = 0x0214;  // G 1
constexpr Cmd STORE_DIRECTORY     = 0x0215;  // G 7, [0..1] = Belegungs-Bitmaske
// INPUT
constexpr Cmd INPUT_SOURCE        = 0x0310;  // GS 1: 0=USB, 1=S/PDIF, 2=I2S ...
constexpr Cmd INPUT_STATUS        = 0x0311;  // G 12: [0] aktive Quelle, [1] aktive Eingangskanaele
constexpr Cmd INPUT_SPDIF_RX_STATUS = 0x0320;// G 16, [0] = Zustand (2 = Locked)
// ROUTE
constexpr Cmd ROUTE_MATRIX_ROUTE  = 0x0510;  // GS 8, wValue = (Eingang << 8) | Ausgang
constexpr Cmd ROUTE_OUTPUT_ENABLE = 0x0520;  // G 1, wValue = Ausgang
constexpr Cmd ROUTE_OUTPUT_GAIN   = 0x0521;  // GS f32 dB, wValue = Ausgang
constexpr Cmd ROUTE_OUTPUT_MUTE   = 0x0522;  // GS 1, wValue = Ausgang
constexpr Cmd ROUTE_OUTPUT_DELAY  = 0x0523;  // GS f32 ms, wValue = Ausgang
constexpr Cmd ROUTE_PREAMP        = 0x0540;  // GS f32 dB, wValue = Eingangskanal (je Kanal!)
constexpr Cmd ROUTE_MASTER_VOLUME = 0x0550;  // GS f32 dB, -127..0
constexpr Cmd ROUTE_USER_VOLUME   = 0x0560;  // GS f32 dB, -60..0 (= OS-Lautstaerkeregler)
constexpr Cmd ROUTE_USER_MUTE     = 0x0561;  // GS 1
// FILTER
constexpr Cmd FILTER_BAND         = 0x0610;  // GS 16, wValue = (ch << 8) | band
constexpr Cmd FILTER_EQ_BYPASS    = 0x0612;  // GS 1, Master-EQ-Bypass
// DYN
constexpr Cmd DYN_LEVELLER_ENABLE = 0x0720;  // GS 1
constexpr Cmd DYN_LOUDNESS_ENABLE = 0x0730;  // GS 1
constexpr Cmd DYN_LOUDNESS_INTENSITY = 0x0732; // GS f32 %
// FX
constexpr Cmd FX_CROSSFEED_ENABLE = 0x0810;  // GS 1
// MEAS
constexpr Cmd MEAS_LEVELS         = 0x0910;  // G var (wie frueher GET_STATUS 9)
constexpr Cmd MEAS_SIGGEN_CONFIG  = 0x0940;  // GS 36
constexpr Cmd MEAS_SIGGEN_STATUS  = 0x0941;  // G 16, [1] = Zustand (0 = idle)
constexpr Cmd MEAS_SIGGEN_START   = 0x0948;  // S0
constexpr Cmd MEAS_SIGGEN_STOP    = 0x0949;  // S0
constexpr Cmd MEAS_CLIP_FLAGS     = 0x0911;  // G 4, latched, bit k = Kanal k
constexpr Cmd MEAS_CLIP_CLEAR     = 0x0912;  // S0
constexpr Cmd MEAS_RTA_CONFIG     = 0x0920;  // GS 12
constexpr Cmd MEAS_RTA_CAPS       = 0x0921;  // G 16
constexpr Cmd MEAS_RTA_BAND_CENTRES = 0x0922;// G var, wValue = Abschnitt (32 Baender)
constexpr Cmd MEAS_RTA_BANDS      = 0x0923;  // G 82, wValue = Kanal am Abgriff
constexpr Cmd MEAS_RTA_STATUS     = 0x0925;  // G 24
// Namen
constexpr Cmd SYS_DEVICE_NAME     = 0x0124;  // GS 32
constexpr Cmd INPUT_SOURCE_NAME   = 0x0312;  // GS 32, wValue = Quelle
constexpr Cmd ROUTE_CHANNEL_NAME  = 0x0531;  // GS 32, wValue = Kanal
// LG Sound Sync
constexpr Cmd INPUT_LG_ENABLE     = 0x0350;  // GS 1
constexpr Cmd INPUT_LG_STATUS     = 0x0351;  // G 16
// Limiter (f32, wValue = Ausgang, 0xFF = alle beim SET)
constexpr Cmd DYN_LIMITER_ENABLE  = 0x0710;
constexpr Cmd DYN_LIMITER_THRESHOLD = 0x0711;
constexpr Cmd DYN_LIMITER_RELEASE = 0x0712;
constexpr Cmd DYN_LIMITER_LINK    = 0x0713;
constexpr Cmd DYN_LIMITER_METERS  = 0x0718;  // G var, u16 je Ausgang in 0,01 dB
// Effekte
constexpr Cmd FX_CROSSFEED_PRESET = 0x0811;  // GS 1
constexpr Cmd FX_SUBHARM_ENABLE   = 0x0820;  // u8
constexpr Cmd FX_SUBHARM_LOW      = 0x0821;  // f32 dB
constexpr Cmd FX_SUBHARM_HIGH     = 0x0822;
constexpr Cmd FX_SUBHARM_TOP      = 0x0823;
constexpr Cmd FX_SUBHARM_BOOST    = 0x0824;
constexpr Cmd FX_PSYBASS_ENABLE   = 0x0840;  // u8
constexpr Cmd FX_PSYBASS_CUTOFF   = 0x0841;  // f32 Hz
constexpr Cmd FX_PSYBASS_HARMONICS= 0x0842;  // f32 dB
constexpr Cmd FX_PSYBASS_DRIVE    = 0x0843;
constexpr Cmd FX_PSYBASS_CHARACTER= 0x0844;  // f32 %
constexpr Cmd FX_PSYBASS_ORIGINAL = 0x0845;
constexpr Cmd FX_TUBE_ENABLE      = 0x0860;  // f32 (!)
constexpr Cmd FX_TUBE_TYPE        = 0x0862;  // f32
constexpr Cmd FX_TUBE_DRIVE       = 0x0863;
constexpr Cmd FX_TUBE_MIX         = 0x086C;
constexpr Cmd FX_UPMIX_STATUS     = 0x0881;  // G 32
constexpr Cmd FX_UPMIX_ENABLE     = 0x0890;  // f32, wValue = Profil
constexpr Cmd FX_UPMIX_CENTER_MODE= 0x0891;
constexpr Cmd FX_UPMIX_SURROUND_MODE = 0x0892;
constexpr Cmd FX_UPMIX_STRENGTH   = 0x0893;
constexpr Cmd FX_SPATIAL_ENABLE   = 0x08B1;  // u8
constexpr Cmd FX_SPATIAL_MODE     = 0x08B2;  // u8
constexpr Cmd FX_SPATIAL_WIDTH    = 0x08B4;  // f32 %
constexpr Cmd FX_SPATIAL_BASS_WIDTH = 0x08B5;
// Control Surfaces (IR-Fernbedienung)
constexpr Cmd CS_STATUS           = 0x0A12;  // G 41
constexpr Cmd CS_SAVE             = 0x0A18;  // S0
constexpr Cmd CS_BINDING          = 0x0A20;  // GS 24, wValue = Slot
constexpr Cmd CS_IR_CMD           = 0x0A30;  // GS 16, wValue = Unterplatz
constexpr Cmd CS_IR_LEARN_STATUS  = 0x0A31;  // G 8
constexpr Cmd CS_IR_LEARN_ARM     = 0x0A32;  // S0
constexpr Cmd CS_IR_LEARN_CANCEL  = 0x0A33;  // S0
// Steuerschnittstellen
constexpr Cmd XPORT_UART_CONFIG   = 0x0B10;  // G 8, [3] = Benachrichtigungen an

// Alte Namen, damit der Sketch lesbar bleibt (GET und SET sind jetzt derselbe Befehl)
constexpr Cmd REQ_SET_MASTER_VOLUME = ROUTE_MASTER_VOLUME, REQ_GET_MASTER_VOLUME = ROUTE_MASTER_VOLUME;
constexpr Cmd REQ_SET_USER_VOLUME   = ROUTE_USER_VOLUME,   REQ_GET_USER_VOLUME   = ROUTE_USER_VOLUME;
constexpr Cmd REQ_SET_USER_MUTE     = ROUTE_USER_MUTE,     REQ_GET_USER_MUTE     = ROUTE_USER_MUTE;
constexpr Cmd REQ_SET_BYPASS        = FILTER_EQ_BYPASS,    REQ_GET_BYPASS        = FILTER_EQ_BYPASS;
constexpr Cmd REQ_SET_LOUDNESS      = DYN_LOUDNESS_ENABLE, REQ_GET_LOUDNESS      = DYN_LOUDNESS_ENABLE;
constexpr Cmd REQ_SET_LOUDNESS_INT  = DYN_LOUDNESS_INTENSITY, REQ_GET_LOUDNESS_INT = DYN_LOUDNESS_INTENSITY;
constexpr Cmd REQ_SET_CROSSFEED     = FX_CROSSFEED_ENABLE, REQ_GET_CROSSFEED     = FX_CROSSFEED_ENABLE;
constexpr Cmd REQ_SET_LEVELLER      = DYN_LEVELLER_ENABLE, REQ_GET_LEVELLER      = DYN_LEVELLER_ENABLE;
constexpr Cmd REQ_SET_INPUT_SOURCE  = INPUT_SOURCE,        REQ_GET_INPUT_SOURCE  = INPUT_SOURCE;
constexpr Cmd REQ_GET_SPDIF_RX      = INPUT_SPDIF_RX_STATUS;
constexpr Cmd REQ_GET_OUTPUT_ENABLE = ROUTE_OUTPUT_ENABLE;
constexpr Cmd REQ_SET_OUTPUT_MUTE   = ROUTE_OUTPUT_MUTE,   REQ_GET_OUTPUT_MUTE   = ROUTE_OUTPUT_MUTE;
constexpr Cmd REQ_SET_OUTPUT_GAIN   = ROUTE_OUTPUT_GAIN,   REQ_GET_OUTPUT_GAIN   = ROUTE_OUTPUT_GAIN;
constexpr Cmd REQ_SET_OUTPUT_DELAY  = ROUTE_OUTPUT_DELAY,  REQ_GET_OUTPUT_DELAY  = ROUTE_OUTPUT_DELAY;
constexpr Cmd REQ_SET_PREAMP        = ROUTE_PREAMP,        REQ_GET_PREAMP        = ROUTE_PREAMP;
constexpr Cmd REQ_PRESET_GET_NAME   = STORE_PRESET_NAME;
constexpr Cmd REQ_PRESET_GET_DIR    = STORE_DIRECTORY;
constexpr Cmd REQ_PRESET_GET_ACTIVE = STORE_PRESET_ACTIVE;
constexpr Cmd REQ_SIGGEN_SET_CONFIG = MEAS_SIGGEN_CONFIG;
constexpr Cmd REQ_SIGGEN_GET_STATUS = MEAS_SIGGEN_STATUS;
constexpr Cmd REQ_GET_BUFFER_STATS  = SYS_BUFFER_STATS;

constexpr uint16_t MAX_REPLY = 256;   // groesste GET-Antwort ab 1.1.7 (UART)
constexpr uint8_t TYPE_SET = 0x01, TYPE_GET = 0x02, TYPE_NOTIFY = 0x40,
                  TYPE_SET_RESP = 0x81, TYPE_GET_RESP = 0x82;

enum Status : int {
  // Transport (0x01..0x07)
  ST_OK = 0x00, ST_BUSY = 0x01, ST_ERROR = 0x02, ST_BLOCKED = 0x03,
  ST_BULK_LOCKED = 0x04, ST_CRC_ERROR = 0x05, ST_OVERSIZE = 0x06, ST_FRAME_ERROR = 0x07,
  // Ergebnis des Befehls (ab 0x10) - das Geraet lebt, hat aber abgelehnt
  VC_ERR_UNKNOWN = 0x10, VC_ERR_DIRECTION = 0x11, VC_ERR_LENGTH = 0x12, VC_ERR_ADDRESS = 0x13,
  VC_ERR_VALUE = 0x14, VC_ERR_UNSUPPORTED = 0x15, VC_ERR_BLOCKED = 0x16, VC_ERR_BUSY = 0x17,
  VC_ERR_STATE = 0x18, VC_ERR_PIN_INVALID = 0x19, VC_ERR_PIN_IN_USE = 0x1A,
  // lokale Fehler
  ST_TIMEOUT = -1, ST_BAD_CRC_RX = -2, ST_TOO_LONG = -3, ST_NOT_PROBED = -4,
};

// Protokollzustand nach dem Probe
enum Proto : uint8_t { PROTO_UNKNOWN, PROTO_PAGED, PROTO_LEGACY, PROTO_INCOMPATIBLE };

inline uint16_t crc16_update(uint16_t crc, uint8_t b) {
  crc ^= (uint16_t)b << 8;
  for (int i = 0; i < 8; i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
  return crc;
}

// Baut einen Request-Frame in buf, gibt die Laenge zurueck.
inline size_t buildFrame(uint8_t* buf, uint8_t type, Cmd cmd, uint16_t wVal,
                         uint16_t wLen, const uint8_t* payload, uint16_t plen) {
  size_t n = 0;
  buf[n++] = 0xA5;
  buf[n++] = type;
  buf[n++] = cmd & 0xFF;                   // bRequest = Befehlsnummer
  buf[n++] = wVal & 0xFF; buf[n++] = wVal >> 8;
  buf[n++] = 0x00;        buf[n++] = cmd >> 8;   // wIndex: Low 0, High = Page
  buf[n++] = wLen & 0xFF; buf[n++] = wLen >> 8;
  for (uint16_t i = 0; i < plen; i++) buf[n++] = payload[i];
  uint16_t crc = 0xFFFF;
  for (size_t i = 1; i < n; i++) crc = crc16_update(crc, buf[i]);
  buf[n++] = crc & 0xFF; buf[n++] = crc >> 8;
  return n;
}

inline bool retryable(int st) {
  return st == ST_TIMEOUT || st == ST_BAD_CRC_RX || st == ST_BUSY || st == ST_BULK_LOCKED ||
         st == ST_CRC_ERROR || st == VC_ERR_BUSY;
}

#ifdef ARDUINO
#include <Arduino.h>

class Link {
 public:
  explicit Link(Stream& s) : io(s) {}

  Proto proto = PROTO_UNKNOWN;
  uint8_t protoMajor = 0, protoMinor = 0;

  // Muss vor allem anderen laufen. Liefert true, wenn eine DSPi mit Protokoll 1.x antwortet.
  // Bei alter Firmware (1.1.6) steht proto danach auf PROTO_LEGACY.
  bool probe() {
    uint8_t r[16]; uint16_t n = 0;
    int st = transact(TYPE_GET, SYS_PROTOCOL_INFO, 0, 16, nullptr, 0, r, 16, &n, true);
    if (st == ST_OK && n == 16 && !memcmp(r, "DSPi", 4)) {
      protoMajor = r[4]; protoMinor = r[5];
      proto = (protoMajor == 1) ? PROTO_PAGED : PROTO_INCOMPATIBLE;
    } else if (st == ST_ERROR) {
      proto = PROTO_LEGACY;          // 1.1.6 oder aelter kennt den Befehl nicht
    } else {
      proto = PROTO_UNKNOWN;         // Timeout/CRC: Verbindung (noch) nicht bereit
    }
    return proto == PROTO_PAGED;
  }

  // GET: Antwort in out (max. cap Byte, cap <= 64), Laenge in *outLen.
  int get(Cmd cmd, uint16_t wVal, uint8_t* out, uint16_t cap, uint16_t* outLen = nullptr) {
    return transact(TYPE_GET, cmd, wVal, cap, nullptr, 0, out, cap, outLen, false);
  }
  // SET mit Nutzdaten; Aktionen (Preset laden/speichern, Siggen Start/Stop) mit plen = 0.
  int set(Cmd cmd, uint16_t wVal, const uint8_t* payload, uint16_t plen) {
    return transact(TYPE_SET, cmd, wVal, plen, payload, plen, nullptr, 0, nullptr, false);
  }
  int action(Cmd cmd, uint16_t wVal = 0) { return set(cmd, wVal, nullptr, 0); }

  int setFloat(Cmd cmd, float v) { return setFloat(cmd, 0, v); }
  int setFloat(Cmd cmd, uint16_t wVal, float v) {
    uint8_t p[4]; memcpy(p, &v, 4);  // ESP32 ist little-endian, wie das Protokoll
    return set(cmd, wVal, p, 4);
  }
  int getFloat(Cmd cmd, float* v) { return getFloat(cmd, 0, v); }
  int getFloat(Cmd cmd, uint16_t wVal, float* v) {
    uint8_t p[4]; uint16_t n = 0;
    int st = get(cmd, wVal, p, 4, &n);
    if (st == ST_OK && n == 4) memcpy(v, p, 4); else if (st == ST_OK) st = ST_FRAME_ERROR;
    return st;
  }
  int getU8(Cmd cmd, uint16_t wVal, uint8_t* v) {
    uint16_t n = 0;
    int st = get(cmd, wVal, v, 1, &n);
    if (st == ST_OK && n != 1) st = ST_FRAME_ERROR;
    return st;
  }

  uint32_t timeoutMs = 300;  // Flash-Schreibzugriffe der DSPi koennen kurz blockieren
  uint8_t retries = 3;
  int lastStatus = ST_OK;
  Cmd lastCmd = 0;

  // ---- Benachrichtigungen (Typ 0x40, wenn in der DSPi fuer UART eingeschaltet) ----
  // Werden beim Lesen von Antworten und mit pump() eingesammelt und hier zwischengespeichert;
  // ausgewertet werden sie ausserhalb (popNotify), damit dabei neue Anfragen erlaubt sind.
  struct Notify { uint8_t len; uint8_t d[64]; };
  static constexpr int NQ = 8;
  uint32_t notifyCount = 0, notifyDropped = 0;
  bool popNotify(Notify& n) {
    if (nqHead == nqTail) return false;
    n = nq[nqTail]; nqTail = (nqTail + 1) % NQ; return true;
  }
  // Liest wartende Bytes ohne zu blockieren (fuer Benachrichtigungen zwischen den Anfragen)
  void pump() {
    while (io.available()) { int c = io.read(); if (c < 0) break; feed((uint8_t)c); }
  }

 private:
  Stream& io;
  Notify nq[NQ];
  uint8_t nqHead = 0, nqTail = 0;
  // Frame-Empfang als Zustandsautomat: A5 type status lenL lenH payload crcL crcH
  uint8_t rxState = 0, rxType = 0, rxStatus = 0, rxHdr[4];
  uint16_t rxLen = 0, rxPos = 0, rxCrc = 0, rxCrcIn = 0;
  uint8_t rxBuf[MAX_REPLY];
  // fertiger Antwort-Frame fuer readResponse
  bool respReady = false; uint8_t respType = 0, respStatus = 0; uint16_t respLen = 0; bool respBadCrc = false, respTooLong = false;

  void queueNotify(const uint8_t* p, uint16_t len) {
    notifyCount++;
    uint8_t nh = (nqHead + 1) % NQ;
    if (nh == nqTail) { notifyDropped++; return; }
    nq[nqHead].len = len > 64 ? 64 : len;
    memcpy(nq[nqHead].d, p, nq[nqHead].len);
    nqHead = nh;
  }
  void feed(uint8_t b) {
    switch (rxState) {
      case 0: if (b == 0xA5) { rxState = 1; rxPos = 0; } return;
      case 1:  // Kopf: type, status, lenL, lenH
        rxHdr[rxPos++] = b;
        if (rxPos < 4) return;
        rxType = rxHdr[0]; rxStatus = rxHdr[1]; rxLen = rxHdr[2] | (rxHdr[3] << 8);
        if (rxType != TYPE_NOTIFY && rxType != TYPE_SET_RESP && rxType != TYPE_GET_RESP) { rxState = 0; return; }
        if (rxLen > 4096) { rxState = 0; return; }
        rxCrc = 0xFFFF; for (int i = 0; i < 4; i++) rxCrc = crc16_update(rxCrc, rxHdr[i]);
        rxPos = 0; rxState = rxLen ? 2 : 3; return;
      case 2:  // Nutzdaten
        rxCrc = crc16_update(rxCrc, b);
        if (rxPos < MAX_REPLY) rxBuf[rxPos] = b;
        if (++rxPos >= rxLen) { rxPos = 0; rxState = 3; }
        return;
      case 3: rxCrcIn = b; rxState = 4; return;
      case 4: {
        rxCrcIn |= (uint16_t)b << 8; rxState = 0;
        bool ok = rxCrcIn == rxCrc;
        if (rxType == TYPE_NOTIFY) { if (ok && rxLen <= MAX_REPLY) queueNotify(rxBuf, rxLen); return; }
        respReady = true; respType = rxType; respStatus = rxStatus; respBadCrc = !ok;
        respTooLong = rxLen > MAX_REPLY; respLen = respTooLong ? MAX_REPLY : rxLen;
        return;
      }
    }
  }

  int transact(uint8_t type, Cmd cmd, uint16_t wVal, uint16_t wLen,
               const uint8_t* payload, uint16_t plen,
               uint8_t* out, uint16_t cap, uint16_t* outLen, bool isProbe) {
    if (!isProbe && proto != PROTO_PAGED) return ST_NOT_PROBED;
    if ((cmd >> 8) == 0) return VC_ERR_UNKNOWN;   // Page 0 gibt es nicht (verkuerzte ID?)
    uint8_t frame[9 + 64 + 2];
    if (plen > 64 || (type == TYPE_GET && wLen > MAX_REPLY)) return ST_OVERSIZE;
    size_t n = buildFrame(frame, type, cmd, wVal, wLen, payload, plen);
    int st = ST_TIMEOUT;
    for (uint8_t attempt = 0; attempt <= retries; attempt++) {
      pump();                            // wartende Benachrichtigungen einsammeln
      rxState = 0; respReady = false;    // halbe Frames verwerfen
      io.write(frame, n);
      io.flush();
      st = readResponse(type | 0x80, out, cap, outLen);
      if (!retryable(st) || isProbe) break;
      delay(st == ST_TIMEOUT ? 150 : 30);   // Busy/Timeout: kurz warten, nochmal
    }
    lastStatus = st; lastCmd = cmd;
    if (st != ST_OK) {
      Serial.printf("DSPi: Befehl 0x%04X wValue %u -> Status %d\n", cmd, wVal, st);
      if (st == ST_TIMEOUT && !isProbe) proto = PROTO_UNKNOWN;  // evtl. neu geflasht -> neu proben
    }
    return st;
  }

  int readResponse(uint8_t wantType, uint8_t* out, uint16_t cap, uint16_t* outLen) {
    uint32_t deadline = millis() + timeoutMs;
    if (outLen) *outLen = 0;
    for (;;) {
      while (io.available()) {
        int c = io.read(); if (c < 0) break;
        feed((uint8_t)c);
        if (!respReady) continue;
        respReady = false;
        if (respType != wantType) continue;          // fremde Antwort -> weiter warten
        if (respBadCrc) return ST_BAD_CRC_RX;
        uint16_t n = respLen > cap ? cap : respLen;
        if (out && n) memcpy(out, rxBuf, n);
        if (outLen) *outLen = n;
        if ((respLen > cap || respTooLong) && respStatus == ST_OK) return ST_TOO_LONG;
        return respStatus;
      }
      if ((int32_t)(deadline - millis()) <= 0) return ST_TIMEOUT;
      yield();
    }
  }
};
#endif  // ARDUINO

}  // namespace dspi
