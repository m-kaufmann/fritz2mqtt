# Stabilitätsprüfung und Korrekturplan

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
