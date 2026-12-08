# Entwicklungs- und Releaseweg

1. **Dieses Änderungspaket:** eigenständiger Kern, neutrale Erstinstallation, Tests und CI-Build. Vorhandene Systeme bleiben auf ihrer bisherigen Firmware.
2. **Implementiert, noch in Abnahme:** HTTPS-Updateprüfung, explizite Installationsfreigabe, Fortschritt und Neustartkontrolle in der Gateway-Webseite über ESPHome `http_request`/`update`. Festes Manifest über GitHub Pages; Hosting im getrennten Testkanal eingerichtet; Hardwareabnahme siehe Updatebeschreibung.
3. **Erste Vorabversion:** passender Quellstand, vollständige Lizenztexte der eingebundenen Bibliotheken, Erstinstallations- und OTA-Datei, Manifest, Prüfsummen und Versionshinweise. Die CI prüft derzeit ausschließlich den Build und veröffentlicht keine Binärdateien.
4. **Stabile Version:** erst nach vollständigem Hardwaretest einschließlich Konfigurationserhalt, unterbrochenem Download, Wiederherstellung, erneuter FRITZ!Box-/MQTT-Verbindung und verworfenem Alt-/Doppelbefehl nach Neustart.

Versionsnummer, Hardwareprofil, Flash-/Partitionslayout und Konfigurationsschema müssen getrennt geführt werden. Das Schema `config_v1` bleibt im ersten Schritt unverändert. Für vorhandene Installationen kann `storage_namespace` gezielt auf den bisherigen Namensraum gesetzt werden; die generische Firmware liest ausschließlich ihren konfigurierten Namensraum. Neue Standardwerte überschreiben keine erfolgreich gelesene Konfiguration.

Zwei getrennte Kanäle: stabil und Testkanal (`testing`). Regelmäßiges Prüfen darf keine automatische Installation auslösen. HTTPS mit Zertifikatsprüfung ist erforderlich. Prüfsummen ersetzen keine Herausgebersignatur. Safe Mode ist eine Wiederherstellungshilfe; Rückfall auf alte Firmware und deren Konfigurationskompatibilität sind separat zu prüfen.

## Stable 0.1.18

Die Veröffentlichung vom 20.11.2026 wurde vom Betreiber auf Basis der lokalen
Simulationen und des erfolgreichen ESP32-Builds freigegeben. Die
Hardwareabnahme mit realen Befehlsgruppen steht noch aus.
Das Release enthält OTA- und Factory-Firmware, die zugeordneten Quellen,
Lizenztexte, Buildinformationen und Prüfsummen.

## Stable 0.1.19

Der Betreiber hat am 29.11.2026 die Veröffentlichung der Stabilitätskorrekturen
im Stable-Kanal ausdrücklich vor seinem Gerätetest freigegeben. PR #7 bleibt
bis zu dessen Abschluss offen; die Veröffentlichung erfolgt aus dem dort
gesicherten Commit und wird durch den Release-Tag eindeutig zugeordnet.
Lokale Tests und GitHub-Prüfungen sind erfolgreich. Die offenen Hardwaretests
und die Grenzen der Ursachenklärung stehen in der
[Stabilitätsanalyse](stability-review-2026-11-29.md).


## Stable 0.1.21

Der Betreiber hat am 08.12.2026 nach dem Gerätebetrieb von 0.1.21-dev die
Veröffentlichung als 0.1.21 Stable und den Abschluss von PR #7 nach `main`
freigegeben. Der Stable-Build wird mit derselben ESPHome-/ESP-IDF-Version
separat gebaut; gegenüber dem geprüften Quellstand ändert sich ausschließlich
die Firmware-Versionsnummer. Er erhält sein eigenes Quellen-/Lizenzpaket und
Prüfsummen. [Versionshinweise und Prüfbericht](release-0.1.21.md).
