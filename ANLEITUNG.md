# Solar-Akku-Monitor: Anleitung

ESP32 + INA226 messen, was dein Solar-Akku an das 4G-Modem abgibt, und schicken das übers Modem-WLAN ins Internet. Die Android-App zeigt es dir von überall an.

## 0. Was das System kann und was nicht (bitte zuerst lesen)

Weil das Gehäuse zu bleibt, misst der Sensor **nur am Ausgang zum Modem**. Das heißt:

| Kann es | Kann es nicht |
|---|---|
| Leistung des Modems in Watt, live und als 30-Minuten-Mittel | Ladestand in Prozent |
| Verbrauch heute und gesamt (Wh und mAh) | Sehen, wie viel das Solarpanel nachlädt |
| Abschätzen, wie lange ein **voller** Akku ohne Sonne reicht | Sagen, ob der Akku gerade voll oder halb leer ist |
| Melden, wenn keine Daten mehr kommen (meist: Akku leer, Modem aus) | Den Eigenverbrauch des ESP32 mitzählen (der hängt am USB-C) |

Die Offline-Meldung ist in dieser Variante dein eigentlicher "Akku leer"-Alarm. Sie kommt aber erst, **wenn** der Akku leer ist, nicht vorher. Falls du später doch einen echten Prozentwert willst: Die Firmware kann das schon (`MESSUNG_AN_ZELLEN 1` in `config.h`), dafür muss der Sensor aber an die Zellen im Gehäuse.

## 1. Einkaufsliste

| Teil | Wofür | ca. Preis |
|---|---|---|
| Freenove ESP32 (hast du) | Mess-Computer | – |
| **M5Stack Unit INA226-10A** | Strom-/Spannungssensor, fertig aufgebaut, kein Löten | 15–20 € |
| **Grove-auf-Jumper-Kabel (Buchse/female)** | Verbindet M5Stack-Unit mit dem ESP32 | 2–4 € |
| 1× DC-Hohlstecker **mit Schraubklemme** (männlich) | Steckt in den 12V-Ausgang des Akkus | 1–2 € |
| 1× DC-Hohlbuchse **mit Schraubklemme** (weiblich) | Hier steckt das Modem-Kabel rein | 1–2 € |
| ca. 50 cm Litze rot + schwarz, 0,5–0,75 mm² | Verbindungen | 2 € |
| USB-Kabel für den ESP32 (USB-C auf den Stecker deines Freenove-Boards) | Strom für den ESP32 vom USB-C-Ausgang des Akkus | 3 € |
| kleine wetterfeste Abzweigdose | Schutz draußen | 5 € |

**Wichtig beim Hohlstecker:** Miss den Stecker deines Modem-Netzkabels. Meist ist es 5,5 × 2,1 mm, manchmal 5,5 × 2,5 mm. Beide Adapter müssen dazu passen.

> Diese Liste geht davon aus, dass das Modem am **12V-Rundstecker** hängt. Wenn es am USB-C hängt, sag Bescheid, dann ändert sich die Verkabelung (USB-C lässt sich nicht so einfach auftrennen).

## 2. Verkabelung (ohne Löten)

```
  AKKU 12V-Ausgang
        │
   [Hohlstecker mit Schraubklemme]
     +  (rot)     −  (schwarz)
        │             │
   ┌────┴─────────────┴────┐
   │  INPUT (+)   INPUT (−) │   M5Stack Unit INA226-10A
   │                        │   (Beschriftung auf der Unit beachten!)
   │  OUTPUT (+) OUTPUT (−) │
   └────┬─────────────┬────┘
        │             │
   [Hohlbuchse mit Schraubklemme]
        │
   Modem-Kabel → 4G-Modem


   Grove-Kabel der Unit       Freenove ESP32
   ─────────────────────      ───────────────
   rot     (5V)          →    5V  (manchmal "VIN")
   schwarz (GND)         →    GND
   gelb    (SDA)         →    GPIO 21
   weiß    (SCL)         →    GPIO 22

   ESP32-USB-Buchse  ←  USB-Kabel  ←  USB-C-Ausgang des Akkus
```

