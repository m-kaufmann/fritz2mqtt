# Umsetzung 0.1.20-dev – Stabilität und dauerhafte Diagnose

Auftrag 02.12.2026: erkannte Fehler korrigieren, begrenzte lokale Logaufzeichnung
im Oxolon-Repository einrichten und Entwicklungsfirmware auf dem separaten
Testgerät prüfen. Keine Veröffentlichung im Stable-Kanal und kein Merge.

Der passende Entwurfs-PR #7 ist offen. Dieser Umbau führt ihn bewusst auf
seinem veröffentlichten 0.1.19-Stand (0301d94) und dem Analysecommit 639c2dd
fort; main bleibt bis zur Abnahme auf seinem bisherigen Stand.

## Arbeitspakete

- MQTT-Clientoperationen aus dem Hauptloop in eine eigene Task verlagern;
  Callbacks kurz halten, Revision/Generation prüfen, Messwerte fair puffern.
- HTTP-Zeitbudget vor dem Anfrageheader-Versand absichern, inklusive sicherem
  Timer-Abschluss vor interner SDK-Socketfreigabe. HTTPS-Prüfung mit absichern.
- WLAN-Energiesparen explizit deaktivieren. Zustandsereignisse, Worker-Phasen,
  Speicher-/Stackreserven und echten Kommunikationsfortschritt protokollieren.
- Wiederherstellung nur nach länger ausbleibendem Fortschritt und mehreren
  unabhängigen Transportfehlern; keine Wiederholung unklarer Schreibbefehle,
  keine Eingriffe während OTA/Einrichtung/aktivem Auftrag, feste Abstände.
- Mac-Beobachter: unabhängige ICMP/TCP/HTTP-Prüfungen über eine gewählte
  Schnittstelle, serielle Aufzeichnung, UTC/monotone Zeiten, begrenzte Dateien.
  Rohlogs ausschließlich lokal im ignorierten Oxolon-Verzeichnis logs/.

## Prüfung

Produktionsnahe Hosttests mit Sanitizern für Task-Entkopplung, Rückstau,
Revision/Generation, Header-Zeitbudget, Wiederherstellungsgrenzen und
Befehlsregeln. Lokale Collector-Tests für Timeout-Isolation, Rotation und
Redaktion. ESP32-Build, Konfiguration vor/nach Geräteupdate vergleichen,
Diagnose und laufende begrenzte Aufzeichnung prüfen. Ergebnisse nachführen.

## Implementierung und lokale Prüfung

MQTT-Task, Messwertpuffer, frühes HTTP-Budget, NONE, Diagnose und begrenzte
Wiederherstellung implementiert. Hosttests mit Sanitizern bestehen, einschließlich
3-/8-Geräte-Gruppen, Generationwechsel, acht Steckdosen mit Rückstau, Zeitbudget,
Wiederherstellungssperren und sieben Observer-Tests. Der erste ESP32-Build ist
erfolgreich. Der abschließende Build verwendet ESPHome 2026.10.1/ESP-IDF 5.5.6:
52.620 Bytes statischer RAM (29,1 %), 1.253.211 Bytes Flashbelegung (68,3 %).
Die OTA-Anwendungsdatei ist 1.253.328 Bytes groß. Auch der JSON-Größentest besteht.

Ein 25-Sekunden-Pilot mit Netzwerk und UART erzeugte 136 Datensätze/ca. 22 KiB.
Die LAN-Referenz antwortete, während das Testgerät nach Start fehlgeschlagene
WLAN-Assoziation meldete. Individuelle Kennungen bleiben ausschließlich in den
lokalen ignorierten Logs. Umfang und Grenzen der Diagnose stehen in
[development-logging.md](development-logging.md).

## Geräteprüfung und laufende Aufzeichnung

