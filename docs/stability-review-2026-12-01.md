# Zweite Stabilitätsanalyse – 01.12.2026

Geprüfter Firmwarestand: Release 0.1.19, Commit
`0301d947e95f419638ea946b989b17fbcfbdf6b1`, ESPHome 2026.10.1 und ESP-IDF
5.5.6. Diese Analyse ergänzt die [erste Prüfung](stability-review-2026-11-29.md).
Sie ändert weder Firmware noch Stable-Angebot. PR #7 bleibt offen.

## Ergebnis und Einordnung des realen Ausfalls

Die bisherigen Korrekturen beseitigen mehrere Fehler, stellen aber keine
vollständige Netzwerküberwachung und Wiederherstellung her. Das ist bei dem
jetzt beobachteten Fehlerbild eine wesentliche Lücke.

Das separate Testgerät antwortete zunächst auf nur einen von fünf Pings;
der TCP-Verbindungsaufbau zur Webseite scheiterte. Später kamen neun von zehn
Pings an. HTTP antwortete wechselnd nach ungefähr 0,2, 7,7 und 11,1 Sekunden.
Die Vergleichsgegenstelle im LAN antwortete ohne Paketverlust unter einer
Millisekunde. Als die Statusabfrage gelang, zeigte sie:

- 0.1.19, über 49 Stunden kontinuierliche Laufzeit;
- Hauptloop zuletzt vor 12–19 ms durchlaufen, bisher größte Pause 78 ms;
- letzte HTTP-Transaktion: TCP-Verbindungsfehler nach rund acht Sekunden;
- keine frischen Gerätedaten, 69 HTTP-Fehler, 31 mehr als am Vortag;
- WLAN-Signal zuletzt etwa −40 dBm; letztes WLAN-Trennereignis über 18 Stunden alt;
- gleichbleibende WLAN-/IP-Zähler während zweier Statusabfragen;
- das Liveprotokoll lieferte während 40 Sekunden Lebenszeichen, keine neue Logzeile.

Damit ist ein Neustart in diesem Zeitraum ausgeschlossen. Ein niedriger
Hauptloop-Abstand beweist aber keine funktionierende Funk-/IP-Kommunikation.
Die Ping-Verluste lassen sich nicht allein mit dem FRITZ!Box-HTTP-Worker oder
einem belegten Webserver erklären. Eine konkrete Treiber-, AP-, Funk- oder
Hardwareursache ist weiterhin nicht bewiesen.

## 1. Keine Wiederherstellung bei scheinbar verbundenem WLAN – hohe Priorität

`wifi_loop_()` in `gateway_web.cpp` übernimmt ausschließlich
`wifi->is_connected()` in `network_ready_`. Nur dessen Wechsel von false nach
true löst den neuen Wiederanlauf aus. `network_event_()` zählt Treiberereignisse,
löst selbst aber keine Wiederherstellung aus.

Bleibt die WLAN-Assoziation trotz gestörtem Datenverkehr bestehen, bleiben auch
`network_ready_` und diese Erkennung unverändert. Das AP-Fallback von ESPHome
hängt ebenfalls vom Verbindungszustand ab. `reboot_timeout: 0s` deaktiviert
zusätzlich den üblichen WLAN-Neustart nach langer Trennung. Dieser würde einen
weiterhin als verbunden geltenden Zustand ohnehin nicht erkennen.

HTTP-Fehler erhöhen nur die Wartezeit von 60 bis auf 900 Sekunden. Damit
erhält man weniger neue Informationen, aber keine Reparatur des Netzwerkwegs.
Ein wartender Geräteauftrag verfällt bereits nach 180 Sekunden. Der
WLAN-Wiederkehr-Fix von 0.1.19 greift ohne Verbindungswechsel nicht.

**Korrekturziel:** Anwendungsdatenverkehr und WLAN-Assoziation getrennt
überwachen. Letzte tatsächliche MQTT-Eingänge/PUBACKs und Transporterfolge
erfassen, zusätzlich eine begrenzte LAN-Erreichbarkeitsprüfung vorsehen.
Ein FRITZ!Box-Anmelde-/Rechtefehler darf keinen Adapterneustart auslösen.
Wiederherstellung stufenweise und mit Mindestabstand durchführen; AP-Einrichtung,
Scan, OTA und aktive Schreibversuche berücksichtigen. Keine unklaren
Schreibbefehle erneut ausführen. Echte AVM-Sperrzeiten erhalten.

## 2. WLAN-Energiesparen aktiv – plausibler Einfluss, kein Ursachenbeweis

Im YAML fehlt eine ausdrückliche Einstellung. Der tatsächlich generierte
Release-Code enthält:

```cpp
wifi_wificomponent_id->set_power_save_mode(wifi::WIFI_POWER_SAVE_LIGHT);
```

