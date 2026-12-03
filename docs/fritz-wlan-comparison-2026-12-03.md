# Erreichbarkeit nach WLAN-/Standortwechsel – 03.12.2026

Der Betreiber hat das Testgerät selbst vom bisherigen Mesh-WLAN in das direkte
FRITZ!Box-WLAN aufgenommen. Zusätzlich wechselten Standort und Versorgung:
USB-Steckernetzteil, im FRITZ!Box-Zimmer. Der Agent änderte keine Firmware,
Gerätekonfiguration oder Einstellungen an Mesh, Router oder Access Points.

## Vergleichsmethode

Gleiche installierte Firmware 0.1.20-dev, gleicher Mac-Ethernet-Messweg,
unverändertes Beobachterprogramm. Netzwerkaufzeichnung ohne UART. Gleiche
Grenzen: Ping 1 s, TCP 2 s, HTTP 4 s; identische Abfrageintervalle. Die Tabelle
vergleicht je 15 Minuten, gestern ab Loggerstart und heute ab Beginn der neuen
Messung. Heute beginnt das Fenster etwa vier Minuten nach dem Geräte-Neustart.

| Prüfung | Mesh, 02.12. | Neuer Aufbau, 03.12. |
| --- | ---: | ---: |
| Ping | 86/180 (47,8 %) | 161/180 (89,4 %) |
| TCP-Verbindung, Port 80 | 40/90 (44,4 %) | 83/90 (92,2 %) |
| Status-HTTP | 27/90 (30,0 %) | 73/90 (81,1 %) |
| Diagnose-HTTP | 61/180 (33,9 %) | 137/180 (76,1 %) |

Neues Fenster: 2026-12-03T19:14:06.176941+00:00 bis 2026-12-03T19:29:06.176941+00:00 (UTC).
Die LAN-Referenz antwortet in beiden Fenstern auf sämtliche Ping-/TCP-Proben.
Erfolgsquoten gelten für diese Prüfgrenzen, nicht als prozentuale Langzeit-Uptime.

Als Kontrolle wurde zusätzlich die gestrige Laufzeitphase von ungefähr vier
bis 19 Minuten nach Start ausgewertet. Dort gelangen 25/90 (27,8 %) TCP-Proben
und 32/180 (17,8 %) Diagnose-HTTP-Abrufe. Die Richtung der
Verbesserung hängt damit nicht vom Einbeziehen des gestrigen Startvorgangs ab.

## Gerätezustand und Einordnung

Native FRITZ!Box-Abfragen: Zähler 8 → 22, Fehler 0 → 0.
Bootkennungen: 1, MQTT-Verbindungsgenerationen: [1, 2, 3];
MQTT-getrennte Statusproben: 2, automatische Wiederherstellungen: 0.
RSSI -55 bis -51 dBm, größte Hauptloop-Lücke 47 ms.
Collector-Fehler: 0; größte Heartbeat-Lücke 5.010 s.

Der neue Aufbau ist im beobachteten Fenster besser erreichbar. Die weiterhin
vorhandenen Fehler widerlegen jedoch eine vollständige Behebung durch den
Wechsel. Da WLAN, Standort und Versorgung zusammen geändert wurden, ist die
Verbesserung nicht eindeutig einem einzelnen Einfluss zuzuordnen. Insbesondere
ist damit keine konkrete Mesh-Funktion als Ursache bewiesen.
Die begrenzte Netzwerkaufzeichnung läuft weiter; Rohdaten und persönliche
Kennungen bleiben lokal im ignorierten Oxolon-Logverzeichnis.

Kein Geräteupdate, kein Stable-Angebot, kein Merge.
