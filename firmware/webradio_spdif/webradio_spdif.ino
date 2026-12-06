/*
  Webradio -> S/PDIF -> DSPi
  Board:  LilyGO T-Display S3 (ESP32-S3)
  Libs:   arduino-audio-tools + arduino-libhelix (pschatzmann, als ZIP von GitHub installieren)

  Verdrahtung (im Gehäuse, 3,3-V-Pegel direkt):
    T-Display S3 GPIO21  ->  DSPi (RP2350-Zero) GP13  (S/PDIF-Eingang, in der Console umgestellt + gespeichert)
    T-Display S3 GND     ->  DSPi GND

  DSPi Console: Eingang auf S/PDIF stellen.
  Lautstärke regelt die DSPi, der ESP gibt immer vollen Pegel aus.
*/

#include "AudioTools.h"
#include "AudioTools/AudioCodecs/CodecMP3Helix.h"
#include "AudioTools/AudioLibs/SPDIFOutput.h"
#include "AudioTools/Communication/AudioHttp.h"   // URLStream

// ---------- anpassen ----------
const char* WIFI_SSID  = "DEIN_WLAN";
const char* WIFI_PASS  = "DEIN_PASSWORT";
const char* STREAM_URL = "http://example.com/stream.mp3";  // Stream-URL deines Senders eintragen (MP3)
const int   SPDIF_PIN  = 21;   // freier Pin an der Stiftleiste (17/18 = UART zur DSPi)
// ------------------------------

URLStream          radio(WIFI_SSID, WIFI_PASS);
SPDIFOutput        spdif;
EncodedAudioStream decoder(&spdif, new MP3DecoderHelix());
StreamCopy         copier(decoder, radio);

uint32_t lastData = 0;

void startStream() {
  Serial.printf("Verbinde mit %s\n", STREAM_URL);
  radio.end();
  if (radio.begin(STREAM_URL, "audio/mp3")) {
    Serial.println("Stream laeuft");
  } else {
    Serial.println("Stream-Start fehlgeschlagen");
  }
  lastData = millis();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  AudioToolsLogger.begin(Serial, AudioToolsLogLevel::Warning);

  auto cfg = spdif.defaultConfig();
  cfg.pin_data        = SPDIF_PIN;
  cfg.sample_rate     = 44100;   // wird vom MP3-Decoder automatisch nachgefuehrt
  cfg.channels        = 2;
  cfg.bits_per_sample = 16;      // SPDIFOutput kann nur 16 Bit
  spdif.begin(cfg);

  decoder.begin();
  startStream();
}

void loop() {
  if (copier.copy() > 0) {
    lastData = millis();
  } else if (millis() - lastData > 5000) {
    // 5 s keine Daten -> Stream neu aufbauen
    Serial.println("Keine Daten, Reconnect ...");
    startStream();
  }
}
