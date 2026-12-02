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
