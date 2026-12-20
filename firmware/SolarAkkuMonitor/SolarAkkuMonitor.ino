// =====================================================================
//  SolarAkkuMonitor – Ladestandsmessung für Solar-Akku mit ESP32 + INA226
//
//  Misst Strom und Spannung mit dem INA226, zählt die Ladung (mAh)
//  und schickt alle 60 s ein JSON per MQTT (TLS) an HiveMQ Cloud.
//  Die Android-App "Solar-Akku" liest das von dort.
//
//  Benötigte Bibliothek (Arduino-IDE → Bibliotheken verwalten):
//    - PubSubClient von Nick O'Leary
//  Alles andere ist im ESP32-Boardpaket schon enthalten.
//
//  Einstellungen nur in config.h ändern.
// =====================================================================

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <Preferences.h>
#include <time.h>
#include "config.h"

// ---------------------------------------------------------------------
//  Kleiner INA226-Treiber (nur was wir brauchen)
// ---------------------------------------------------------------------
namespace ina {
  uint8_t adresse = INA226_ADRESSE;   // wird beim Start automatisch gesucht
  const uint8_t REG_CONFIG = 0x00;
  const uint8_t REG_SHUNT  = 0x01;
  const uint8_t REG_BUS    = 0x02;
  const uint8_t REG_MASK   = 0x06;
  const uint8_t REG_MANUF  = 0xFE;

  bool writeReg(uint8_t reg, uint16_t val) {
    Wire.beginTransmission(adresse);
    Wire.write(reg);
    Wire.write(val >> 8);
    Wire.write(val & 0xFF);
    return Wire.endTransmission() == 0;
  }

  bool readReg(uint8_t reg, uint16_t &val) {
    Wire.beginTransmission(adresse);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)adresse, 2) != 2) return false;
    val = ((uint16_t)Wire.read() << 8) | Wire.read();
    return true;
  }

  bool gefunden() {
    uint16_t id;
    return readReg(REG_MANUF, id) && id == 0x5449;  // "TI"
  }

  // Sucht den Sensor: beide Pin-Belegungen (gelb/weiß vertauscht ist also egal)
  // und die üblichen Adressen 0x40, 0x41, 0x44, 0x45.
  bool suchen() {
    const int pins[2][2] = {{PIN_SDA, PIN_SCL}, {PIN_SCL, PIN_SDA}};
    const uint8_t adressen[] = {INA226_ADRESSE, 0x40, 0x41, 0x44, 0x45};
    for (int p = 0; p < 2; p++) {
      Wire.end();
      Wire.begin(pins[p][0], pins[p][1]);
      for (uint8_t a : adressen) {
        adresse = a;
        if (gefunden()) {
          Serial.printf("INA226 gefunden: SDA=GPIO%d, SCL=GPIO%d, Adresse 0x%02X\n", pins[p][0], pins[p][1], a);
          return true;
        }
      }
    }
    return false;
  }

  bool begin() {
    if (!suchen()) return false;
    // Mittelung 128, Wandlungszeit 1,1 ms für Bus und Shunt, Dauerbetrieb.
    // Ergibt alle ca. 282 ms einen lückenlos gemittelten Messwert.
    // Das ist wichtig, weil 4G-Modems den Strom in kurzen Spitzen ziehen.
    uint16_t cfg = 0x4000 | (0b100 << 9) | (0b100 << 6) | (0b100 << 3) | 0b111;
    return writeReg(REG_CONFIG, cfg);
  }

  bool ready() {
    uint16_t m;
    return readReg(REG_MASK, m) && (m & 0x0008);  // CVRF-Bit
  }

  // Strom in mA (vorzeichenbehaftet), Spannung in V
  bool read(float &strom_mA, float &spannung_V) {
    uint16_t s, b;
    if (!readReg(REG_SHUNT, s) || !readReg(REG_BUS, b)) return false;
    float shunt_V = (int16_t)s * 2.5e-6f;
    strom_mA   = shunt_V / SHUNT_OHM * 1000.0f * STROM_VORZEICHEN;
    spannung_V = b * 1.25e-3f;
    return true;
  }
}

