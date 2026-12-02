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
