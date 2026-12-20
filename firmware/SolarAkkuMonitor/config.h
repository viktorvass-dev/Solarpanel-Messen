// =====================================================================
//  config.h  –  HIER trägst du deine Daten ein (nur diese Datei ändern)
// =====================================================================
#pragma once

// ---------- WLAN des 4G-Modems ----------
#define WIFI_SSID      "DEIN_WLAN_NAME"
#define WIFI_PASS      "DEIN_WLAN_PASSWORT"

// ---------- MQTT-Broker (HiveMQ Cloud, kostenlos) ----------
// Host steht in der HiveMQ-Cloud-Konsole unter "Cluster URL",
// z. B. "abc123def456.s1.eu.hivemq.cloud"
#define MQTT_HOST      "DEIN_CLUSTER.s1.eu.hivemq.cloud"
#define MQTT_PORT      8883              // TLS-Port, nicht ändern
#define MQTT_USER      "solarakku-esp"   // in HiveMQ unter "Access Management" anlegen
#define MQTT_PASS      "EIN_LANGES_PASSWORT"

// Themen-Präfix. Muss in der App genauso eingetragen werden.
// Mehrere Akkus? Dann z. B. "solarakku/kamera2".
#define MQTT_TOPIC     "solarakku/kamera1"

// ---------- Messaufbau ----------
// 0 = Sensor sitzt am Ausgang zum Modem (deine Variante, Gehäuse bleibt zu).
//     Gemessen werden Verbrauch und Leistung, KEIN Ladestand in Prozent.
// 1 = Sensor sitzt an den Akkuzellen im Gehäuse (echter Ladestand).
#define MESSUNG_AN_ZELLEN   0

// Nennkapazität in mAh. Achtung: Billig-Akkus haben oft deutlich weniger
// als aufgedruckt. Nach einem vollen Zyklus kannst du den echten Wert aus
// der App ablesen ("entladen seit voll") und hier eintragen.
#define KAPAZITAET_MAH      20000

// Anzahl Zellen in Reihe (bei diesen Powerbanks fast immer 1).
#define ZELLEN_IN_REIHE     1

// Widerstand des Shunts. M5Stack Unit INA226-10A: 0.005 (5 mOhm).
// Einfaches Modul mit Aufdruck "R010": 0.01, "R100": 0.1.
#define SHUNT_OHM           0.005f

// Wenn der Strom negativ angezeigt wird (bzw. bei Zellen-Messung "lädt"
// statt "entlädt"): hier 1 auf -1 ändern (oder IN+ und IN- tauschen).
#define STROM_VORZEICHEN    1

// Automatische Kalibrierung (nur bei MESSUNG_AN_ZELLEN = 1):
// Spannung pro Zelle, ab der der Akku als "voll" gilt (wenn kaum noch Ladestrom fließt)
#define VOLL_SPANNUNG       4.15f
#define VOLL_RESTSTROM_MA   60.0f
// Spannung pro Zelle, unter der der Akku als "leer" gilt
#define LEER_SPANNUNG       3.30f

// Ladewirkungsgrad: nicht jede hineingeladene mAh kommt wieder heraus.
#define LADE_WIRKUNGSGRAD   0.97f

// ---------- Zeiten ----------
#define SENDE_INTERVALL_S   60    // alle 60 s an die App senden
#define SPEICHER_INTERVALL_S 600  // alle 10 min Ladestand im Flash sichern

// ---------- I2C-Pins (Standard beim Freenove ESP32) ----------
#define PIN_SDA             21
#define PIN_SCL             22
#define INA226_ADRESSE      0x41  // M5Stack Unit INA226-10A: 0x41, einfache Module: meist 0x40

// ---------- Zeitzone (für "heute"-Zähler) ----------
#define ZEITZONE            "CET-1CEST,M3.5.0,M10.5.0/3"

// ---------- TLS-Stammzertifikate (HiveMQ Cloud nutzt Let's Encrypt) ----------
// Nicht ändern.
static const char ROOT_CA[] PROGMEM = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICGzCCAaGgAwIBAgIQQdKd0XLq7qeAwSxs6S+HUjAKBggqhkjOPQQDAzBPMQsw
CQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJuZXQgU2VjdXJpdHkgUmVzZWFyY2gg
R3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBYMjAeFw0yMDA5MDQwMDAwMDBaFw00
MDA5MTcxNjAwMDBaME8xCzAJBgNVBAYTAlVTMSkwJwYDVQQKEyBJbnRlcm5ldCBT
ZWN1cml0eSBSZXNlYXJjaCBHcm91cDEVMBMGA1UEAxMMSVNSRyBSb290IFgyMHYw
EAYHKoZIzj0CAQYFK4EEACIDYgAEzZvVn4CDCuwJSvMWSj5cz3es3mcFDR0HttwW
+1qLFNvicWDEukWVEYmO6gbf9yoWHKS5xcUy4APgHoIYOIvXRdgKam7mAHf7AlF9
ItgKbppbd9/w+kHsOdx1ymgHDB/qo0IwQDAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0T
AQH/BAUwAwEB/zAdBgNVHQ4EFgQUfEKWrt5LSDv6kviejM9ti6lyN5UwCgYIKoZI
zj0EAwMDaAAwZQIwe3lORlCEwkSHRhtFcP9Ymd70/aTSVaYgLXTWNLxBo1BfASdW
tL4ndQavEi51mI38AjEAi/V3bNTIZargCyzuFJ0nN6T5U6VR5CmD1/iQMVtCnwr1
/q4AaOeMSQ+2b1tbFfLn
-----END CERTIFICATE-----
)PEM";