ESPHome nennt LIGHT als ESP32-Standard und weist auf mögliche geringere
Verbindungszuverlässigkeit durch Energiesparen hin. Espressif beschreibt die
zusätzliche Empfangslatenz bei Modem-Sleep. Der gute RSSI-Wert widerlegt solche
Effekte nicht, beweist sie aber auch nicht.

**Erster isolierter Vergleich:** Für das netzversorgte Gateway explizit
`power_save_mode: NONE` setzen. Sonstige Funkparameter und Roaming zunächst
beibehalten, damit der Vergleich eine Aussage erlaubt. Vor einer allgemeinen
Ursachenaussage Paketverlust, HTTP-Laufzeiten und Ereigniszähler über mindestens
den bisherigen Ausfallzeitraum vergleichen.

Quellen: [ESPHome WLAN](https://esphome.io/components/wifi/#power-save-mode),
[Espressif WLAN-Energiesparen](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-guides/wifi.html#esp32-wi-fi-power-saving-mode).

## 3. MQTT-Aufrufe können den Hauptloop blockieren – reproduziert

`mqtt_loop_()` wird unmittelbar aus dem Hauptloop aufgerufen. Es führt
`esp_mqtt_client_subscribe`, `esp_mqtt_client_enqueue` sowie bei einer
Konfigurationsänderung `stop`/`destroy` aus.

Die SDK-API nimmt eine rekursive Sperre mit `portMAX_DELAY`. Auch die
MQTT-Task hält diese Sperre bei Netzwerkoperationen. `enqueue` vermeidet den
direkten Versand im aufrufenden Thread, garantiert aber keine sofortige
Rückkehr bei belegter API-Sperre. Der konfigurierte Netzwerk-Timeout von
1500 ms begrenzt das Warten auf diese Sperre nicht. `stop` wartet zusätzlich
ohne Zeitgrenze auf das Ende der Task.

Die Produktionsfunktion `mqtt_publish_state_()` wurde gemeinsam mit der
originalen SDK-Funktion `esp_mqtt_client_enqueue()` kompiliert. Eine kontrolliert
für 200 ms gehaltene API-Sperre blockierte den Aufrufer entsprechend. Das
ist ein isolierter Nachweis der Blockierbarkeit, keine Messung einer
200-ms-SDK-Netzwerkstörung auf dem ESP.

**Korrekturziel:** Sämtliche MQTT-Clientoperationen einschließlich Einrichtung,
Abonnements und Beenden einer eigenen Task zuordnen. Der Hauptloop übergibt
begrenzte Nachrichten/Snapshots ohne Warten auf Netzwerk- oder SDK-Sperren.
Callbacks nur für kurze Zustandsübergaben verwenden. Revision und
Clientgeneration beim Wechsel erhalten; alten Clients keine wartenden
Schreibbefehle zuordnen.

Der bisher beobachtete Hauptloop-Maximalwert von 78 ms ist ausdrücklich kein
Nachweis, dass diese Blockierung den aktuellen Ausfall ausgelöst hat.

## 4. HTTP-Gesamtlimit beginnt zu spät – reproduziert

`http_()` ruft zunächst `esp_http_client_open()` auf und startet erst danach
den Socket-Abbruchtimer. Die SDK-Funktion stellt jedoch nicht nur die
Verbindung her: Sie sendet bereits die Anfragezeile und Header.

Der originale SDK-Code wiederholt dabei Teil-Schreibvorgänge mit jeweils
dem eingestellten Socket-Timeout. Die unveränderten Funktionen `open()` und
`request_send()` wurden mit einem kontrollierten Transport kompiliert:
Vier erfolgreiche Teilübertragungen mit je sieben Sekunden ergeben 28
Sekunden, bevor der Gateway-Timer überhaupt gestartet wird. Der anschließende
Elapsed-Check erkennt die Überschreitung erst nach Rückkehr aus `open()`.

**Korrekturziel:** Ein gemeinsames absolutes Budget schon vor der Verbindung
festlegen und den Abbruch unmittelbar nach dem Verbinden vor dem Header-Versand
aktivieren, oder den Transport in begrenzten, nicht blockierenden Schritten
führen. Interne SDK-Close-Pfade und Timer-Rennen beim Wiederverwenden eines
Dateideskriptors müssen dabei abgesichert bleiben. Einen Timer einfach früher
zu starten, ohne diese Besitzverhältnisse zu klären, wäre keine sichere Lösung.
Die native HTTPS-Manifestabfrage ist ebenfalls auf wiederholte Teil-Lesevorgänge
und ein zuverlässig endendes Gesamtbudget zu prüfen.

## 5. MQTT-Messwerte können bei Rückstau dauerhaft benachteiligt werden – reproduziert

Wenn ein Teil einer Messwertgruppe nicht in die Outbox passt, bleibt
`mqtt_last_observation_` unverändert. Der nächste Versuch beginnt wieder beim
ersten Gerät und ersten Topic, auch wenn diese bereits erfolgreich angenommen
wurden. Bei langsam frei werdender Outbox können immer wieder die ersten
Topics nachgelegt werden; spätere Werte gelangen nicht hinein.

Mit der Produktionsfunktion, zwei Thermostaten und kontrolliert drei freien
Nachrichtenplätzen wurde nach jeder Runde ein Platz freigegeben. Auch nach
30 Runden wurde das letzte Batterie-Topic nicht übertragen. Der begrenzte
Testpuffer bildet Rückstau ab, nicht die tatsächliche 8192-Byte-Outboxgröße.

**Korrekturziel:** Ausstehenden Messwertfortschritt je Topic oder einen
fairen Cursor verwalten. Bereits angenommene Werte nicht innerhalb derselben
Beobachtung erneut anstellen. Neuere Messwerte ersetzen ältere wartende Werte;
veraltete Beobachtungen verwerfen. Befehls- und Messwertpuffer getrennt halten.
Das ist ein zusätzlicher Zuverlässigkeitsfehler und erklärt allein keinen
ICMP-Paketverlust.

## Weitere Prüfresultate und Diagnosegrenzen

- Die AHA-HTTP-Funktion schließt und bereinigt auf ihren normalen Rückwegen
  den Client. Ein weiterer kontinuierlicher Socketverlust ist dort nicht
  nachgewiesen. Der frühere OTA-Nicht-200-Pfad ist korrigiert.
- JSON-Speicherung, begrenzte XML-Auswertung, Befehlsgruppen, Revisionen,
  Neutralwert und unterlassene Schreibwiederholung bleiben durch die vorhandenen
  Tests abgedeckt. Kein neuer Fehler in diesen Regeln nachgewiesen.
- Die native HTTP-Server-Task verarbeitet Requests seriell. Langsame POST-Bodies
  und blockierende Antworten können andere Webanfragen verzögern. Das kann
  einen Web-Ausfall bei gesundem Hauptloop erklären, jedoch keinen Ping-Verlust.
  Ein früher Body-Größenabbruch im Plattformadapter und ein gemeinsames
  Empfangsbudget sind bei der Serverhärtung zu berücksichtigen.
- Freier Heap in `http.last` wird vor der Clientbereinigung gemessen. Ohne
  Heap-Minimum, größten freien Block und Messung nach Bereinigung lässt sich
  daraus kein Speicherleck ableiten. TLS-Prüftask und offene Webverbindungen
  beeinflussen den Wert zusätzlich.
- `mqtt_connected` ist ein Ereigniszustand. Es fehlt ein Zeitpunkt des letzten
  echten Brokerverkehrs; ein true-Wert allein beweist keine aktuelle Erreichbarkeit.
- Im Worker fehlen Phase, letzter Fortschritt und verbleibende Wartezeit als
  Diagnosefelder. Ein unveränderter HTTP-Zähler kann Backoff oder einen hängenden
  Aufruf bedeuten. Beide Fälle müssen unterscheidbar werden.

## Reproduktion und nächstes Änderungspaket

`tools/review_network_stability.py --idf <Pfad zum gebauten ESP-IDF 5.5.6>`
extrahiert die genannten Produktions-/SDK-Funktionen und kompiliert sie mit
kontrollierter lokaler IO unter ASan/UBSan. Es kontaktiert weder Gateway noch
Broker. Die drei Nachweise für Header-Budget, Messwertbenachteiligung und
MQTT-API-Sperre sind erfolgreich. Die vorhandenen Hosttests bestehen ebenfalls vollständig, einschließlich der
3-/8-Geräte-Gruppen, HTTP-Abbruchtests und JavaScript-Syntaxprüfung.

Empfohlene Reihenfolge:

1. Explizites NONE und aussagekräftige Laufzeit-/Netzwerkdiagnose als kleines
   Vergleichspaket vorbereiten. Keine weiteren Funkparameter gleichzeitig ändern.
2. MQTT-Client vollständig aus dem Hauptloop nehmen und Messwertfortschritt
   fair abarbeiten; Broker-Ausfall, Rückstau, Konfigurationswechsel und
   Wiederverbindung mit dem tatsächlichen Task-/Sperrmodell testen.
3. HTTP-Startphase und HTTPS-Prüfung mit einem durchgehenden Budget absichern.
4. Die begrenzte Wiederherstellung für dauerhaft gestörten Datenverkehr anhand
   dieser Diagnose entwickeln und gegen Fehlalarme testen. Ein pauschaler
   periodischer Neustart ist kein Ursachenbeweis.

Die Reproduktionstests zeigen Fehlerbedingungen, keine bereits erfolgte
Korrektur. Kein Geräteupload, keine Schaltung und keine neue Veröffentlichung
gehören zu dieser Analyse.
