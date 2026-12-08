# FRITZ2MQTT 0.1.21 Stable

Freigegeben am 08.12.2026 für `esp32-4mb-v1` (ESP32 mit 4 MB Flash).
[Download mit Firmware, Quellen und Lizenzen](https://github.com/m-kaufmann/fritz2mqtt/releases/tag/v0.1.21).
Bestehende Gateways finden das Angebot unter **System / Firmware → Nach Updates suchen**.
Die Installation erfolgt erst nach Bestätigung am Gerät. WLAN-Profile,
FRITZ!Box-/MQTT-Einstellungen, Gerätezuordnungen und Topics bleiben erhalten.

## Verbesserungen gegenüber 0.1.19

- MQTT-Netzwerkoperationen in eigener Task statt im Hauptloop; kurze Callbacks,
  fairer begrenzter Messwertpuffer und Schutz vor Nachrichten alter Revisionen
  oder Verbindungsgenerationen.
- Frühes gemeinsames HTTP-/HTTPS-Zeitbudget bereits beim Versand der Header,
  sichere Timer-/Socket-Bereinigung und erhaltene Einmal-Schreibregel bei
  unklaren Antworten auf Stellbefehle.
- WLAN-Energiesparen deaktiviert. Konservative WLAN-Wiederherstellung nur bei
  länger ausbleibendem Kommunikationsfortschritt und mehreren unabhängigen
  Transportfehlern; Schutz bei OTA, Einrichtung, Scan, Aufträgen und Anmeldesperren.
- Begrenztes Betriebslogging auf INFO mit aktuellen Status-/Fehlerzählern im RAM.
  Keine periodischen Entwicklungsdumps, kein Entwicklungs-Ereignisring,
  keine Paket-Traces und kein Mac-Beobachter. Keine dauerhaften Logdateien
  oder regelmäßigen Log-Schreibvorgänge im Flash.
- Konfigurationsschema, frei eingetragene Topics und Gerätezuteilung kompatibel.

## Gute Betriebswerte mit dem Espressif-Board

Das originale **Espressif ESP32-DevKitC-32E V4 (4 MB Flash)** erzielte im
geprüften Aufbau gute Erreichbarkeit und Stabilität. Der Test mit 0.1.21-dev
lief über **22 Stunden 12 Minuten ohne Neustart, WLAN-/IP-Abbruch oder
MQTT-Wiederverbindung**. Es war keine automatische WLAN-Wiederherstellung nötig.
Versorgung über USB-Steckernetzteil, Standort im selben Zimmer wie die
FRITZ!Box und direkte Verbindung mit deren WLAN; zuletzt etwa **−42 dBm**.

Wiederholte kurze Stichproben waren vollständig erfolgreich: morgens
60/60 Pingantworten und 10/10 Statusabfragen, abends 30/30 Pingantworten und
5/5 Statusabfragen. FRITZ!Box und MQTT waren verbunden, Messwerte aktuell.
Die Konfiguration nach der OTA-Installation war unverändert.

Bei 1.365 FRITZ!Box-HTTP-Abfragen gab es zwei einzelne Zeitüberschreitungen
beim Lesen der Antwortheader nach jeweils rund acht Sekunden. Die folgenden
Abfragen waren ohne Eingriff wieder erfolgreich; es trat kein Geräteausfall
auf. Die Werte beschreiben diesen geprüften Aufbau und begründen keine
pauschale Ausfallgarantie für andere Funkumgebungen. Es lief keine dauerhafte
externe Protokollierung; Grundlage sind Geräte-Laufzeit, kumulierte Fehlerzähler
und begrenzte Erreichbarkeits-/Live-Log-Stichproben.

Einzelne SDK-Debugtexte zum HTTP-Verbindungsende können in der Live-Logansicht
erscheinen. Ein solcher Text allein ist kein fehlgeschlagener Abruf;
Antwortvollständigkeit und der HTTP-Fehlerzähler sind maßgeblich.

## Build und Verifikation

Der auf Hardware geprüfte Quellstand ist `233bd9c9f85121afe239319274e067e2719a2cba`
(0.1.21-dev). Für Stable ändert sich ausschließlich die Firmware-Versionsnummer;
Gateway-, MQTT-, HTTP- und WLAN-Logik bleiben identisch. Der Stable-Build wird
separat mit **ESPHome 2026.10.1 / ESP-IDF 5.5.6** erstellt und erhält ein eigenes
Quellen-/Lizenzpaket. Maßgeblich sind Quellencommit und SHA-256-Werte in `build.json`
und `SHA256SUMS.txt` des Downloads.

Hosttests mit ASan/UBSan prüfen Befehlsgruppen mit drei/acht Thermostaten,
Neutralwerte, Revision/Generation, Altersgrenzen, Fehlerpfade, fairen Messwert-Rückstau,
Zeitbudgets und Wiederherstellungssperren. Hinzu kommen beide ESPHome-Konfigurationen,
ESP32-Build, JSON-Größentest und JavaScript-Syntaxprüfung.
Der Download enthält Factory-/OTA-Datei, Manifest, exakte Projekt-/ESPHome-/ESP-IDF-/
Managed-Quellen, Abhängigkeiten und ursprüngliche Lizenz-/Copyrighttexte.

Die Freigabe umfasst die Stable-Veröffentlichung und den Abschluss von PR #7
nach `main`. Sie löst keine automatische Installation auf bestehenden Geräten aus.

Lokale Stable-Prüfung: alle Hosttests mit Sanitizern und JavaScript-Prüfung,
beide ESPHome-Konfigurationen, vollständiger ESP32-Build und JSON-Größentest
bestanden. Binär-/Symbolprüfung bestätigt stabile Versionskennung, korrekten
Kanal, erhaltene MQTT-/HTTP-/Wiederherstellungsfunktionen und entfernte
Entwicklungsinstrumentierung. Statischer RAM 51.540 Bytes, Flashbelegung
1.242.831 Bytes; OTA-Datei 1.242.944 Bytes.

SHA-256 OTA: `38bf864f872bd43c960f4065149f98a1b70abbb9e9cbeaf1ef1f0e5388af8852`.
SHA-256 Factory: `a884fd30573ada47c066bf93ee94b2fb9a3705e0e6e77603094a275905d6295c`.
