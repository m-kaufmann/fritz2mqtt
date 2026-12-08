# Änderungen

## 0.1.21 – Stable (08.12.2026)

- Eigener MQTT-Worker hält Netzwerkoperationen aus dem Hauptloop; begrenzter fairer Messwertpuffer und Revisions-/Generationsschutz.
- HTTP-/HTTPS-Zeitbudgets greifen schon beim Versand der Anfrageheader; sichere Timer-/Socket-Bereinigung und keine automatische Wiederholung unklarer Stellversuche.
- WLAN-Energiesparen deaktiviert; konservative Wiederherstellung nur bei anhaltendem Kommunikationsausfall, mit Schutz für OTA, Einrichtung und aktive Aufträge.
- Begrenztes Betriebslogging statt Entwicklungsaufzeichnung: keine periodischen Dumps, kein Entwicklungs-Ereignisring, keine Paket-Traces und kein Mac-Beobachter. Status-/Fehlerzähler bleiben im RAM.
- Konfiguration, Gerätezuordnungen und MQTT-Topics bleiben kompatibel.
- Das originale **Espressif ESP32-DevKitC-32E V4 (4 MB)** erzielte im geprüften Aufbau gute Erreichbarkeit und Stabilität: rund 22 Stunden durchgehender Betrieb ohne Neustart, WLAN-/IP-Abbruch oder MQTT-Wiederverbindung.
- Factory-/OTA-Datei mit exakt zugeordneten Quellen, Lizenzen und Prüfsummen. [Versionshinweise und Prüfbericht](docs/release-0.1.21.md).

## 0.1.21-dev – Dauerbetrieb ohne Entwicklungsaufzeichnung (07.12.2026)

- Stabilitätsverbesserungen aus 0.1.20 bleiben erhalten: eigener MQTT-Worker, fairer Messwertpuffer, HTTP-/HTTPS-Zeitbudgets, sichere Bereinigung und begrenzte WLAN-Wiederherstellung.
- Normales Betriebslogging auf INFO: Zustandswechsel, Warnungen und Fehler; keine periodischen Diagnosezeilen und keine erfolgreichen HTTP-Transaktionen im Log.
- Entwicklungs-Ereignisring, separater Diagnose-Endpunkt, Paket-Traces und Mac-Beobachter entfernt. Keine Logdateien und keine regelmäßigen Log-Schreibvorgänge im Flash.
- Bestehende Status-/Fehlerzähler und je ein letzter HTTP-Vorgang/Fehler bleiben begrenzt im RAM erhalten. Konfigurationsschema und MQTT-Topics bleiben kompatibel.
- Lokaler Entwicklungsbuild; noch keine Veröffentlichung oder Geräteinstallation. [Umfang und Prüfung](docs/operating-firmware-2026-12-07.md).

## 0.1.20-dev – Stabilität und Logging (02.12.2026)

- Eigene MQTT-Owner-Task; Hauptloop und SDK-Callbacks warten nicht mehr auf MQTT-Netzwerkoperationen.
- Fairer begrenzter Messwertpuffer, neue wartende Werte je Topic und Schutz durch Clientgeneration.
- HTTP-Abbruch bereits vor Anfrageheadern, gemeinsames Budget im HTTPS-Backend und sichere Clientbereinigung.
- WLAN-Energiesparen NONE; begrenzte Wiederverbindung nach mehrfachem Transportausfall ohne Kommunikationsfortschritt.
- Numerische Zustands-/Speicher-/Taskdiagnose und begrenzter Ereignisring; serielle Diagnose alle fünf Sekunden.
- Mac-Beobachter für LAN und UART mit unabhängigen Timeouts und maximal 100 MiB rotierenden Logs.
- Nur Entwicklungsprüfung am separaten Testgerät, kein Stable-Angebot. [Diagnosebeschreibung](docs/development-logging.md).

## 0.1.19 – Stable (29.11.2026)

- Vollständige Gateway-JSON-Ausgabe und validierte Speicherung großer Konfigurationen.
- Wiederverbindung ohne alte Transport-Wartezeit, mit Erhalt von Anmeldesperren.
- Zeitgesteuerter Abbruch langsamer HTTP-Anfragen und bestätigte MQTT-Abonnements mit Wiederholung bei Fehlern.
- WLAN-Scan im Einrichtungs-AP und geschlossener OTA-HTTP-Fehlerpfad.
- Analyse, lokale Prüfungen und offene Hardwareabnahme stehen in [Stabilitätsprüfung](docs/stability-review-2026-11-29.md).

## 0.1.18 – Stable (20.11.2026)

- Gültige Stellaufträge für mehrere Geräte werden begrenzt gepuffert und im HTTP-Worker seriell abgearbeitet.
- Ein neuer wartender Sollwert desselben Geräts ersetzt dessen vorherigen wartenden Sollwert am bisherigen FIFO-Platz. Neutralwerte lassen wartende Aufträge bestehen.
- Drei Minuten maximale Wartezeit ab Empfang und Diagnosezähler pro Gerät. Einzelheiten und lokale Prüffälle stehen in [MQTT Sollwertgruppen](docs/mqtt-command-buffer.md).

