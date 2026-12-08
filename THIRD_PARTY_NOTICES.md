# Fremdkomponenten und Lizenzstand

Die Quellfassung enthält eigene Gateway-Komponenten und Testadapter. Die Firmwaredownloads enthalten zusätzlich das Inventar und die ursprünglichen Lizenz-/Copyrighttexte aus dem tatsächlich aufgelösten Build. Maßgeblich sind `build.json`, `dependencies.lock`, `licenses.tar.gz` und `corresponding-sources.tar.gz` des jeweiligen Releases. Diese Übersicht ersetzt die dort enthaltenen Einzeltexte nicht.

| Bestandteil | Lizenzgrundlage / Rolle |
|---|---|
| ESPHome 2026.10.1 | Runtime/C++ GPLv3; Python und übrige Teile MIT. https://github.com/esphome/esphome/blob/2026.10.1/LICENSE |
| ESP-IDF 5.5.6 | Überwiegend Apache-2.0 mit eigenen Drittkomponenten. Tatsächlich aufgelöste Version und Komponenten stehen im Release. https://github.com/espressif/esp-idf/blob/master/docs/en/COPYRIGHT.rst |
| espressif/expat 2.9.0 | Expat/MIT; XML-Parser. https://github.com/libexpat/libexpat/blob/R_2_9_0/expat/COPYING |
| Mbed TLS, MQTT, FreeRTOS und Web-/JSON-Abhängigkeiten | Bestandteil bzw. Abhängigkeiten des aufgelösten Builds; Versionen und Einzel-Lizenztexte werden im jeweiligen Download mitgeliefert. |

Kein Hersteller-Firmwarecode der FRITZ!Box wird mitgeliefert. Das Gateway nutzt deren AHA-HTTP-Schnittstelle. Herstellernamen bezeichnen kompatible Geräte.

Jeder künftige Firmwaredownload benötigt den entsprechenden vollständigen Quellstand, erforderliche Buildskripte und Konfiguration sowie die Lizenz-/Urheberhinweise der enthaltenen Bestandteile. Das Root-LICENSE überschreibt keine Fremdlizenzen.

## Lokale HTTP-Komponente ab 0.1.19

`components/http_request` stammt aus ESPHome 2026.10.1. Lokale Änderungen schließen den HTTP-Container bei einem fehlgeschlagenen
OTA-Download und ergänzen im IDF-Backend ein gemeinsames Zeitbudget sowie
zuverlässige Clientbereinigung; Einzelheiten stehen in dessen UPSTREAM.md. Die ursprünglichen Lizenzbedingungen von
ESPHome gelten weiterhin. Der Quelltext ist Bestandteil dieses Repositorys.