// ---------------------------------------------------------------------
//  Zustand
// ---------------------------------------------------------------------
WiFiClientSecure netz;
PubSubClient     mqtt(netz);
Preferences      flash;

String topicStatus = String(MQTT_TOPIC) + "/status";
String topicOnline = String(MQTT_TOPIC) + "/online";
String topicCmd    = String(MQTT_TOPIC) + "/cmd";

bool     sensorOk      = false;
double   ladung_mAh    = KAPAZITAET_MAH * 0.5;  // aktueller Inhalt
double   kapazitaet    = KAPAZITAET_MAH;
double   heuteRein_mAh = 0, heuteRaus_mAh = 0;
double   gesamtRein_mAh = 0, gesamtRaus_mAh = 0;
double   seitVollRaus_mAh = 0;                  // zum Ermitteln der echten Kapazität
double   heuteRaus_Wh = 0, gesamtRaus_Wh = 0, seitReset_Wh = 0;  // Energie (wichtig bei 12-V-Ausgang)
float    strom_mA = 0, spannung_V = 0;
float    stromMittel_mA = 0;                    // gleitender Mittelwert (~30 min)
bool     mittelInit = false;
bool     kalibriert = false;                    // schon einmal voll/leer erkannt?
int      heuteTag = -1;
uint32_t letzteMessung_us = 0;
uint32_t letztesSenden_ms = 0, letztesSpeichern_ms = 0, letzterVerbindungsversuch_ms = 0;
uint32_t vollSeit_ms = 0;

// ---------------------------------------------------------------------
//  Hilfsfunktionen
// ---------------------------------------------------------------------

// Grobe Ruhespannungs-Tabelle für Li-Ion (pro Zelle). Wird nur benutzt,
// um beim allerersten Start einen Startwert zu schätzen.
float socAusSpannung(float vZelle) {
  static const float v[]   = {3.00, 3.30, 3.45, 3.55, 3.62, 3.68, 3.74, 3.80, 3.88, 3.96, 4.06, 4.15};
  static const float soc[] = {0,    2,    6,    12,   20,   30,   40,   52,   63,   75,   88,   100};
  const int n = sizeof(v) / sizeof(v[0]);
  if (vZelle <= v[0]) return 0;
  if (vZelle >= v[n - 1]) return 100;
  for (int i = 1; i < n; i++) {
    if (vZelle < v[i]) {
      float t = (vZelle - v[i - 1]) / (v[i] - v[i - 1]);
      return soc[i - 1] + t * (soc[i] - soc[i - 1]);
    }
  }
  return 100;
}

void speichern() {
  flash.putDouble("ladung", ladung_mAh);
  flash.putDouble("kap", kapazitaet);
  flash.putDouble("ges_in", gesamtRein_mAh);
  flash.putDouble("ges_out", gesamtRaus_mAh);
  flash.putDouble("svr", seitVollRaus_mAh);
  flash.putDouble("h_in", heuteRein_mAh);
  flash.putDouble("h_out", heuteRaus_mAh);
  flash.putInt("h_tag", heuteTag);
  flash.putBool("kal", kalibriert);
  flash.putDouble("h_wh", heuteRaus_Wh);
  flash.putDouble("g_wh", gesamtRaus_Wh);
  flash.putDouble("r_wh", seitReset_Wh);
  letztesSpeichern_ms = millis();
}

