<div align="center">

<p style="text-align: center;">
  <img src="docs/images/overview_de.png" style="width: 400; height: auto;" alt="LIN-Bus-Adapter Ready" />
 </p>
<p align="left" style="font-size: smaller; margin-top: 0;"><a href="https://youtu.be/T6CQ9DqDVfM">Video zum Projekt</a></p>

---
# LIN-Bus Adapter (MQTT, RS485, ESP32-WROOM, ESP-IDF)

![release](https://img.shields.io/github/v/release/rajiva35/lin-bus-adapter?label=Release&color=blue)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-%E2%89%A55.2-blue)
![Hardware](https://img.shields.io/badge/Hardware-v1.0.0-orange)
![License](https://img.shields.io/badge/License-GPLv3-brightgreen)
![stars](https://img.shields.io/github/stars/rajiva35/lin-bus-adapter?label=Stars&color=yellow)

[Funktionen](#funktionen) • [Hardware](#hardware) • [Erstinstallation](#erstinstallation-usb-flash) • [Bauen](#aus-den-sourcen-bauen) • [Konfiguration](docs/CONFIG.md) • [USB-Debugger](docs/USB_DEBUGGER.md) • [RS485](docs/RS485.md) • [MQTT](docs/MQTT_SCHNITTSTELLE.md) • [OTA](docs/OTA.md) • [Sprachen](docs/LANGUAGE.md) • [Contributing](CONTRIBUTING.md)

🇩🇪 Deutsch | [🇬🇧 English](README.en.md)

*Beiträge willkommen — bitte zuerst ein [Issue öffnen](../../issues), bevor du einen PR erstellst. Siehe [CONTRIBUTING.md](CONTRIBUTING.md).*

</div>

<br/>

> [!TIP]
> ### ☕ Unterstützung
> Wem die Weiterpflege dieses Repositorys hilft (neue Features, Fixes, Doku und Support laufen in meiner Freizeit), der darf mir gern einen Kaffee ausgeben:
> **[paypal.me/RajivaStevenson](https://paypal.me/RajivaStevenson)** (kein Muss, ein Stern ⭐ freut genauso).

---

## Warum dieses Projekt?

Es gibt bereits Projekte rund um den LIN-Bus (CI-Bus) im Wohnmobil. Dieser Adapter ist aus fünf Gründen entstanden:

1. **Hardware und Software aus einem Guss.** Fast alle Projekte, die ich gefunden habe, sind reine Software. Doch Software allein hilft wenig, wenn der ESP32 und die übrige Elektronik auf eine frei verdrahtete Bastellösung hinauslaufen. Wer baut sich so etwas in ein Fahrzeug ein, und wie zuverlässig bleibt eine fliegende Verdrahtung (z.B. mit einem T151) auf Dauer?
   Dieses Projekt verbindet die Firmware mit einer **soliden Hardwarelösung**: einer Adapterbox in einem ordentlichen Gehäuse, die alle Anschlüsse nach außen führt (siehe [LIN-Bus-Adapter-Modul](docs/LIN_BUS_ADAPTER.md)). Selbstverständlich lässt sich der Adapter auch in eigenen oder anderen ESP Projekten einsetzen. Alle Anschlüsse sind vollständig dokumentiert.
2. **Slave und Master in einem Gerät.** Die meisten Projekte beschränken sich auf die Slave-Seite, also die Nachbildung eines Bus-Teilnehmers. Der LIN-Bus (CI-Bus) kann aber viel mehr,
   besonders im Master-Modus. Der Adapter beherrscht **beide Rollen**, gewählt einfach per Konfiguration über die USB-Schnittstelle.
3. **Ein Werkzeug für die Protokollanalyse.** Der Adapter ist mehr als eine Box, die externe Geräte steuert. Der **USB-Debugger** für Master und Slave macht ihn zum Arbeitswerkzeug für Entwickler:
   Er kann den Bus **mitschneiden** (Sniffer) und als frei steuerbarer Master **eigene Frames** auf den Bus legen.
4. **Offen für die Community.** Das Konzept lädt zum Erweitern ein. Das [Master-HowTo](docs/MASTER_HOWTO.md) und das [Slave-HowTo](docs/SLAVE_HOWTO.md) zeigen Schritt für Schritt, wie man zu einem eigenen Master- oder Slave-Device kommt,
   und das Projekt steht unter der GPL-3.0.
5. **Ohne WLAN im Fahrzeug.** Die **RS485-Schnittstelle** erlaubt den Betrieb ganz ohne Funk, z. B. an [einer smarten Campersteuerung](https://www.youtube.com/playlist?list=PLrGgUeY3h1xnA26SwvqqZK6iFlogwYIBd) oder einem Teltonika-Router. WLAN wird nur noch für OTA-Updates gebraucht
   und lässt sich dafür über RS485 ein- und ausschalten.
<br/><br/>
> [!TIP]
> ### 📋 Geräteübersicht
> Welche Master-, Slave- und BT-Devices die Firmware unterstützt, steht in den Tabellen der Doku-Dateien
> [MASTER_DEVICES.md](docs/MASTER_DEVICES.md), [SLAVE_DEVICES.md](docs/SLAVE_DEVICES.md) und
> [BT_DEVICES.md](docs/BT_DEVICES.md)<br/>
> Die aktuelle Liste zeigt auch `master list`, `slave list` und `bt list` in der USB-Konsole.

---

## Schnellstart

1. **Hardware** → [LIN-Bus-Adapter-Modul](docs/LIN_BUS_ADAPTER.md) (ESP32-WROOM + TJA1021) und Verkabelung
2. **Firmware flashen** → ohne esptool direkt im Browser mit dem [Web-Flasher](https://rajiva35.github.io/lin-bus-adapter/) ([Anleitung](tools/flasher/README.md)), oder wie bisher per [Erstinstallation (USB-Flash)](#erstinstallation-usb-flash) mit esptool
3. **WLAN und MQTT einrichten** → in der USB-Konsole — oder, ohne Terminalprogramm, in der Browser-Konsole des [Web-Flasher](https://rajiva35.github.io/lin-bus-adapter/) — `cfg set wifi.ssid …`, `cfg set wifi.pass …`, `cfg set mqtt.uri …`, `cfg set wifi.enable on`, `cfg save` ([USB_DEBUGGER.md](docs/USB_DEBUGGER.md))
4. **Rolle wählen** → `role set master` (der Adapter steuert Geräte am Bus an) oder `role set slave` (der Adapter bildet ein Gerät nach oder liest einen Bus nur mit, ein anderer Teilnehmer ist Master), danach `reboot`
5. **Device einschalten** → Ab Werk ist kein Device aktiv, der Adapter tut am Bus nichts. Welche Devices die Firmware kennt, zeigen `master list` und `slave list`.
   Das gewünschte einschalten: `cfg set dev.<id> on`, `cfg save`, `reboot`. Master-Devices laufen nur in der Rolle Master, Slave-Devices nur in der Rolle Slave
   ([MASTER_DEVICES.md](docs/MASTER_DEVICES.md), [SLAVE_DEVICES.md](docs/SLAVE_DEVICES.md)). Danach liefert der Adapter die Werte per MQTT ([MQTT_SCHNITTSTELLE.md](docs/MQTT_SCHNITTSTELLE.md)).
   BT-Devices (Bluetooth Low Energy) laufen in jeder Rolle und brauchen zusätzlich die MAC-Adresse des Geräts: `bt scan`, `cfg set <id>.mac …` ([BT_DEVICES.md](docs/BT_DEVICES.md)).

---

## Funktionen

**LIN-Bus-Adapter mit MQTT, RS485, BLE und USB-Debugger auf einem ESP32-WROOM** (ESP-IDF, kein ESPHome).

* **Slave-Devices:** der Adapter bildet ein Gerät am LIN-Bus nach, liest einen Bus nur mit oder antwortet als **Debug-Slave** mit festen Daten (Prüfstand für die Master-Entwicklung mit zwei Adaptern), während ein anderer Teilnehmer der Master ist → [SLAVE_DEVICES.md](docs/SLAVE_DEVICES.md).
  Der LIN-Kern und die Anwendungsschicht der nachbildenden Slave-Devices stammen aus [esphome-truma](https://github.com/havanti/esphome-truma), unverändert übernommen ([PORTIERUNG.md](docs/PORTIERUNG.md)).
* **MQTT mit Home-Assistant-Discovery:** ein Topic je Wert, bei Devices mit Befehlen auf `…/set` und Quittung auf `command_result` →
  [MQTT_SCHNITTSTELLE.md](docs/MQTT_SCHNITTSTELLE.md).
* **Master-Devices:** der Adapter kann alternativ als Master Geräte am CI-Bus ansprechen → [MASTER_DEVICES.md](docs/MASTER_DEVICES.md),
  [LIN_MASTER.md](docs/LIN_MASTER.md). Die Rolle wird per USB-Konsole gewählt und über eine Hardware-Umschaltung (IO27) angezeigt.
* **BT-Devices:** Geräte über Bluetooth Low Energy ansprechen oder passiv mitlesen, in jeder Rolle und mehrere gleichzeitig → [BT_DEVICES.md](docs/BT_DEVICES.md).
* **Sniffer:** Der Observer hört nur mit, neben einem Slave-Gerät oder allein mit frei einstellbarer Baudrate, auch am Bus eines anderen Masters. Die Frames erscheinen als INFO im Log ([LIN_BUS_ADAPTER.md](docs/LIN_BUS_ADAPTER.md)).
* **USB-Debugger:** Konsole für `lin …`-Befehle (Frames senden/lesen, Diagnose, Break-Test), Laufzeit-Konfiguration (`cfg`), Log-Level,
  **Pin-Debugger** (`pin`: freie GPIO-Pins ändern, nicht gespeichert), Werkseinstellungen → [USB_DEBUGGER.md](docs/USB_DEBUGGER.md).
* **RS485-Schnittstelle:** eigenes, kompaktes Befehlsprotokoll (WLAN ein/aus, OTA, Uhr stellen, Neustart, Pin-Debugger, Master-Devices) unabhängig von USB und MQTT → [RS485.md](docs/RS485.md).
* **Start-Schutz:** Nach mehreren Abstürzen in Folge startet der Adapter im Safe Mode und ignoriert die gespeicherte Konfiguration (nichts wird gelöscht) → [USB_DEBUGGER.md](docs/USB_DEBUGGER.md).
* **Uhr auch ohne WLAN/NTP:** bei Devices mit Uhrfunktion die Uhr des Busteilnehmers per RS485 stellen (geht ohne WLAN), per MQTT (braucht WLAN und Broker, aber kein Internet/NTP), oder umgekehrt die ESP-Uhr vom Bus übernehmen.
* **OTA-Updates:** zwei App-Slots, Rollback, Pull-Update von GitHub (auch privates Repository) → [OTA.md](docs/OTA.md).

Alle Dokumente: [docs/](docs/) — Hardware [LIN_BUS_ADAPTER.md](docs/LIN_BUS_ADAPTER.md) · Einstellungen [CONFIG.md](docs/CONFIG.md) ·
Entwicklung [ENTWICKLUNG.md](docs/ENTWICKLUNG.md) · Master-Devices [MASTER_DEVICES.md](docs/MASTER_DEVICES.md) · Master-Device bauen [MASTER_HOWTO.md](docs/MASTER_HOWTO.md) · Slave-Device bauen [SLAVE_HOWTO.md](docs/SLAVE_HOWTO.md) · BT-Devices [BT_DEVICES.md](docs/BT_DEVICES.md) · Portierung [PORTIERUNG.md](docs/PORTIERUNG.md).
 
---

## Hardware


<p style="text-align: center;">
  <img src="docs/images/LIN-Bus-Adapter-Ready.png" style="width: 400; height: auto;" alt="LIN-Bus-Adapter Ready" />
 </p>


* **ESP32-WROOM-32** (klassischer ESP32). Mit PSRAM-Modulen (WROVER) funktioniert die Standardbelegung **nicht**.
* **LIN-Bus-Adapter-Modul** mit **TJA1021**-Transceiver, Rollenumschaltung, RS485-Schnittstelle und USB-Debugger. Der LIN-Transceiver braucht 12 V
  direkt vom Bordnetz.

> ⚠️ **Privates Hobbyprojekt, Nachbau, Einbau und Nutzung auf eigene Gefahr. Nicht alles ist bis ins Detail getestet.** Siehe [Haftungsausschluss](docs/LIN_BUS_ADAPTER.md#haftungsausschluss).

Aufbau, Stückliste, Anschlüsse, Schnittstellen und Rollen: [LIN_BUS_ADAPTER.md](docs/LIN_BUS_ADAPTER.md).

---

## Erstinstallation (USB-Flash)

Für die Erstinstallation auf einem neuen ESP32 benötigst du keine installierte ESP-IDF-Umgebung. Es genügt Python mit dem offiziellen `esptool`.

### 1. Vorbereitung
1. Lade aus dem neuesten [Release](../../releases/latest) die Datei **`lin_bus_adapter-full-<sprache>.bin`** herunter: `-en` für die englische, `-de` für die deutsche Firmware (Sprache der Konsolen- und Logtexte). Es ist **eine** Datei mit allem (Bootloader, Partitionstabelle, Firmware).
2. Installiere das Flash-Tool von Espressif (falls noch nicht vorhanden):
   ```bash
   pip install esptool
   ```

### 2. Firmware auf den ESP32 flashen
**Bootloader-Modus:** Viele Boards wechseln nicht selbst in den Bootloader. Das ESP32-Board muss dann von Hand in den Flash-Modus gebracht werden:

* **Board mit `BOOT`-Taster:** `BOOT` gedrückt halten, `EN`/`RESET` kurz drücken, `BOOT` loslassen. Nach dem Flashen `EN` drücken, damit die Firmware startet.
* **Ohne `BOOT`-Taster (z. B. beim Hardware-Adapter dieses Projekts):** GPIO0 mit Masse verbinden (Brücke wie im Bild), dann die Reset-Taste drücken und flashen. Nach dem Flashen die Brücke wieder entfernen und noch einmal Reset drücken.

![Brücke für den Bootloader-Modus am Hardware-Adapter](docs/images/Adapter-BOOT.png)

Öffne ein Terminal im Ordner mit der Datei und führe den passenden Befehl für dein Betriebssystem aus (passe ggf. den COM-/USB-Port und den Dateinamen an; die Datei wird bei Adresse `0x0` geschrieben):

**Unter Windows:**
```bash
esptool.py --chip esp32 -p COM3 -b 460800 --before default_reset --after hard_reset write_flash 0x0 lin_bus_adapter-full-de.bin
```

**Unter Linux / macOS:**
```bash
esptool.py --chip esp32 -p /dev/ttyUSB0 -b 460800 --before default_reset --after hard_reset write_flash 0x0 lin_bus_adapter-full-de.bin
```

> **Hinweise:** Das Gesamtimage überschreibt auch den Konfigurationsspeicher (NVS) und `otadata`: Das Gerät ist danach im Werkszustand (gespeicherte Konfiguration weg, Start aus `ota_0`). Für ein Update mit Erhalt der Konfiguration ist OTA gedacht ([OTA.md](docs/OTA.md)). Das Gerät bleibt bei OTA-Updates in seiner Sprache; ein Sprachwechsel geht nur per USB-Flash. Neuere esptool-Versionen (ab 5) heißen `esptool` und schreiben `write-flash` (der Unterstrich-Name wird noch akzeptiert); die Syntax steht im Hilfetext `esptool --help`.

### 3. Erste Einrichtung
Mit einem Terminalprogramm die USB-Konsole öffnen (Baudrate laut Board) und prüfen: `status`, `help`. Danach WLAN/MQTT einrichten und mit `cfg save` speichern
([USB_DEBUGGER.md](docs/USB_DEBUGGER.md)). Spätere Updates gehen per OTA ([OTA.md](docs/OTA.md)). Zurück auf Werkseinstellungen: `factory-reset confirm`.

**Nach dem Flashen ist kein Device aktiv.** Der Adapter tut am LIN-Bus nichts, bis man mindestens ein Device einschaltet (Schnellstart, Schritt 5): ein Master-Device (Rolle Master,
[MASTER_DEVICES.md](docs/MASTER_DEVICES.md)) oder ein Slave-Device (Rolle Slave, [SLAVE_DEVICES.md](docs/SLAVE_DEVICES.md)) mit `cfg set dev.<id> on`, `cfg save`, `reboot`.
Welche Devices die Firmware kennt, zeigen `master list` und `slave list` in der USB-Konsole; `cfg list` kennzeichnet die Schalter `dev.<id>` als Master- oder Slave-Gerät.

---

## Aus den Sourcen bauen

Benötigt **ESP-IDF ≥ 5.2**.

```bash
. $IDF_PATH/export.sh
rm -f sdkconfig            # nach Änderungen an sdkconfig.defaults/partitions.csv nötig (siehe OTA.md)
idf.py set-target esp32
idf.py menuconfig          # Menü "LIN-Bus-Adapter (lba)": Pins, Basis-Topic, Standardwerte (siehe CONFIG.md)
idf.py build
```

Flashen mit `esptool.py` (nicht `idf.py flash`, viele Boards wechseln nicht selbst in den Bootloader): [ENTWICKLUNG.md](docs/ENTWICKLUNG.md), Abschnitt „Flashen beim Entwickeln“.

Tests ohne ESP32: `host_test/run_tests.sh` ([ENTWICKLUNG.md](docs/ENTWICKLUNG.md)).

---

## Bitte um Nennung

Der LIN-Bus-Adapter ist ein Hobbyprojekt mit viel Arbeit dahinter. Wenn du Code, Protokolle oder Ideen daraus
für dein eigenes Projekt nutzt – auch privat –, nenne bitte den LIN-Bus-Adapter mit Link auf
<https://github.com/rajiva35/lin-bus-adapter>. Das ist eine Bitte, keine Lizenzbedingung (die festen Geräteangaben und die Autorzeile im Adapter sind eine Ausnahme, siehe Abschnitt [Lizenz](#lizenz)). Wer Code aus
lin-bus-adapter weitergibt, muss die Hinweise ohnehin stehen lassen (siehe [Lizenz](LICENSE)).

---

## Danksagungen

Ein herzliches Dankeschön gilt **Fabian Schmidt**, dessen herausragende Arbeit am originalen [esphome-truma_inetbox](https://github.com/Fabian-Schmidt/esphome-truma_inetbox)-Repository die CP Plus Emulation überhaupt erst möglich gemacht hat. Dieses Projekt portiert seine Arbeit von ESPHome auf reines ESP-IDF, Danke, Fabian!

Ein Dankeschön gilt auch **Roland Zänger**, von dessen [esphome-truma](https://github.com/havanti/esphome-truma) Fork der /components/truma_inetbox Teil und ein paar andere Teile in diesem Projekt hier abgeleitet sind. Der Truma Core aus seinem Repository kann über das Shellscript update-external.sh aktuell gehalten werden. Dieses Projekt baut außerdem auf der Vorarbeit des **WomoLIN-Projekts**, von **Daniel Fett (inetbox.py)** sowie **mc0110s inetbox2mqtt** auf.

Für den Dometic-CI-Bus danken wir dem Projekt **Morett85/esphome-dometic-cibus** (siehe [CIBUS_DOMETIC.md](docs/CIBUS_DOMETIC.md)).

Für den Alde-CI-Bus danken wir den Projekten **daviddootson/alde_3030_plus** und **holdestmade/esphome-alde-3020** (siehe [CIBUS_ALDE.md](docs/CIBUS_ALDE.md)). Für den internen Bus der Alde 3020 HE danken wir dem Projekt **alde-3020he-lin** (Mellowgroup, siehe [CIBUS_ALDE.md](docs/CIBUS_ALDE.md), Abschnitt 7).

Für den Thetford-CI-Bus danken wir den Projekten **horchi/linux-homectld**, **skrebber/thetford** und **bbruehmann/esphome-thetford-ci** (siehe [CIBUS_THETFORD.md](docs/CIBUS_THETFORD.md)); übernommen ist nur Protokollwissen, kein Code.

Für den Dometic-Absorber (RM 10, CI-Bus) danken wir **YpsilonTM/esphome-caravan-fridge-cibus** (siehe [CIBUS_DOMETIC.md](docs/CIBUS_DOMETIC.md), Teil 2); übernommen ist nur Protokollwissen, kein Code.

Die Feldlayouts der Victron-Geräte (BT-Device `victron`) stammen aus [victron-ble](https://github.com/keshavdv/victron-ble) von **keshavdv** und [esphome-victron_ble](https://github.com/Fabian-Schmidt/esphome-victron_ble) von **Fabian Schmidt**, von dem auch die Bildschirmfotos der Anleitung stammen.

Die Protokolle der Gasfüllstandssensoren (BT-Devices `truma_lc`, `dimes`, `mopeka`, `mopeka_std`, `senso4s`) stammen aus [HAOS-Truma-Levelcontrol-Integration](https://github.com/cyclemat/HAOS-Truma-Levelcontrol-Integration) von **cyclemat**, [rotarex-dimes-ble](https://github.com/Rotarex-Innovation/rotarex-dimes-ble) von **Rotarex**, [mopeka-iot-ble](https://github.com/Bluetooth-Devices/mopeka-iot-ble), [ESPHome](https://github.com/esphome/esphome) und [senso4s_ble](https://github.com/ksanislo/senso4s_ble) von **Ken Sanislo**.

Das Protokoll der Dometic FreshJet (BT-Device `freshjet`) stammt aus [dometic-fjx7-ha](https://github.com/prebsit/dometic-fjx7-ha) von **prebsit** und wurde neu geschrieben.

Die Formate der Govee-Thermometer (BT-Device `govee`) stammen aus [govee-ble](https://github.com/Bluetooth-Devices/govee-ble).

## Rückmeldungen & Tests

Rückmeldungen von allen, die diese Komponente ausprobieren, sind sehr willkommen. Gerne könnt ihr auch in der [Telegram Supportgruppe](<https://telegram.me/SmartCamperControl>) vorbeischauen und die Autoren dort persönlich anschreiben!

Bitte mit dem eigenen Aufbau testen und mitteilen, wie es läuft — ob alles reibungslos funktioniert oder Probleme auftreten. Einfach ein [Issue](../../issues) mit den Ergebnissen, Fehlerberichten oder Verbesserungsvorschlägen öffnen. Jeder Bericht hilft, dieses Projekt für alle besser zu machen. Vor einem PR bitte zuerst ein [Issue öffnen](../../issues), siehe [CONTRIBUTING.md](CONTRIBUTING.md).

Wem die Weiterpflege dieses Forks hilft (neue Funktionen, Fehlerbehebungen, Doku und Support laufen in meiner Freizeit), der darf mir gern einen Kaffee ausgeben: **[paypal.me/RajivaStevenson](https://paypal.me/RajivaStevenson)**. Kein Muss, ein Stern ⭐ freut genauso.

---

## Marken

Produkt- und Firmennamen in diesem Projekt – zum Beispiel Truma, Combi, CP Plus, Dometic, Alde, Thetford, CaraWater, Daly,
Ective, Govee, Mopeka, MaxxFan, Heki, Votronic, Xiaomi, M5Stack, Espressif, Guition, SMLIGHT,
Teltonika und Home Assistant – sind Marken oder eingetragene Marken ihrer Inhaber. Sie stehen hier
nur, um passende Geräte zu benennen. Das LIN-Bus-Adapter Projekt hat keine Verbindung zu diesen Inhabern und wird von
ihnen weder unterstützt noch geprüft oder empfohlen. Die Protokolle stammen aus öffentlichen
Open-Source-Projekten oder wurden nur ermittelt, damit die Geräte zusammenarbeiten
(Interoperabilität).

---

## Lizenz

GPL-3.0 (siehe [Lizenz](LICENSE)).

**Zusätzliche Bedingung (GPL-3.0, Abschnitt 7):** Der Adapter meldet in Home Assistant feste Geräteangaben: als Hersteller `Rajiva Stevenson`
und als Konfigurations-URL `https://github.com/rajiva35/lin-bus-adapter`. Diese beiden Angaben sind
Urheber- und Herkunftsangaben. Das Gleiche gilt für die Zeile `Author: Rajiva Stevenson, Support: https://github.com/rajiva35/lin-bus-adapter`, die der Konsolenbefehl `status` unter der Versionszeile ausgibt:
auch sie ist eine Urheber- und Herkunftsangabe und darf nicht entfernt werden. Diese Angaben müssen im Quellcode und in der Ausgabe unverändert erhalten bleiben, auch in veränderten Fassungen. Veränderte Fassungen müssen als solche gekennzeichnet sein und dürfen nicht den Eindruck erwecken, das Original zu sein.
