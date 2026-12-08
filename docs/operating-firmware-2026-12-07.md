# 0.1.21-dev – begrenztes Betriebslogging

Historischer Implementierungsnachweis. Die nachfolgende Geräteprüfung und
Freigabe als 0.1.21 Stable stehen im [Releasebericht](release-0.1.21.md).

Auftrag vom 07.12.2026: Die Stabilitätsverbesserungen aus 0.1.20 übernehmen,
zusätzliche Entwicklungslogs und Mac-Beobachtung entfernen. Der passende
Entwurfs-PR #7 bleibt die Arbeitsbasis. Er wird bewusst auf dem dort bereits
gesicherten Stand `90b1659` fortgesetzt; `main` und Stable bleiben unverändert.
Dieser Auftrag umfasst den lokalen Build, keine Installation oder Freigabe
im öffentlichen OTA-Kanal.

## Erhaltene Funktion

- MQTT-Netzwerkoperationen in eigener Owner-Task, kurze Callbacks und begrenzte
  Warteschlangen mit Revisions-/Generationsschutz.
- Fairer Messwertpuffer mit höchstens 40 Einträgen und zwei Minuten Altersgrenze.
- Gemeinsame HTTP-/HTTPS-Zeitbudgets, Schutz bereits beim Versand der Header
  und sichere Timer-/Socket-Bereinigung.
- WLAN-Energiesparen NONE. Wiederherstellung nur nach fünf Minuten ohne
  nachgewiesenen Kommunikationsfortschritt, mindestens drei Transportfehlern
  und drei erfolglosen LAN-Proben. Mindestens 15 Minuten Abstand; OTA, Einrichtung,
  Scan, aktive Aufträge und Anmeldesperren schützen vor einem Eingriff.
- Befehlsqueue, Neutralwert 9.9, Einmal-Schreibversuch und Konfigurationserhalt
  bleiben erhalten. Unklare Schreibantworten lösen keinen automatischen
  erneuten Stellbefehl aus.

## Umfang des Betriebslogs

`logger.level: INFO`, 512 Bytes UART-Sendepuffer und der normale, auf 768 Bytes
begrenzte ESPHome-Puffer für Meldungen anderer Tasks. Normale Live-Meldungen für
Start, Verbindungen, geänderten FRITZ!Box-Status und Fehler. Erfolgreiche
HTTP-Transaktionen sind DEBUG-Meldungen und im normalen Build nicht enthalten.
Eine tatsächlich ausgelöste WLAN-Wiederherstellung erzeugt eine Warnung.
Keine fünfsekündlichen Statusdumps, Task-/Stack-/Heap-Traces oder Paketmitschnitte.

`/gateway/api/status` behält die bisherigen Status- und Befehlsinformationen,
WLAN-/IP-Zähler sowie je **einen** letzten HTTP-Vorgang und letzten HTTP-Fehler.
Hinzu kommen skalare Zähler für Wiederherstellungen, MQTT-Generation,
Rückstau und verworfene Diagnosehinweise. Diese Werte entstehen im normalen
Ablauf, werden nur auf Anfrage ausgeliefert und beim Neustart zurückgesetzt.
Es gibt keinen Ereignisverlauf und keinen `/gateway/api/diagnostics`-Endpunkt.
Keine Passwörter, Session-IDs, Nachrichteninhalte oder freien URLs im Log.

Der ESPHome-Webserver kann seine bereits vorhandene Live-Logansicht anzeigen.
Es werden **keine Logdateien auf dem ESP32 oder Mac** angelegt, keine Logs an
MQTT gesendet und keine Logdaten regelmäßig in NVS geschrieben.
NVS bleibt für die vorhandenen Einstellungen und ESPHome-Systemdaten vorgesehen.
Mac-Collector, Laborprofile und Paket-Trace-Komponente sind aus diesem
Quellstand entfernt; die historischen Versuche bleiben in der Git-Historie.

## Prüfung

Vor Abschluss: Hosttests mit Sanitizern für Befehlsgruppen, Messwert-Rückstau,
Zeitbudgets und Wiederherstellung. Ein Test der echten Wiederherstellungsroutine
prüft, dass gesunder Betrieb keine Logzeilen erzeugt und die Schutzbedingungen
auch ohne Entwicklungsinstrumentierung gelten. ESPHome-Konfiguration,
ESP32-Build, JSON-Grenzen und das Fehlen der Trace-Symbole im Binärbild prüfen.
Builddateien werden mit Quellencommit, SDK-Versionen und Prüfsummen zugeordnet.
Ein Hardwaretest steht aus.

## Lokale Ergebnisse

- Alle Hosttests bestehen mit ASan/UBSan, einschließlich der echten
  Befehls-/Worker-Routine für wiederholte 3-/8-Geräte-Gruppen, Neutralwerte,
  Revisions-/Generationswechsel, Fehler und Alter sowie des MQTT-Publishers
  mit acht Steckdosen und Rückstau. JavaScript-Syntaxprüfung erfolgreich.
- Die echte Wiederherstellungsroutine bleibt über einen simulierten Tag
  gesunden Betriebs ohne Logausgabe oder Adapterreset. Alle einzelnen Sperren,
  Kommunikationspfade, Fehlergrenzen, verzögertes Einschalten und 15-Minuten-Abstand
  bestehen. Die Zeitbudget-/Sockettests und der JSON-Größentest bestehen.
- Beide ESPHome-Profile validiert. ESPHome 2026.10.1 / ESP-IDF 5.5.6 kompiliert
  erfolgreich für `esp32-4mb-v1`. Statischer RAM 51.540 Bytes (28,5 %),
  Flashbelegung 1.242.831 Bytes (67,7 %). Gegenüber 0.1.20-dev sind das
  1.080 Bytes weniger statischer RAM und 10.380 Bytes weniger Flashbelegung.
- Im tatsächlichen ELF/Binärbild sind MQTT-Worker, HTTP-Zeitbudget und
  Wiederherstellung vorhanden. Entwicklungsdiagnose, Ereignisring-/Trace-Funktionen,
  Diagnose-URL und Erfolgs-HTTP-Logtext fehlen; der HTTP-Fehlerlogtext bleibt.
  Generierte Quellen enthalten keine alte Diagnose-/Paket-Trace-Komponente.
- OTA-Datei 1.242.944 Bytes, SHA-256
  `029b331413453e7c43604d71c07cddeadb1478998c156943c596c0d96bc07d2a`.
  Factory-Datei 1.308.480 Bytes, SHA-256
  `c0c5cf018adf3b034da00e6596a10d7eae8bdf88332d75e3144d574272b18630`.

Keine Geräteinstallation, kein Netzwerk-/Thermostateingriff und kein neuer
Beobachter. Kein Release-Tag, Stable-Manifest oder Merge. Vor öffentlicher
Freigabe sind Geräteprüfung und Veröffentlichung gesondert erforderlich.