Schritt für Schritt:

1. **Polarität am Hohlstecker prüfen.** Bei fast allen Geräten ist der Innenstift Plus (+). Auf den Schraubadaptern steht meist "+" und "−". Wenn du ein Multimeter hast: einmal am 12V-Ausgang messen, bevor du das Modem anschließt.
2. Hohlstecker-Adapter: rot an "+", schwarz an "−" festschrauben.
3. Die anderen Enden an die **INPUT**-Seite der INA226-Unit (Plus und Minus wie aufgedruckt).
4. Von der **OUTPUT**-Seite der Unit zwei Kabel zur Hohlbuchse (rot an "+", schwarz an "−").
5. Grove-Kabel in die Unit stecken, die vier Jumper-Enden wie in der Tabelle oben auf den ESP32. Die Pin-Namen stehen auf der Platine des Freenove-Boards.
6. Noch **nichts** an den Akku stecken, erst die Firmware aufspielen (Abschnitt 4).

Wenn die Firmware später "INA226 nicht gefunden" meldet: **gelb und weiß tauschen**. Das schadet nichts. Die Kabelfarben sind bei Grove-Kabeln nicht überall gleich belegt.

**Strom am ESP32:** Er braucht ca. 0,2–0,4 W, das ist rund 10–20 % von dem, was ein typisches 4G-Modem zieht. Dieser Anteil wird nicht mitgemessen, weil der ESP32 am USB-C hängt. Viele Akkus schalten einen Ausgang bei sehr kleinem Strom ab. Wenn der ESP32 nach ein paar Minuten ausgeht, ist das die Ursache.

## 3. Übertragungsweg: HiveMQ Cloud (kostenlos)

Warum so: Dein Modem hat eine private IP im Mobilfunknetz. Von außen kommt man nicht an den ESP32 heran. Deshalb schickt der ESP32 seine Werte aktiv an einen Vermittler im Internet (einen **MQTT-Broker**), und die App holt sie dort ab. Der Broker merkt sich immer den letzten Wert, also sieht die App sofort etwas, auch wenn der ESP32 gerade nichts sendet. Verbindungen sind verschlüsselt (TLS) und brauchen Benutzername und Passwort.

Einrichtung (ca. 10 Minuten):

1. Auf **console.hivemq.cloud** registrieren.
2. Einen **Serverless**-Cluster (Free) anlegen. Region egal, z. B. Frankfurt.
3. Im Cluster die **Cluster URL** kopieren, etwa `abc123….s1.eu.hivemq.cloud`. Port ist **8883**.
4. Unter **Access Management** zwei Zugänge anlegen, jeweils mit Recht "Publish and Subscribe":
   - `solarakku-esp` mit einem langen Passwort (für den ESP32)
   - `solarakku-app` mit einem anderen Passwort (für die App)

Datenverbrauch über 4G: mit 60 s Intervall rund **30–60 MB im Monat**. Wenn dein Tarif knapp ist, setz `SENDE_INTERVALL_S` in `config.h` auf 300, dann sind es etwa ein Fünftel.

## 4. Firmware auf den ESP32 spielen

1. **Arduino IDE 2** installieren (arduino.cc).
2. *Datei → Einstellungen → Zusätzliche Boardverwalter-URLs*:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. *Werkzeuge → Board → Boardverwalter*: "**esp32** by Espressif Systems" installieren.
4. *Sketch → Bibliothek einbinden → Bibliotheken verwalten*: "**PubSubClient**" von Nick O'Leary installieren.
5. Den Ordner `firmware/SolarAkkuMonitor` auf den PC kopieren und `SolarAkkuMonitor.ino` öffnen. Die Datei `config.h` öffnet sich als zweiter Tab.
6. In `config.h` eintragen:
   - `WIFI_SSID` / `WIFI_PASS`: WLAN des 4G-Modems
   - `MQTT_HOST`: deine Cluster URL
   - `MQTT_USER` / `MQTT_PASS`: der Zugang `solarakku-esp`
   - Der Rest ist für die M5Stack-Unit schon passend eingestellt (Shunt 0,005 Ω, Adresse 0x41).
