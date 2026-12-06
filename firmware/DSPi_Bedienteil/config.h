// config.h - Grundeinstellungen fuer das DSPi-Bedienteil
// WLAN und MQTT lassen sich bequem ueber die Web-Oberflaeche einrichten; die Werte
// hier sind nur Startwerte, falls im Bedienteil noch nichts gespeichert ist.
#pragma once

// ---------------- Firmware -------------------------------------------------
// Versionsnummer dieses Standes. Hochzaehlen und nach main pushen -> die CI baut ein
// GitHub-Release, das sich im Webinterface unter Einstellungen -> Firmware installieren laesst.
#define FW_VERSION    "0.4.0"
// GitHub-Repo fuer das Online-Update ("" = aus, z. B. fuer einen eigenen Fork ohne Releases)
#define FW_REPO       "Lowtec192/DSPI-Display"

// ---------------- WLAN ----------------------------------------------------
// Optional. Leer lassen und stattdessen den Setup-Hotspot benutzen:
// Findet das Bedienteil kein bekanntes WLAN, oeffnet es den Hotspot AP_SSID.
// Mit dem Handy verbinden, die Einrichtungsseite oeffnet sich von selbst
// (sonst http://192.168.4.1 aufrufen), Netz waehlen, Passwort eingeben, fertig.
#define WIFI_SSID     ""
#define WIFI_PASS     ""

#define AP_SSID       "DSPi-Setup"
#define AP_PASSWORD   ""        // leer = offener Hotspot, sonst mind. 8 Zeichen

// Geraetename: Hostname im Netz, Web-Oberflaeche unter http://dspi-bedienteil.local
// und Name des Netzwerk-Ports fuer OTA-Updates in der Arduino-IDE.
#define DEVICE_NAME   "dspi-bedienteil"

// Passwort fuer OTA-Updates (fragt die Arduino-IDE beim Hochladen ab).
#define OTA_PASSWORD  "dspi"

// ---------------- Uhrzeit -------------------------------------------------
#define TIMEZONE      "CET-1CEST,M3.5.0,M10.5.0/3"   // Mitteleuropa mit Sommerzeit
#define NTP_SERVER    "pool.ntp.org"

// ---------------- MQTT (z. B. ioBroker MQTT-Adapter als Broker) ------------
// Startwerte; lassen sich in der Web-Oberflaeche unter "Netzwerk" aendern.
// Host leer = MQTT aus.
#define MQTT_HOST     ""
#define MQTT_PORT     1883
#define MQTT_USER     ""
#define MQTT_PASS     ""
#define MQTT_BASE     "dspi"   // Topics: dspi/volume, dspi/set/volume, ...

// ---------------- Lautstaerke ----------------------------------------------
// true  = Master-Volume (ROUTE.MASTER_VOLUME, -127..0 dB, unabhaengig vom PC-Regler)
// false = User-Volume (ROUTE.USER_VOLUME, -60..0 dB, gleicher Wert wie der Lautstaerkeregler am PC;
//         sinnvoll, wenn du die Loudness-Kompensation nutzt)
#define USE_MASTER_VOLUME true