Quellstand `fd4b446cd820715773751172da16d19251031229`, Firmware **0.1.20-dev**.
Die [GitHub-Prüfung](https://github.com/m-kaufmann/fritz2mqtt/actions/runs/46956234240)
ist erfolgreich: Hosttests und ESP32-Build. SHA-256 der installierten OTA-Datei:

```text
f7caf72275372f86e16168dc4b3a0633794e7283028fd509d26c1b26a03dbc5b
```

Die MAC-Zuordnung des Testgeräts wurde vor dem Schreiben seriell überprüft.
Da der Netzwerkweg ausfiel, erfolgte die ausdrücklich erlaubte Installation
per USB ausschließlich in den zuvor bestätigten aktiven Anwendungsslot
`0x1d0000`. Schreibprüfung per Hash erfolgreich; Bootloader, Partitionstabelle
und NVS wurden nicht überschrieben. Nach Start meldet das Gerät 0.1.20-dev.
Die maskierten Konfigurationsantworten vor/nach dem Update sind identisch,
einschließlich Revision 12. Es wurden keine zusätzlichen Stellbefehle erzeugt.

Der Mac-Beobachter zeichnet seit dem Start der neuen Firmware am 02.12.2026,
19:53:49 UTC, seriell und über das Netzwerk auf. Seine Python-/pyserial-Laufzeit
liegt dauerhaft im lokalen Oxolon-Arbeitsbereich. Die rotierenden Rohlogs liegen
unter `logs/fritz2mqtt-59/`, sind von Git ausgeschlossen und auf zusammen
**100 MiB** begrenzt. Ein an den Logger gebundener `caffeinate`-Prozess verhindert
den Leerlauf-Ruhezustand des Macs. Mac-Neustart beendet die Aufzeichnung;
automatischer Start nach Anmeldung ist nicht eingerichtet.

### Befund bis 20:02:06 UTC – kein Stabilitätsnachweis

- Ein Boot während dieser Messung, kein Panic oder unerwarteter Neustart.
  Die beiden vorherigen POWERON-Meldungen gehören zum Öffnen des seriellen
  Ports bzw. zur dokumentierten Installation und sind getrennt zu betrachten.
- WLAN-Energiesparen wird tatsächlich als NONE gemeldet. Anfangs sind
  FRITZ!Box-Abfrage und MQTT erfolgreich; keine verworfenen Diagnosen.
- Trotzdem fallen erneut Netzwerkprüfungen aus. Der Mac erreicht seine
  LAN-Referenz durchgängig (100/100 Ping, 50/50 TCP), das Gateway nur teilweise
  (62/99 Ping, 32/50 TCP; Diagnose-HTTP 53/99). Manuelle Diagnose-GETs über
  Mac-Ethernet und Mac-WLAN bestätigen denselben Verbindungsfehler.
- Während der ersten eingehenden Verbindungsfehler zeigen UART und Ereignisse
  weiterlaufende FRITZ!Box-Abfragen und echten MQTT-Verkehr. Später fallen auch
  diese aus: HTTP-Verbindungszeitüberschreitungen und ausbleibende MQTT-PINGRESP.
  Ein Roaming-Scan wurde protokolliert; der zeitliche Zusammenhang allein
  beweist keine Ursache.
- Der Hauptloop und MQTT-Owner laufen auch im Ausfall weiter. Größte gemessene
  Loop-Lücke 65 ms; kleinster gemessener freier Heap 78.652 Bytes. Die erste
  HTTP-Diagnosen melden freie Stackreserven von mindestens
  7.388/5.808 Bytes für HTTP-/MQTT-Worker. Kein Nachweis einer Heap-Erschöpfung.
- Die begrenzte Adapter-Wiederherstellung hat bis zu diesem Zeitpunkt nicht
  ausgelöst. Fortlaufende Aufzeichnung soll ihre echten Auslösebedingungen und
  das Ergebnis erfassen. Ein gezielter Live-Ausfall-/OTA-Abbruchtest wurde
  nicht durchgeführt; Schutzregeln sind bisher durch Hosttests abgedeckt.

Bis 20:04:46 UTC kehren einzelne HTTP-Antworten und eine MQTT-Verbindung ohne
Adapterreset zurück, fallen anschließend aber wieder aus. Die freien
Heapwerte steigen zwischenzeitlich wieder an. Damit liegt bisher weder ein
dauerhafter Taskstillstand noch eine durchgehend ruhende Verbindung vor;
gelegentlicher echter Fortschritt verhindert den absichtlich konservativen
Adapterreset. Das Verhalten wird weiter aufgezeichnet.

Die erkannten Softwarefehler sind korrigiert und lokal geprüft. Die Ursache
der wiederkehrenden Netzwerkausfälle ist weiterhin offen. Gesunde Tasks oder
ein gemeldeter WLAN-Verbindungszustand beweisen keinen funktionierenden
Datenpfad. Weitere Eingriffe müssen sich auf diese gemeinsamen Messdaten
stützen; ein weiterer Firmwarewechsel allein wäre kein Ursachenbeweis.

**Kein Stable-Angebot, kein Release-Tag, kein Merge.** Stable bleibt 0.1.19;
der vorhandene Entwurfs-PR #7 bleibt offen.
