# Entwicklungsdiagnose ab 0.1.20-dev

**Historischer Entwicklungsstand:** Diese Instrumentierung gehörte zu
0.1.20-dev (Commit `fd4b446`). Ab 0.1.21-dev sind Ereignisring, Diagnose-Endpunkt,
periodische Ausgabe und Mac-Beobachter entfernt. Der damalige Beobachter wurde
am 03.12.2026 beendet; es ist kein automatischer Start eingerichtet.
Für die neue Firmware gilt [Betriebslogging](operating-firmware-2026-12-07.md).
Die folgenden Angaben dokumentieren ausschließlich den früheren Versuch.

Die numerische Diagnose enthält keine Passwörter, Session-IDs, URLs oder
MQTT-Payloads. GET `/gateway/api/diagnostics` liefert einen aktuellen Snapshot
und die letzten 64 Ereignisse. Eine neue zufällige `boot`-Kennung trennt Starts;
`uptime_ms` ist 64 Bit. Phasen-/Ereigniszeitpunkte in Millisekunden sind 32 Bit
und werden über Differenzen ausgewertet.

## Felder

- `main_age_ms`, `main_max_gap_ms`: Hauptloop-Fortschritt.
- `aha_phase`: 0 wartend, 1 Konfiguration/Start, 2 Poll, 3 Geräteauftrag,
  4 LAN-Probe. `aha_progress_ms` ist der letzte Phasen-/Zyklusfortschritt.
- `http_phase`: 0 inaktiv, 1 Verbindung, 2 Anfrageheader, 3 Antwortheader,
  4 Antwortdaten. `http_started_ms`, `backoff_ms`, `backoff_protected`.
- `mqtt_phase`: 0 wartend, 1 MQTT-Owner aktiv. `mqtt_progress_ms` ist sein
  letzter abgeschlossener Durchlauf; `mqtt_rx_ms`/`mqtt_ack_ms` belegen echten
  Brokerverkehr. Dazu Generation, Outbox-Bytes und wartende Messwertanzahl.
- `heap_free`, `heap_min`, `heap_largest`, `heap_after_http`: verfügbarer Heap,
  Minimum, größter 8-Bit-Block und Messung nach HTTP-Clientbereinigung.
  `aha_stack_free`/`mqtt_stack_free` sind die freien Stackreserven gemäß ESP-IDF
  (Bytes auf diesem ESP32-Build).
- Aktuelle Assoziation, Netzwerkbereitschaft, Energiesparmodus, RSSI und Kanal.
- Transportfehlerfolge, letzter Transporterfolg und Webrequest, LAN-Probe und
  Zahl der automatischen Wiederherstellungen. Probe: 1 erfolgreich, 2 fehlgeschlagen,
  3 nicht verfügbar; Ziel ist ausschließlich Port 80 des DHCP-LAN-Gateways.
- Ereignisse mit Sequenz und Zeitpunkt: Subsystem 1 WLAN (IDF-Ereignisnummer),
  2 IP (IDF-Ereignisnummer), 3 HTTP (1 Erfolg, 2 Fehler, 5 Backoff/Sekunden),
  4 Probe/Wiederherstellung (1/2 Probe, 3 Wiederherstellung), 5 native MQTT-Ereignisse.

UART liefert alle fünf Sekunden eine kompakte `gateway_diag`-Zeile und bis zu
drei historische `gateway_event`-Zeilen (maximal drei). Der Ring wird
unter einer kurzen Critical Section kopiert; Ausgabe erfolgt erst danach.
Bei Überlauf wird die Zahl ausgelassener Ereignisse gemeldet. Kein regelmäßiges
Schreiben der Diagnose in NVS.

## Wiederherstellung

WLAN-Energiesparen ist explizit NONE. Der Adapter wird erst nach mindestens
fünf Minuten ohne nachgewiesenen Transport-/Broker-/Webfortschritt und jeweils
mindestens drei AHA-Transportfehlern und erfolglosen LAN-Proben neu verbunden.
Die LAN-Probe läuft höchstens einmal pro Minute mit 500 ms Verbindungsbudget.
OTA/Updateprüfung, AP, Scan, Roaming, aktive Aufträge/HTTP und echte Anmeldesperren
sperren die Aktion. Mindestens 15 Minuten Abstand zwischen Wiederherstellungen.
Es gibt keinen pauschalen periodischen Geräte-Neustart. Wartende Aufträge
behalten Alters-/Revisionsregeln; unklare Schreibversuche werden nicht wiederholt.
Ein erreichbares Gateway oder weiter laufender MQTT-Verkehr verhindert damit
bewusst einen Adapterreset allein wegen eines FRITZ!Box-Problems.

## Mac-Beobachter

`tools/observe_gateway.py` führt ausschließlich GET-/ICMP-/TCP-Leseprüfungen
und optional serielle Aufzeichnung aus. Ein explizites macOS-Interface bindet
alle Netzwerkprüfungen an denselben Weg. Keine zusätzliche Geräteabfrage an
FRITZ!Box, keine MQTT-Veröffentlichung, keine Konfigurations- oder OTA-Aufträge.
Timeouts der einzelnen Prüfschleifen blockieren die anderen Prüfungen nicht.

Beispiel mit Dokumentationsadressen, echten Port/IP-Pfad lokal einsetzen:

```sh
python3 tools/observe_gateway.py --gateway 192.0.2.59 --reference 192.0.2.1 \
  --interface en0 --serial /dev/cu.usbserial-EXAMPLE \
  --output /ABSOLUTER/PFAD/ZUM/OXOLON-REPO/logs/fritz2mqtt-59
```

Python 3.9+, curl und für UART `pyserial==3.5`. Ohne `--serial` nur Netzwerk.
`--duration 30` begrenzt einen Probelauf. Ohne Laufzeit bis SIGINT/SIGTERM.
Beim Öffnen des seriellen Ports werden DTR/RTS inaktiv angefordert; ein
Hardware-/Treiber-Reset beim Öffnen kann trotzdem nicht ausgeschlossen werden.
`serial_open` und Bootprotokoll machen diesen Eingriff zuordenbar.

Alle Datensätze erhalten UTC- und monotone Mac-Zeit. Ein zusätzlicher
Observer-Heartbeat erfasst Zeitlücken und freien Plattenplatz, sodass Mac-Sleep
oder ein ausgefallener Beobachter erkennbar bleiben. `caffeinate -i` kann den
Leerlauf-Ruhezustand während der Beobachtung verhindern.

Standard: **zehn Dateien mit je höchstens 10 MiB**, zusammen maximal 100 MiB
für `observer*.jsonl`. Rotation ersetzt den ältesten Teil. Auch nach Neustart
oder verkleinerten Grenzen werden die Limits eingehalten. Verzeichnis 0700,
Dateien 0600, ein exklusiver Lock verhindert doppelte Schreiber. Bekannte
Passwort-/Sessionfelder werden ausgefiltert. Rohlogs enthalten weiterhin lokale
Netz-/Gerätekennungen und bleiben im ignorierten Oxolon-Verzeichnis `logs/`.
Vor einer Weitergabe sind sie zu prüfen; keine Rohlogs nach GitHub übernehmen.

Beenden: SIGTERM an die in `observer.pid` gespeicherte, vorher mit `ps`
verifizierte Prozessnummer. Nach sauberem Ende wird die PID-Datei entfernt.