## 0.1.17 – Stable (16.11.2026)

- Unterstützung für FRITZ!Smart Energy 200 über die FRITZ!Box. Steckdosen und Thermostate lassen sich gemeinsam in einem Gateway zuordnen.
- Steckdosenkachel mit eingerichtetem Anzeigenamen und großem Ein/Aus-Schalter, der den gemeldeten Schaltzustand anzeigt. Netzspannung und Energiezähler erscheinen mit einer Nachkommastelle.
- Eigene MQTT-Topics für Schaltbefehl, Schaltzustand, Momentanleistung, Energiezähler, Netzspannung und Temperatur.

## 0.1.16 – Stable (15.11.2026)

- „Topics vorbelegen“ ist im aufgeklappten Bereich „Datenpunkte und Topics“ sichtbar. Bereits geöffnete Bereiche bleiben beim Hinzufügen und Entfernen anderer Geräte offen.
- Während eines Stellauftrags ändert nur der zugehörige „Übernehmen“-Button seine Farbe. Weitere Stellaufträge sind bis zum Abschluss gesperrt.
- Der gespeicherte MQTT-Topic-Präfix steht beim späteren Konfigurieren weiterer Thermostate wieder zur Verfügung. Die vorgeschlagenen Topics lassen sich pro Thermostat bearbeiten.

## 0.1.14 – Stable (15.11.2026)

- WLAN-Einrichtung und Standortwechsel nutzen dieselbe Gateway-Oberfläche. Beide WLAN-Profile werden vor dem Neustart dauerhaft gespeichert.
- WLAN-Suche im Einrichtungs-AP und im laufenden Betrieb. Netzname, Signalstärke und Schutzstatus stehen in der Auswahlliste. Die SSID kann weiterhin von Hand eingegeben werden.
- Der MQTT-Topic-Präfix lässt sich dauerhaft einstellen und für neue Topic-Vorschläge verwenden.
- Gespeicherte Passwörter zeigen einen Platzhalter. Buttons sind gruppenweise ausgerichtet und der Speicherbutton wird bei Änderungen aktiv.
- Diagnose und Firmware-Übersicht zeigen Bezeichnungen und Werte zweispaltig. Statussymbole kennzeichnen Verbindung, Prüfung, Warnung und Fehler.
- Heizkörper-Icon für den iOS-Home-Bildschirm und den Browser-Tab. Das Favicon war im Test in Chrome sichtbar. Safari zeigte im Tab weiterhin sein Ersatzsymbol.
- Stabiles OTA-Angebot für `esp32-4mb-v1` mit Factory- und OTA-Datei, exakt zugeordneten Build-Quellen, Lizenztexten und SHA-256-Prüfsummen.

## 0.1.4-dev – erweiterte Netzwerkdiagnose

- Native WLAN-/IP-/AP-Ereigniszähler, Resetgrund und Hauptloop-Pausen in der Status-API.
- HTTP-Fehler um unmittelbares errno, Transportdetails und AP-Kontext ergänzt.
- Ereignis-Callbacks verwenden ausschließlich atomare Zähler.
- Intel-macOS-Runner für die CommonCrypto-Hosttests statt des kapazitätsbeschränkten ARM-Pools.
- Diagnoseentwicklung; Ursache wiederholter Nichterreichbarkeit weiterhin in Untersuchung. Kein neues Firmware-Release.

## 0.1.1-dev – HTTP-Diagnose am Testgerät

- AHA-Abfragen erst bei bestehender WLAN-/IP-Verbindung; unmittelbarer Anstoß nach Verbindung statt unnötiger Start-Fehlerwartezeit.
- Netzwerkwartezeit acht Sekunden, zusätzlich vor jeder HTTP-Phase auf das verbleibende 20-Sekunden-Budget begrenzt.
- Geheimnisfreier HTTP-Statuscache mit letzter Transaktion und letztem Fehler; getrennte Fehlercodes für Netzwerk-/Lesephase.
- Bestehende Grenzen für Sollwerte, Gültigkeitsdauer und einmaligen Schreibversuch unverändert.
- Nur als Entwicklungsbuild am separaten Testgerät; bestehendes Prerelease-Paket 0.1.0 unverändert.

## 0.1.0-dev – noch nicht freigegeben

- Eigenständiger Gateway-Kern mit neutralen Werkseinstellungen und frei wählbaren MQTT-Topics.
- Konfigurierbarer NVS-Namensraum für den Erhalt bestehender Installationen.
- Bisheriger AHA-, MQTT-, WLAN- und HTTP-Body-Code mit Hosttests übernommen.
- Quellbuildprofil für ESP32-WROOM-32, zwei Status-LEDs und Gehäusedokumentation.
- System/Firmware-Tab: explizite Updateprüfung, Bestätigung und Fortschritt mit Neustartkontrolle.
- HTTPS-Quelle und Hardwareprofil fest gebunden; alte Versionen, veraltete Metadaten und ungültige Prüfsummen gesperrt.
- Noch kein stabiler Firmwaredownload; Hosting und echte OTA-Abnahme stehen aus.
