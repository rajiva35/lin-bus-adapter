# Firmware im Browser flashen (ohne esptool) und konfigurieren

[🇩🇪 Deutsch](README.md) | [🇬🇧 English](README.en.md)

Diese Seite lässt die Firmware des LIN-Bus-Adapters direkt im Browser auf den ESP32 schreiben — ohne installiertes esptool und ohne ESP-IDF. Und sie kann noch mehr: Über die integrierte **USB-Konsole** lässt sich der Adapter danach auch direkt im Browser konfigurieren (WLAN, MQTT, Rolle, Devices) — ohne Terminalprogramm. Es wird das Gesamtimage (`lin_bus_adapter-full-<sprache>.bin`, Flash-Adresse `0x0`) aus dem neuesten [GitHub-Release](../../../releases/latest) geflasht, also genau die Datei, die auch für den USB-Flash in der [README](../../README.md#erstinstallation-usb-flash) verwendet wird.

## Voraussetzungen

- **Chrome oder Edge** auf einem Desktop-Computer (diese Browser bringen die Web-Serial-API mit, die ESP Web Tools zum Flashen nutzt). Firefox und iOS werden nicht unterstützt.
- Der ESP32 muss in den **Bootloader-Modus** gebracht werden können (siehe Schritt 2 unten) — wie beim USB-Flash mit esptool auch.

## So geht das Flashen

1. Seite <https://rajiva35.github.io/lin-bus-adapter/> in Chrome/Edge öffnen und den Adapter per USB mit dem Computer verbinden.
2. **Bootloader-Modus:** Bei Boards mit `BOOT`-Taster `BOOT` gedrückt halten, `EN`/`RESET` kurz drücken, `BOOT` loslassen. Beim Hardware-Adapter dieses Projekts (kein `BOOT`-Taster) GPIO0 mit Masse verbinden (Brücke) und Reset drücken:

   ![Brücke für den Bootloader-Modus am Hardware-Adapter](../../docs/images/Adapter-BOOT.png)

3. Sprache der Firmware wählen (oben auf der Seite; Standard ist Englisch — sie legt die Sprache von Konsolen- und Logtexten fest; ein Sprachwechsel geht nur per USB-Flash, also auch hier).
4. **Firmware flashen** klicken und im Dialog des Browsers die serielle Schnittstelle des ESP32 auswählen. ESP Web Tools fragt vor dem Flashen, ob der Speicher gelöscht werden soll — für die Erstinstallation mit „Ja“ beantworten.
5. Nach dem Flashen die Brücke entfernen bzw. `BOOT` loslassen und `EN`/`RESET` drücken, damit die Firmware startet.

Danach wie nach dem USB-Flash in der README weitermachen: USB-Konsole öffnen (`status`, `help`), WLAN/MQTT einrichten, Rolle und Device einschalten (siehe [Schnellstart](../../README.md#schnellstart)). Dafür braucht es kein Terminalprogramm: Die Flash-Seite selbst hat unter dem Flash-Bereich eine Konsole („USB-Konsole — direkt verbinden“) — dort verbinden und die Befehle direkt im Browser eintippen.

## Hinweise

- **Die Konfiguration wird gelöscht.** Das Gesamtimage überschreibt auch den Konfigurationsspeicher (NVS) und `otadata` — der Adapter ist danach im Werkszustand (kein Device aktiv, Start aus `ota_0`). Das ist dasselbe Verhalten wie beim USB-Flash mit esptool aus der README. Für ein Update mit Erhalt der Konfiguration ist OTA gedacht ([OTA.md](../../docs/OTA.md)): Nach der Erstinstallation hier geht es per `ota start`, RS485 oder MQTT-Button weiter.
- **Geflasht wird immer das neueste Release.** Die Seite zeigt die Version an, die sie flashen wird. Ein bestimmtes älteres Release lässt sich über diese Seite nicht wählen — dafür die Datei im Release herunterladen und per esptool flashen.
- **USB-Konsole direkt im Browser.** Unter dem Flash-Bereich gibt es eine eigene Konsole (115200 Baud, wie die USB-Konsole der Firmware): verbinden und die Konfiguration wie im Terminal vornehmen (`cfg set …`, `cfg save`, `reboot`, `status`, `help`) — ohne esptool und ohne vorheriges Flashen. Der Knopf *Adapter zurücksetzen* startet den ESP neu (wirkt nur, wenn die USB-Brücke DTR/RTS zum Chip führt).
- **Der Flash-Assistent ist englisch.** ESP Web Tools hat noch keine deutsche Übersetzung seiner Dialogtexte — die Firmware selbst kommt in der oben gewählten Sprache. Die entscheidenden Schritte im Assistenten: *Connect* (serielle Schnittstelle wählen), *Install* (Installation bestätigen, vorher ggf. *Erase device*), dann *Installation complete!* abwarten. Auf der Flash-Seite steht dieser Hinweis auch direkt unter dem Button.
- **Fallback:** Ohne Chrome/Edge geht der bewährte Weg über esptool von Python aus ([README, Erstinstallation](../../README.md#erstinstallation-usb-flash)).