7. ESP32 per USB an den PC. *Werkzeuge → Board*: "**ESP32 Dev Module**" (steht auf dem Metallmodul "WROVER", nimm "ESP32 Wrover Module"). Port wählen.
   Wird kein Port angezeigt: Treiber "CH340" bzw. "CP210x" installieren, je nach Chip neben der USB-Buchse.
8. **Hochladen** (Pfeil-Knopf). Falls es bei "Connecting…" hängt: Taste **BOOT** auf dem Board gedrückt halten, bis der Upload startet.
9. *Werkzeuge → Serieller Monitor*, 115200 Baud. Du solltest sehen:
   `INA226 gefunden` → `MQTT verbinden … ok` → `Gesendet (ok): {...}`
   Zum Testen am PC verbindest du dich dafür einfach mit dem Modem-WLAN oder trägst vorübergehend dein Heim-WLAN ein.

Wenn der Strom in der App **negativ** erscheint, sind INPUT und OUTPUT vertauscht. Entweder umklemmen, oder in `config.h` `STROM_VORZEICHEN` auf `-1` setzen und neu hochladen.

## 5. App installieren

1. Die Datei `SolarAkku.apk` aufs Handy kopieren (oder aus dem Chat herunterladen) und antippen.
2. Android fragt, ob du Apps aus dieser Quelle erlauben willst: einmal erlauben.
3. In der App beim ersten Start eintragen: Cluster URL, Port 8883, Benutzer `solarakku-app` mit Passwort, Thema `solarakku/kamera1` (genau wie `MQTT_TOPIC` in `config.h`).
4. "Speichern und verbinden".

In der App:

- **Große Zahl**: was das Modem gerade zieht. Darunter das 30-Minuten-Mittel. Das ist aussagekräftiger, weil 4G-Modems stark schwanken.
- **Verbrauch** heute, gesamt und "seit Markierung". Mit dem Knopf unten setzt du "seit Markierung" auf 0, z. B. wenn du weißt, dass der Akku gerade voll ist. Dann siehst du, wie viel seither verbraucht wurde.
- **Abschätzung**: wie lange ein voller Akku ohne Sonne reicht, und wie viel Wh das Panel pro Tag liefern muss. Die Akku-Energie (Standard 74 Wh = 20.000 mAh × 3,7 V) kannst du in den Einstellungen ändern.
- **Rote Karte "Keine aktuellen Daten"**: seit 5 Minuten nichts gekommen, oder der Broker meldet den ESP32 als weg. Meist heißt das: Akku leer, oder das Modem hat kein Netz.

Die App fragt nur, solange sie offen ist. Eine Push-Benachrichtigung bei "offline" ist eine sinnvolle Erweiterung, die ich nachrüsten kann.

## 6. Fehlersuche

| Meldung | Ursache |
|---|---|
| `INA226 NICHT gefunden` | Grove-Kabel falsch: gelb/weiß tauschen; 5V und GND prüfen |
| `MQTT … fehlgeschlagen, Code 5` | Benutzer/Passwort falsch |
| `MQTT … fehlgeschlagen, Code -2` | Kein Internet oder falsche Cluster URL |
| App: "Broker-Adresse nicht gefunden" | Cluster URL in der App vertippt |
| App verbunden, aber "warte auf erste Daten" | Thema in App und `config.h` nicht identisch |
| Werte sind 0 | Modem hängt nicht hinter der Unit, oder INPUT/OUTPUT nicht verbunden |
