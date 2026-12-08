# Ursachenexperiment – 02.12.2026

Im bestehenden offenen PR #7. Keine Stable-Veröffentlichung, keine Änderungen
am zweiten Gateway oder an Routern. Bisherige Rohdaten bleiben lokal erhalten.

Die bisherige Messung grenzt Anwendungshänger ein, identifiziert aber keinen
Auslöser. Alte Vergleiche ohne Roaming/Energiesparen haben die Ausfälle ebenfalls
gezeigt; diese Änderungen sind kein neuer Ursachenbeweis. ESPHome-Issue
[19890](https://github.com/esphome/esphome/issues/19890) beschreibt ein sehr
ähnliches Fehlerbild, enthält aber bisher weder Diagnose noch bestätigten Fix.

## Vorgehen und Auswertung

1. Minimalprofil `firmware/network-probe.yaml`: dieselbe SDK-Version, Hardware
   und gespeicherten WLAN-Profile; kein Gateway, MQTT, FRITZ!Box-Worker, SNTP oder
   HTTP-Update. Custom-NVS nur lesend. Gleiche Ping/TCP/HTTP-Prüfungen fortsetzen.
2. Metadatenzähler an vier tatsächlichen SDK-Grenzen: WLAN-Empfang an
   `esp_netif_receive`, Eingang im TCP/IP-Thread `ethernet_input`, Übergabe zum
   WLAN-Sender und nativer TxDone-Erfolg. Kein Paket wird verändert, kopierte
   Header maximal 74 Bytes, keine Nutzdaten, keine Ausgabe aus Callbacks.
3. Optionaler eng gefilterter Mac-Mitschnitt mit 54-Byte-Snapshots und 200
   Paketen. Dafür fehlen dem Agenten macOS-BPF-Administratorrechte; der
   vorbereitete Terminalbefehl wurde dem Betreiber mitgeteilt.
4. Bei reproduziertem Ausfall vergleichen: Treiberempfang vs. Stackeingang,
   Echo-Anfragen vs. erzeugte Antworten, Treiberfehler vs. TxDone-Erfolg.
   Empfangene ARP-Ansagen der eigenen IPv4-Adresse werden als Konfliktverdacht
   gezählt. Ein fehlender Zähleranstieg ist nur nach Linker-/Laufzeitprüfung
   des Hooks aussagekräftig. TxDone ist MAC-Übertragungsstatus, kein Nachweis
   einer bis zum Ziel zugestellten IP-Antwort.
5. Vergleich mindestens sechs Minuten, danach die gesicherte Entwicklungs-
   Firmware zurückspielen und die Gateway-Konfiguration vergleichen. Die
   Minimalfirmware wird nicht dauerhaft auf dem Gateway belassen.

Für die Rückprüfung A2 ist `firmware/network-trace.yaml` vorbereitet: vollständige
Entwicklungsfirmware mit denselben Paketpfadzählern, getrenntem Nur-Lese-Endpunkt
`/gateway/api/packet-path` und zusätzlichen TxDone-Zählern für Echo-Antworten.
Die normalen Gateway-API-Pfade bleiben dabei erhalten. Nur das Minimalprofil
spiegelt die drei vom Observer abgefragten Pfade auf die Probediagnose.

Der erste Minimalstart brauchte 41 Sekunden bis zur IP-Zuweisung. Erst danach
beginnt das Vergleichsfenster: vor der IP-Zuweisung sind empfangene Echo-Anfragen
ohne Antwort kein Nachweis eines Paketverarbeitungsfehlers. Eine einzelne
native ESPHome-Webantwort von 26.107 Bytes war in 0,183 s vollständig übertragen.

Ausfälle auch im Minimalprofil zeigen, dass der eigene Gateway-Anwendungscode
für das Fehlerbild nicht erforderlich ist. Ein fehlerfreies kurzes Fenster
beweist umgekehrt keine Ursache; dann ist ein längerer A/B/A-Vergleich nötig.
Ein Reset darf nicht als erfolgreiche Fehlerbehebung gewertet werden.

## Vorbereitung

Hosttests einschließlich ASan/UBSan-Headerparser erfolgreich. Das Minimalprofil
ist mit ESPHome 2026.10.1/ESP-IDF 5.5.6 gebaut (24,5 % statischer RAM,
44,2 % Flash). Drei tatsächlich verwendete Linker-Wrappers im ELF geprüft (Empfang,
Stackeingang und transmit_wrap; die unbenutzte transmit-Variante ist entfernt). Gerätevergleich und
anschließende Wiederherstellung stehen zu diesem Commit noch aus.

Auch das vollständige Traceprofil ist erfolgreich gebaut (29,2 % statischer
RAM, 68,6 % Flash). Die ursprüngliche Release-Konfiguration aktiviert das
Probe-Component nicht und bleibt unverändert. Paketmitschnitt: 200 Pakete,
13.832 Bytes, ausschließlich erwartete Geräte-MAC für die Gateway-IPv4;
kein Adresskonflikt im erfassten Fenster nachgewiesen. Der Mitschnitt umfasst
bewusst markierte Resets/Installation und muss anhand dieser Grenzen gelesen
werden, statt diese Lücken als spontane Ausfälle zu zählen.

## Minimalvergleich: Fehler ohne Gateway reproduziert

02.12.2026 20:37:23–20:46:24 UTC nach IP-Zuweisung: Referenz 108/108 Ping,
54/54 TCP erfolgreich. Minimalgerät 95/109 Ping, 46/54 TCP, 95/108 Diagnose-GET.
Der Empfängerzähler steigt bei jedem Ping auch während verlorener Antworten;
Treiber- und Stackeingang stimmen überein. Nach IP-Zuweisung stehen 109
Echo-Anfragen genau 109 erzeugten Echo-Antworten gegenüber. Deren Übergabe an
den Sendetreiber meldet keinen direkten Fehler. Gleichzeitig steigen native
TxDone-Fehlschläge von 2 auf 104. Heap bleibt um 190 kB frei, Loop-Lücke 51 ms,
kein Neustart, keine ARP-Konfliktanzeige.

Im konkreten Ausfall 20:42:09–20:43:04 UTC kommen alle elf Echo-Anfragen im
Treiber und TCP/IP-Thread an und erzeugen elf Antworten. Die generischen
MAC-Sendefehler steigen dabei von 2 auf 43; der Mac meldet mehrere Ping-Timeouts.
Der erste Timeout (20:42:20) liegt vor dem Roam-Scan-Log (20:42:23).

Damit ist der Gateway-Anwendungscode für den Ausfall nicht erforderlich. Die
Fehlerstelle liegt nach der IP-Verarbeitung im WLAN-Sendepfad. Das identifiziert
noch nicht eindeutig Funkhardware, Versorgung, Treiber oder AP-Kompatibilität.
Insbesondere beweist ein TxDone-Fehler allein keine bestimmte Mesh-Funktion.
Ein gezielter Vergleich mit anderer AP-/Mesh-Konfiguration oder anderer
Funkgegenstelle muss den Auslöser bestimmen; nicht pauschal Router umstellen.

## Letzter clientseitiger Vergleich

Der Betreiber bestätigt Tenda-Mesh und ausschließlich USB-Strom vom Mac und
untersagt ausdrücklich Änderungen an seiner Netzwerkinfrastruktur. Dort wurden
keine Einstellungen verändert. Der WLAN-Name ist kein Herstellerbeleg.

`network-probe-bg.yaml` ändert nur den ESP32-Protokollmaskenwert von Standard 7
(b/g/n) auf 3 (b/g). Setzen vor dem Verbindungsaufbau, Rücklesen im Snapshot.
Keine AP-Änderung und kein zusätzliches Drehen an Sendeleistung oder Roaming.
Ein Erfolg allein würde zunächst den 802.11n-Pfad als Einfluss eingrenzen,
nicht automatisch eine bestimmte Mesh-Funktion oder ein Bauteil beweisen.
Danach Rückkehr zum gesicherten ursprünglichen 0.1.20-dev-Artefakt.

Ergebnis b/g-Vergleich (20:56:01–20:59:27 UTC): Protokollmaske durchgehend als
3 zurückgelesen, identische Funkgegenstelle. Bereits nach rund zwei Minuten
kehren Ping-/HTTP-Ausfälle und native Sendefehler zurück; am Ende 104
TxDone-Fehlschläge, bei identischen Treiber-/Stack-Empfangszählern und weiter
erzeugten Echo-Antworten. Die Gegenstelle des Macs antwortet weiter durchgehend.
Der Vergleich endet deshalb mit positiv reproduziertem Fehler vor Ablauf
eines sonst vorgesehenen längeren fehlerfreien Fensters. Eine reine
802.11n-Erklärung ist damit widerlegt; ein weiterer N-Rückvergleich liefert
für diese notwendige Bedingung keinen Zusatznachweis und wird nicht installiert.

Auch die vollständige Trace-Firmware hatte zuvor bei 70 erzeugten
Echo-Antworten neun fehlgeschlagene Mac-Pings einschließlich der Startgrenze
und 89 native Sendefehler erfasst; Loop-Lücke maximal 79 ms. Die zusätzlichen
normalen Gateway-Prozesse erklären die grundsätzliche Störung also nicht.

**Nachgewiesen:** Empfang bis zum IP-Stack und Antworterzeugung funktionieren
in diesen Ausfallfenstern; Fehler treten im WLAN-Sendepfad danach auf, auch
ohne Gateway-Anwendung und ohne 802.11n. **Nicht nachgewiesen:** welches
Bauteil, welcher Treibermechanismus oder welches Gegenstellenverhalten den
nativen Sendefehler auslöst. Ein Softwarefix der Gateway-Annahmefunktion oder
ein bloß kürzerer Neustarttimer kann diesen Ursachenbeweis nicht ersetzen.

Die zusätzlich versuchte Klassifikation des privaten TxDone-Datenzeigers als
Ethernet ist auf diesem SDK nicht bestätigt (auch bei erfolgreichen Echos
bleiben die Teilzähler null). Diese Teilzähler werden entfernt und nicht zur
Ursachenaussage herangezogen. Generische native TxDone-Erfolgs-/Fehlerzähler
sowie die davor liegenden echten Ethernet-/IP-Zähler bleiben verwertbar.

## Wiederherstellung am 02.12.2026

Nach dem b/g-Fehlernachweis wurde der Vergleich beendet und das exakte
ursprüngliche 0.1.20-dev-Artefakt aus Quellstand `fd4b446` im bestätigten aktiven
Anwendungsslot wiederhergestellt. Esptool bestätigte den Flash-Hash. Die
Geräte-MAC wurde vor jedem Schreiben geprüft. Bootloader, Partitionstabelle
und Custom-NVS wurden nicht überschrieben; keine zusätzlichen Stellbefehle.

Runtime 0.1.20-dev seriell und über die Firmware-API bestätigt. Die maskierte
Konfiguration war vollständig identisch zum Stand vor den Experimenten
(Revision 12), FRITZ!Box-Daten frisch, MQTT verbunden, keine wartenden Aufträge.
Der anschließend um 22:02:12 Uhr MEZ verschwundene USB-Adapter gehört zum vom
Betreiber bestätigten Abziehen des USB-Kabels und Wechsel auf externe Versorgung;
das ist kein Nachweis eines spontanen USB- oder Gerätefehlers. Logger und
Wachhalteprozess wurden beim ausdrücklichen Pausenwunsch sauber beendet.

Hosttests und normaler Firmware-Build des letzten Codecommits bestehen auch in
[GitHub Actions](https://github.com/m-kaufmann/fritz2mqtt/actions/runs/46968572166).
Rohlogs und Mitschnitt bleiben ausschließlich lokal im ignorierten
Oxolon-Logverzeichnis. Infrastruktur unverändert, keine Änderung am zweiten
Gateway, kein Stable-Angebot und kein Merge.