void laden() {
  kapazitaet       = flash.getDouble("kap", KAPAZITAET_MAH);
  gesamtRein_mAh   = flash.getDouble("ges_in", 0);
  gesamtRaus_mAh   = flash.getDouble("ges_out", 0);
  seitVollRaus_mAh = flash.getDouble("svr", 0);
  heuteRein_mAh    = flash.getDouble("h_in", 0);
  heuteRaus_mAh    = flash.getDouble("h_out", 0);
  heuteTag         = flash.getInt("h_tag", -1);
  kalibriert       = flash.getBool("kal", false);
  heuteRaus_Wh     = flash.getDouble("h_wh", 0);
  gesamtRaus_Wh    = flash.getDouble("g_wh", 0);
  seitReset_Wh     = flash.getDouble("r_wh", 0);
  if (flash.isKey("ladung")) {
    ladung_mAh = flash.getDouble("ladung", kapazitaet * 0.5);
  } else if (MESSUNG_AN_ZELLEN && sensorOk) {
    // Erster Start: Startwert aus der Spannung schätzen
    float i, u;
    delay(400);
    if (ina::read(i, u)) {
      ladung_mAh = kapazitaet * socAusSpannung(u / ZELLEN_IN_REIHE) / 100.0;
      Serial.printf("Erster Start: Startwert aus Spannung %.3f V geschätzt: %.0f %%\n",
                    u, ladung_mAh / kapazitaet * 100);
    }
  }
}

void setzeVoll() {
  seitReset_Wh = 0;
  if (seitVollRaus_mAh > kapazitaet * 0.5 && kalibriert) {
    Serial.printf("Seit letztem 'voll' entnommen: %.0f mAh\n", seitVollRaus_mAh);
  }
  ladung_mAh = kapazitaet;
  seitVollRaus_mAh = 0;
  kalibriert = true;
  speichern();
}

void tageswechselPruefen() {
  struct tm t;
  if (!getLocalTime(&t, 0)) return;  // noch keine Uhrzeit
  if (heuteTag != t.tm_yday) {
    if (heuteTag != -1) { heuteRein_mAh = 0; heuteRaus_mAh = 0; heuteRaus_Wh = 0; }
    heuteTag = t.tm_yday;
    speichern();
  }
}

// ---------------------------------------------------------------------
//  Messen und Ladung zählen
// ---------------------------------------------------------------------
void messen() {
  if (!sensorOk || !ina::ready()) return;
  float i, u;
  if (!ina::read(i, u)) return;
  // Am Ausgang fließt Strom nur zum Modem: immer als Verbrauch (negativ) zählen.
  // Damit ist es egal, ob INPUT und OUTPUT vertauscht angeschlossen sind.
  if (!MESSUNG_AN_ZELLEN) i = -fabsf(i);

  uint32_t jetzt = micros();
  double dt_h = (uint32_t)(jetzt - letzteMessung_us) / 3.6e9;  // Stunden
  letzteMessung_us = jetzt;
  if (dt_h > 0.01) dt_h = 0;  // nach langer Pause (z. B. Start) nicht hochrechnen

  strom_mA = i;
  spannung_V = u;

  // gleitender Mittelwert über ca. 30 min (für die Restlaufzeit)
  const float alpha = 0.282f / 1800.0f;
  if (!mittelInit) { stromMittel_mA = i; mittelInit = true; }
  else stromMittel_mA += alpha * (i - stromMittel_mA);

  double dq = i * dt_h;  // mAh, positiv = Laden
  if (dq >= 0) {
    gesamtRein_mAh += dq;
    heuteRein_mAh  += dq;
    ladung_mAh     += dq * LADE_WIRKUNGSGRAD;
  } else {
    gesamtRaus_mAh   += -dq;
    heuteRaus_mAh    += -dq;
    seitVollRaus_mAh += -dq;
    ladung_mAh       += dq;
    double wh = -dq * u / 1000.0;
    heuteRaus_Wh  += wh;
    gesamtRaus_Wh += wh;
    seitReset_Wh  += wh;
  }

  if (MESSUNG_AN_ZELLEN) {
    float vZelle = u / ZELLEN_IN_REIHE;
    // Voll: hohe Spannung und Ladestrom fast null (Ladegerät hat abgeschaltet)
    // muss 2 Minuten stabil sein, damit Wolken-Schwankungen nicht täuschen
    if (vZelle >= VOLL_SPANNUNG && i < VOLL_RESTSTROM_MA && i > -300) {
      if (vollSeit_ms == 0) vollSeit_ms = millis();
      if (millis() - vollSeit_ms > 120000 && ladung_mAh < kapazitaet * 0.995) {
        Serial.println("Akku voll erkannt -> 100 %");
        setzeVoll();
      }
    } else {
      vollSeit_ms = 0;
    }
    // Leer: Spannung unter Schwelle -> 0 %
    if (vZelle > 2.5f && vZelle <= LEER_SPANNUNG && ladung_mAh > 0) {
      Serial.println("Akku leer erkannt -> 0 %");
      if (kalibriert && seitVollRaus_mAh > kapazitaet * 0.3) {
        // Echte Kapazität lernen: was wir seit "voll" entnommen haben
        kapazitaet = 0.7 * kapazitaet + 0.3 * seitVollRaus_mAh;
        Serial.printf("Kapazität angepasst auf %.0f mAh\n", kapazitaet);
      }
      ladung_mAh = 0;
      speichern();
    }
  }

  if (ladung_mAh > kapazitaet) ladung_mAh = kapazitaet;
  if (ladung_mAh < 0) ladung_mAh = 0;
}

