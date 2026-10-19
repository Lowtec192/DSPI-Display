// DSPiLink.h - UART-Client fuer die externe Steuerschnittstelle der DSPi-Firmware
// Protokoll: Documentation/Features/control_interfaces_spec.md (wire-protocol v1)
//
// Frame Host -> DSPi:  A5 type bReq wVal(LE16) wIdx(LE16) wLen(LE16) [payload] crc(LE16)
// Frame DSPi -> Host:  A5 type status len(LE16) [payload] crc(LE16)
// CRC16-CCITT-FALSE (poly 0x1021, init 0xFFFF), ueber alles NACH dem Sync-Byte.
#pragma once
#include <stdint.h>
#include <string.h>

namespace dspi {

// --- Kommandos (Documentation/commands.md) ---------------------------------
constexpr uint8_t REQ_GET_PLATFORM      = 0x7F;  // 4 Byte: platform, fw major, fw minor BCD, n_out
constexpr uint8_t REQ_PRESET_LOAD       = 0x91;  // write-as-read, wValue = slot
constexpr uint8_t REQ_PRESET_GET_NAME   = 0x93;  // wValue = slot, 32 Byte
constexpr uint8_t REQ_PRESET_GET_DIR    = 0x95;  // 7 Byte, [0..1] = Belegungs-Bitmaske
constexpr uint8_t REQ_PRESET_GET_ACTIVE = 0x9A;  // 1 Byte
constexpr uint8_t REQ_SET_MASTER_VOLUME = 0xD2;  // f32 dB, -127..0, -128 = Mute
constexpr uint8_t REQ_GET_MASTER_VOLUME = 0xD3;
constexpr uint8_t REQ_SET_USER_VOLUME   = 0xDA;  // f32 dB, -60..0 (= OS-Lautstaerkeregler)
constexpr uint8_t REQ_GET_USER_VOLUME   = 0xDB;
constexpr uint8_t REQ_SET_USER_MUTE     = 0xDC;  // 1 Byte 0/1
constexpr uint8_t REQ_GET_USER_MUTE     = 0xDD;
constexpr uint8_t REQ_SET_PREAMP        = 0x44;  // f32 dB, alle Eingaenge
constexpr uint8_t REQ_GET_PREAMP        = 0x45;
constexpr uint8_t REQ_SET_BYPASS        = 0x46;  // 1 Byte, Master-EQ-Bypass
constexpr uint8_t REQ_GET_BYPASS        = 0x47;
constexpr uint8_t REQ_GET_STATUS        = 0x50;  // wValue: 9 = Pegel kombiniert, 11 = USB-Alt, 15 = Samplerate
constexpr uint8_t REQ_SET_LOUDNESS      = 0x58;
constexpr uint8_t REQ_GET_LOUDNESS      = 0x59;
constexpr uint8_t REQ_SET_LOUDNESS_INT  = 0x5C;  // f32 %, 0..200
constexpr uint8_t REQ_GET_LOUDNESS_INT  = 0x5D;
constexpr uint8_t REQ_SET_CROSSFEED     = 0x5E;
constexpr uint8_t REQ_GET_CROSSFEED     = 0x5F;
constexpr uint8_t REQ_GET_OUTPUT_ENABLE = 0x73;  // wValue = Ausgang
constexpr uint8_t REQ_SET_OUTPUT_MUTE   = 0x76;  // wValue = Ausgang, 1 Byte
constexpr uint8_t REQ_GET_OUTPUT_MUTE   = 0x77;
constexpr uint8_t REQ_SET_LEVELLER      = 0xB4;
constexpr uint8_t REQ_GET_LEVELLER      = 0xB5;
constexpr uint8_t REQ_SET_INPUT_SOURCE  = 0xE0;  // 1 Byte: 0=USB, 1=S/PDIF, 2=I2S
constexpr uint8_t REQ_GET_INPUT_SOURCE  = 0xE1;
constexpr uint8_t REQ_GET_SPDIF_RX      = 0xE2;  // 16 Byte, [0] = Zustand (2 = Locked)
constexpr uint8_t REQ_SET_OUTPUT_GAIN   = 0x74;  // wValue = Ausgang, f32 dB
constexpr uint8_t REQ_GET_OUTPUT_GAIN   = 0x75;
constexpr uint8_t REQ_SET_OUTPUT_DELAY  = 0x78;  // wValue = Ausgang, f32 ms
constexpr uint8_t REQ_GET_OUTPUT_DELAY  = 0x79;
constexpr uint8_t REQ_PRESET_SAVE       = 0x90;  // write-as-read, wValue = Slot
constexpr uint8_t REQ_SIGGEN_SET_CONFIG = 0xA4;  // 36 Byte SiggenConfig
constexpr uint8_t REQ_SIGGEN_CONTROL    = 0xA6;  // write-as-read, wValue: 0 = Stop, 1 = Start
constexpr uint8_t REQ_SIGGEN_GET_STATUS = 0xA7;  // 16 Byte, [1] = Zustand (0 = idle)
constexpr uint8_t REQ_SET_EQ_PARAM      = 0x42;  // 16 Byte: ch, band, type, bypass, f32 freq, f32 Q, f32 gain
constexpr uint8_t REQ_GET_EQ_PARAM      = 0x43;  // wValue = (ch<<8)|(band<<3)|param, 4 Byte Antwort
constexpr uint8_t REQ_GET_BUFFER_STATS  = 0xB0;  // 44 Byte, [7] = Fuellstand Ausgang 1 in %

constexpr uint8_t TYPE_SET = 0x01, TYPE_GET = 0x02, TYPE_NOTIFY = 0x40,
                  TYPE_SET_RESP = 0x81, TYPE_GET_RESP = 0x82;

enum Status : int {
  ST_OK = 0x00, ST_BUSY = 0x01, ST_ERROR = 0x02, ST_BLOCKED = 0x03,
  ST_BULK_LOCKED = 0x04, ST_CRC_ERROR = 0x05, ST_OVERSIZE = 0x06, ST_FRAME_ERROR = 0x07,
  // lokale Fehler
  ST_TIMEOUT = -1, ST_BAD_CRC_RX = -2, ST_TOO_LONG = -3,
};

inline uint16_t crc16_update(uint16_t crc, uint8_t b) {
  crc ^= (uint16_t)b << 8;
  for (int i = 0; i < 8; i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
  return crc;
}

// Baut einen Request-Frame in buf, gibt die Laenge zurueck.
inline size_t buildFrame(uint8_t* buf, uint8_t type, uint8_t bReq, uint16_t wVal,
                         uint16_t wIdx, uint16_t wLen, const uint8_t* payload, uint16_t plen) {
  size_t n = 0;
  buf[n++] = 0xA5;
  buf[n++] = type;
  buf[n++] = bReq;
  buf[n++] = wVal & 0xFF; buf[n++] = wVal >> 8;
  buf[n++] = wIdx & 0xFF; buf[n++] = wIdx >> 8;
  buf[n++] = wLen & 0xFF; buf[n++] = wLen >> 8;
  for (uint16_t i = 0; i < plen; i++) buf[n++] = payload[i];
  uint16_t crc = 0xFFFF;
  for (size_t i = 1; i < n; i++) crc = crc16_update(crc, buf[i]);
  buf[n++] = crc & 0xFF; buf[n++] = crc >> 8;
  return n;
}

#ifdef ARDUINO
#include <Arduino.h>

class Link {
 public:
  explicit Link(Stream& s) : io(s) {}

  // GET (auch fuer "write-as-read"-Kommandos wie PRESET_LOAD).
  // Gibt Status zurueck; bei ST_OK steht die Antwort in out, Laenge in *outLen.
  int get(uint8_t bReq, uint16_t wVal, uint8_t* out, uint16_t cap, uint16_t* outLen = nullptr) {
    return transact(TYPE_GET, bReq, wVal, cap, nullptr, 0, out, cap, outLen);
  }

  int set(uint8_t bReq, uint16_t wVal, const uint8_t* payload, uint16_t plen) {
    return transact(TYPE_SET, bReq, wVal, plen, payload, plen, nullptr, 0, nullptr);
  }

  int setFloat(uint8_t bReq, float v) {
    uint8_t p[4]; memcpy(p, &v, 4);  // ESP32 ist little-endian, wie das Protokoll
    return set(bReq, 0, p, 4);
  }
  int getFloat(uint8_t bReq, float* v) { return getFloat(bReq, 0, v); }
  int getFloat(uint8_t bReq, uint16_t wVal, float* v) {
    uint8_t p[4]; uint16_t n = 0;
    int st = get(bReq, wVal, p, 4, &n);
    if (st == ST_OK && n == 4) memcpy(v, p, 4); else if (st == ST_OK) st = ST_FRAME_ERROR;
    return st;
  }
  int getU8(uint8_t bReq, uint16_t wVal, uint8_t* v) {
    uint16_t n = 0;
    int st = get(bReq, wVal, v, 1, &n);
    if (st == ST_OK && n != 1) st = ST_FRAME_ERROR;
    return st;
  }

  uint32_t timeoutMs = 300;  // Spec: "einige hundert ms" wegen Flash-Blackout
  uint8_t retries = 3;

 private:
  Stream& io;

  int transact(uint8_t type, uint8_t bReq, uint16_t wVal, uint16_t wLen,
               const uint8_t* payload, uint16_t plen,
               uint8_t* out, uint16_t cap, uint16_t* outLen) {
    uint8_t frame[9 + 64 + 2];
    if (plen > 64) return ST_OVERSIZE;
    size_t n = buildFrame(frame, type, bReq, wVal, 0, wLen, payload, plen);
    int st = ST_TIMEOUT;
    for (uint8_t attempt = 0; attempt <= retries; attempt++) {
      while (io.available()) io.read();  // Reste/Notifications verwerfen
      io.write(frame, n);
      io.flush();
      st = readResponse(type | 0x80, out, cap, outLen);
      if (st == ST_OK || st == ST_ERROR || st == ST_BLOCKED || st == ST_OVERSIZE) break;
      delay(attempt == 0 ? 20 : 150);  // BUSY / Timeout / CRC: kurz warten, nochmal
    }
    return st;
  }

  bool readByte(uint8_t& b, uint32_t deadline) {
    while ((int32_t)(deadline - millis()) > 0) {
      int c = io.read();
      if (c >= 0) { b = (uint8_t)c; return true; }
      yield();
    }
    return false;
  }

  int readResponse(uint8_t wantType, uint8_t* out, uint16_t cap, uint16_t* outLen) {
    uint32_t deadline = millis() + timeoutMs;
    for (;;) {
      uint8_t b;
      do { if (!readByte(b, deadline)) return ST_TIMEOUT; } while (b != 0xA5);
      uint8_t hdr[4];  // type, status, lenL, lenH
      for (int i = 0; i < 4; i++) if (!readByte(hdr[i], deadline)) return ST_TIMEOUT;
      uint16_t len = hdr[2] | (hdr[3] << 8);
      uint16_t crc = 0xFFFF;
      for (int i = 0; i < 4; i++) crc = crc16_update(crc, hdr[i]);
      bool mine = (hdr[0] == wantType);
      if (!mine && hdr[0] != TYPE_NOTIFY) continue;  // Rauschen -> neu synchronisieren
      if (len > 4096) continue;
      for (uint16_t i = 0; i < len; i++) {
        if (!readByte(b, deadline)) return ST_TIMEOUT;
        crc = crc16_update(crc, b);
        if (mine && out && i < cap) out[i] = b;
      }
      uint8_t c0, c1;
      if (!readByte(c0, deadline) || !readByte(c1, deadline)) return ST_TIMEOUT;
      if (!mine) continue;  // Notification-Frame ueberspringen
      if ((uint16_t)(c0 | (c1 << 8)) != crc) return ST_BAD_CRC_RX;
      if (outLen) *outLen = len > cap ? cap : len;
      if (len > cap && hdr[1] == ST_OK) return ST_TOO_LONG;
      return hdr[1];
    }
  }
};
#endif  // ARDUINO

}  // namespace dspi
