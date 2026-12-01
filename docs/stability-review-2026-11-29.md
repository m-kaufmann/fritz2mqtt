# Stabilitätsprüfung und Korrekturplan

Ergänzung nach dem erneuten Ausfall unter 0.1.19:
[Zweite Stabilitätsanalyse vom 01.12.2026](stability-review-2026-12-01.md).

Basis ist Stable 0.1.18. Die Prüfung vom 29.11.2026 umfasst Gateway,
eingebundene ESPHome-Komponenten und lokale Reproduktionen.

## Nachgewiesene Befunde

- JSON wird vom ESPHome-Helfer ab 5120 Bytes abgeschnitten. Acht Geräte
  erzeugen nach Befehlen 5754 Bytes Status. Auch zulässige größere
  Konfigurationen können abgeschnitten in NVS landen.
- Transport-Backoff bleibt nach WLAN-Wiederkehr bis 900 Sekunden aktiv.
  Wartende Aufträge laufen nach 180 Sekunden ab.
- SDK-Leseaufrufe können den vorgesehenen 20-Sekunden-Gesamtrahmen überschreiten.
  Vier Headerfragmente mit sieben Sekunden Abstand ergaben 28 Sekunden.
- Fehlgeschlagene MQTT-Abonnements werden nicht wiederholt. Abgelehnte
  SUBACKs werden als erfolgreiche Bestätigungen gezählt.
- Der eingebundene OTA-Download schließt den HTTP-Container bei
  HTTP-Fehlerstatus nicht. Wiederholte Fehler verlieren Ressourcen.
- Der eigene WLAN-Scan ist ohne verbundene Station gesperrt.

Diese Befunde beweisen noch nicht die Ursache aller TCP-Aussetzer des Testgeräts.

## Umsetzung und Prüfung

Eigene größenbegrenzte JSON-Ausgabe mit vollständiger Speicherung und
Rückprüfung. Transport-Backoff von Anmelde-/AVM-Sperrzeiten trennen.
Gesamtlaufzeitbegrenzung für native HTTP-Aufrufe herstellen.
Abonnements je Topic bestätigen und gezielt wiederholen.
OTA-Fehlerpfad schließen und Scan im AP ermöglichen.

Die vorhandenen Hosttests und die Reproduktionen erweitern, anschließend
ESP32-Firmware kompilieren. Ergebnisse und offene Hardwaretests hier
nachführen. Veröffentlichung und Hardwareinstallation folgen nach Freigabe.

## Umgesetzt in 0.1.19-dev

- Gateway-JSON nutzt vollständige ArduinoJson-Serialisierung mit expliziter
  64-KiB-Grenze. Konfigurationen werden vor dem Schreiben erneut dekodiert und
  validiert. Ein leerer Serialisierungsfehler wird als HTTP-Fehler gemeldet.
- WLAN-Wiederkehr setzt ausschließlich normale Transport-Wartezeiten zurück.
  Explizite AVM-/Anmeldesperrzeiten bleiben geschützt.
- Ein ESP-Timer beendet nach dem verbleibenden Gesamtbudget den verbundenen
  HTTP-Socket per shutdown. Der Worker wartet vor dem Freigeben des Clients auf
  das Ende des Timer-Callbacks. Es erfolgt keine automatische Schreibwiederholung.
- MQTT bestätigt Abonnements anhand der Message-ID und des SUBACK-Ergebnisses.
  Ausbleibende/abgelehnte Bestätigungen werden nach zehn Sekunden erneut versucht.
  Pro Hauptschleifendurchlauf wird höchstens ein Abonnement angefordert.
- Der WLAN-Scan erlaubt jetzt auch den Betrieb ohne verbundene Station.
- Die HTTP-Komponente von ESPHome 2026.10.1 ist mit Lizenz im Quellbaum enthalten.
  Ihre einzige fachliche Änderung schließt den Container beim OTA-HTTP-Fehler.

## Lokale Ergebnisse

Die ursprünglichen JSON-Reproduktionen liefern jetzt vollständige Dokumente:
acht Geräte nach Befehlen 5754/5754 Bytes, große Konfigurationen 5180/5180
bzw. 5284/5284 Bytes. Alle sind wieder als JSON lesbar.
Ein zusätzlicher Test prüft acht größere Geräte und explizite Größenablehnung.

Die Hosttests bestehen mit Address-/UndefinedBehaviorSanitizer, einschließlich
Transport-Wiederkehr, erhaltener Anmeldesperre, fehlgeschlagener und veralteter
MQTT-Bestätigung, Timer-Abbruch eines blockierten Socket-Reads, rechtzeitig
gestopptem Timer und wiederholten fehlgeschlagenen OTA-Antworten ohne Handleverlust.
Die vorhandenen 3-/8-Geräte-Gruppentests bestehen weiter.

Der lokale ESP32-Build mit ESPHome 2026.10.1 für 0.1.19-dev ist erfolgreich.
Hardwareprüfungen von WLAN-Ausfall/Wiederkehr, AP-Scan, langsamer FRITZ!Box und
OTA-Abbruch auf dem ESP stehen noch aus. Die vollständigen früheren Aussetzer
sind weiterhin nicht allein durch diese Codeprüfung erklärt.

## Freigabe zur Stable-Veröffentlichung

Am 29.11.2026 hat der Betreiber die Veröffentlichung als 0.1.19 im Stable-Kanal
ausdrücklich beauftragt. Der PR bleibt bis zu seinem Gerätetest offen.
Die Veröffentlichung ersetzt die oben genannten noch offenen Hardwaretests
nicht. Tag und Release werden dem geprüften Aufgabenbranch zugeordnet;
ein Merge nach main ist vor dem Test nicht freigegeben.
