# Solarpanel messen

ESP32 + INA226 misst den Verbrauch am Ausgang des Solar-Akkus und schickt die Werte per MQTT (HiveMQ Cloud) an eine Android-App.

- **Anleitung:** [ANLEITUNG.md](ANLEITUNG.md)
- **Firmware:** `firmware/SolarAkkuMonitor` (Arduino, C++)
- **Android-App:** `android/`
- **Fertige APK:** Reiter *Actions* → letzter Lauf "Bauen" → unten unter *Artifacts* "SolarAkku-apk"

> Trag echte Passwörter nur lokal in `config.h` ein und lade sie nicht hier hoch.