// ---------------------------------------------------------------------
//  MQTT
// ---------------------------------------------------------------------
void befehlEmpfangen(char *topic, byte *payload, unsigned int len) {
  String cmd;
  for (unsigned int i = 0; i < len; i++) cmd += (char)payload[i];
  cmd.trim();
  Serial.printf("Befehl: %s\n", cmd.c_str());
  if (cmd == "voll") {
    setzeVoll();
  } else if (cmd == "leer") {
    ladung_mAh = 0; speichern();
  } else if (cmd.startsWith("kapazitaet=")) {
    double k = cmd.substring(11).toDouble();
    if (k >= 500 && k <= 200000) {
      ladung_mAh = ladung_mAh / kapazitaet * k;
      kapazitaet = k; speichern();
    }
  } else if (cmd.startsWith("prozent=")) {
    double p = cmd.substring(8).toDouble();
    if (p >= 0 && p <= 100) { ladung_mAh = kapazitaet * p / 100.0; speichern(); }
  } else if (cmd == "zaehler_reset") {
    gesamtRein_mAh = gesamtRaus_mAh = heuteRein_mAh = heuteRaus_mAh = 0;
    heuteRaus_Wh = gesamtRaus_Wh = 0; seitVollRaus_mAh = 0; seitReset_Wh = 0; speichern();
  }
  letztesSenden_ms = 0;  // sofort neuen Stand senden
}

void senden() {
  char json[480];
  struct tm t;
  long zeit = getLocalTime(&t, 0) ? (long)time(nullptr) : 0;
  int n;
  if (MESSUNG_AN_ZELLEN) {
    n = snprintf(json, sizeof(json),
      "{\"modus\":\"zelle\",\"soc\":%.1f,\"mah\":%.0f,\"kap\":%.0f,"
      "\"v\":%.3f,\"i\":%.1f,\"i_avg\":%.1f,\"p\":%.2f,"
      "\"heute_in\":%.0f,\"heute_out\":%.0f,\"ges_in\":%.0f,\"ges_out\":%.0f,"
      "\"seit_voll\":%.0f,\"kal\":%s,\"heute_wh\":%.2f,\"ges_wh\":%.2f,"
      "\"rssi\":%d,\"up\":%lu,\"t\":%ld}",
      ladung_mAh / kapazitaet * 100.0, ladung_mAh, kapazitaet,
      spannung_V, strom_mA, stromMittel_mA, spannung_V * strom_mA / 1000.0,
      heuteRein_mAh, heuteRaus_mAh, gesamtRein_mAh, gesamtRaus_mAh,
      seitVollRaus_mAh, kalibriert ? "true" : "false", heuteRaus_Wh, gesamtRaus_Wh,
      WiFi.RSSI(), (unsigned long)(millis() / 1000), zeit);
  } else {
    n = snprintf(json, sizeof(json),
      "{\"modus\":\"ausgang\",\"v\":%.3f,\"i\":%.1f,\"i_avg\":%.1f,\"p\":%.2f,"
      "\"heute_out\":%.0f,\"ges_out\":%.0f,\"heute_wh\":%.2f,\"ges_wh\":%.2f,"
      "\"seit_reset_wh\":%.2f,\"seit_reset_mah\":%.0f,\"rssi\":%d,\"up\":%lu,\"t\":%ld}",
      spannung_V, -strom_mA, -stromMittel_mA, -spannung_V * strom_mA / 1000.0,
      heuteRaus_mAh, gesamtRaus_mAh, heuteRaus_Wh, gesamtRaus_Wh,
      seitReset_Wh, seitVollRaus_mAh,
      WiFi.RSSI(), (unsigned long)(millis() / 1000), zeit);
  }
  if (!sensorOk) {
    snprintf(json, sizeof(json), "{\"fehler\":\"INA226 nicht gefunden - Verdrahtung pruefen\",\"up\":%lu}",
             (unsigned long)(millis() / 1000));
  }
  bool ok = mqtt.publish(topicStatus.c_str(), json, true);  // retained: App sieht sofort den letzten Wert
  Serial.printf("Gesendet (%s): %s\n", ok ? "ok" : "FEHLER", json);
  (void)n;
}

void verbinden() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected()) return;
  if (millis() - letzterVerbindungsversuch_ms < 15000 && letzterVerbindungsversuch_ms != 0) return;
  letzterVerbindungsversuch_ms = millis();

  String id = "esp32-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  Serial.printf("MQTT verbinden mit %s ... ", MQTT_HOST);
  // "Letzter Wille": wenn der ESP32 verschwindet, meldet der Broker "0"
  if (mqtt.connect(id.c_str(), MQTT_USER, MQTT_PASS, topicOnline.c_str(), 1, true, "0")) {
    Serial.println("ok");
    mqtt.publish(topicOnline.c_str(), "1", true);
    mqtt.subscribe(topicCmd.c_str(), 1);
    letztesSenden_ms = 0;
  } else {
    Serial.printf("fehlgeschlagen, Code %d\n", mqtt.state());
  }
}

// ---------------------------------------------------------------------
//  Start und Hauptschleife
// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== SolarAkkuMonitor ===");
  setCpuFrequencyMhz(80);  // spart Strom, reicht völlig

  sensorOk = ina::begin();
  if (!sensorOk) Serial.println("INA226 NICHT gefunden! Rotes (5V) und schwarzes (GND) Kabel prüfen.");

  flash.begin("akku", false);
  laden();
  letzteMessung_us = micros();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);         // Modem-Sleep: spart viel Strom
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  configTzTime(ZEITZONE, "pool.ntp.org", "time.google.com");

  netz.setCACert(ROOT_CA);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(600);
  mqtt.setKeepAlive(90);
  mqtt.setCallback(befehlEmpfangen);
}

void loop() {
  messen();
  tageswechselPruefen();
  verbinden();
  mqtt.loop();

  if (mqtt.connected() && (letztesSenden_ms == 0 || millis() - letztesSenden_ms >= SENDE_INTERVALL_S * 1000UL)) {
    letztesSenden_ms = millis();
    if (letztesSenden_ms == 0) letztesSenden_ms = 1;
    senden();
  }
  if (millis() - letztesSpeichern_ms >= SPEICHER_INTERVALL_S * 1000UL) speichern();

  delay(20);
}
