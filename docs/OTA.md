# OTA-Update

[🇩🇪 Deutsch](OTA.md) | [🇬🇧 English](OTA.en.md)

Die Firmware kann sich selbst über WLAN aktualisieren, ausschließlich per **Pull**: Die Firmware lädt das Image von
einer URL. Einen Push (Upload auf den ESP) gibt es nicht. **Ausgelöst wird das Update** per RS485 (`#:CO>#`, Codierung
in [RS485.md](RS485.md)), per USB-Konsole (`ota start`) oder per MQTT-Button in Home Assistant (nur mit `ota.mqtt`), siehe Abschnitt 3.1. Ohne
Auslöser tut der Updater im laufenden Betrieb nichts. Voraussetzung ist eine bestehende WLAN-Verbindung; WLAN lässt sich per
`wifi.enable` (USB-Konsole) oder per RS485 (`#:CW>#`) einschalten.

> **Teststand:** Die Logik des Updaters ist auf dem Host mit Fakes der ESP-IDF-API getestet (Updater: 102 Prüfungen, GitHub-Quelle: 106 Prüfungen, OTA-Steuerung für Konsole und MQTT: Teil von `test_adapter`:
> Erfolgsablauf, falsches Projekt, Fehlerpfade des Downloads, fehlschlagende Image-Prüfung, Busy-Flag, Abbruch,
> Rollback-Entscheidung). Mutationstests mit absichtlich eingebauten Fehlern (Image-Prüfung, Abbruchlogik) wurden vom
> Test erkannt.
> **Nicht getestet:** echtes Flashen/OTA, tatsächlicher Rollback im Bootloader, Verhalten der
> LIN-Kommunikation während eines Updates.

## 1. Flash-Aufteilung (4 MB)

`partitions.csv`, ohne Factory-Slot:

| Name | Typ | Offset | Größe | Zweck |
|---|---|---|---|---|
| (Bootloader) | – | `0x1000` | – | per USB, nie per OTA |
| (Partitionstabelle) | – | `0x8000` | `0x1000` | per USB, nie per OTA |
| `nvs` | data | `0x9000` | `0x6000` (24 KB) | Einstellungen/Konfiguration |
| `otadata` | data | `0xF000` | `0x2000` | merkt sich den aktiven Slot und den Prüfstatus |
| `phy_init` | data | `0x11000` | `0x1000` | WLAN-Kalibrierung |
| `ota_0` | app | `0x20000` | `0x1F0000` (2.031.616 Byte) | App-Slot A |
| `ota_1` | app | `0x210000` | `0x1F0000` (2.031.616 Byte) | App-Slot B |

Die Tabelle endet exakt bei 4 MB und hat **keine Reserve** für weitere Partitionen. Mehr NVS oder eine zusätzliche
Konfigurationspartition gehen zulasten **beider** Slots.

Platz (letzter gemeldeter Build, 19.11.2026): Das Image (1.291.537 Byte) belegt 63,6 % eines Slots, 740.079 Byte (rund 723 KiB) sind frei. Maßgeblich ist die Größe der `.bin`-Datei, die ein paar Dutzend Byte über dem gemeldeten Wert liegen kann.

## 2. Voraussetzung: Partitionstabelle und Bootloader (einmalig per USB)

Bootloader (Rollback-Option) und Partitionstabelle ändern sich. Das geht **nur per USB**, nicht per OTA. Die Erstinstallation mit dem fertigen Release-Paket steht in der
[README](../README.md), das Flashen beim Bauen aus den Sourcen in [ENTWICKLUNG.md](ENTWICKLUNG.md) (Abschnitt „Flashen beim Entwickeln“). Für OTA gilt dabei:

```bash
rm sdkconfig               # WICHTIG: sdkconfig.defaults wird nur ausgewertet, wenn es keine sdkconfig gibt
idf.py build               # am Ende: "Smallest app partition is 0x1f0000 bytes" prüfen
```

Danach **vollständig** flashen (nicht nur die App), damit Bootloader und Partitionstabelle neu geschrieben werden.

Ohne `rm sdkconfig` bleibt die alte Partitionstabelle („Single factory app“) aktiv. Der Inhalt von `nvs` bleibt
erhalten, solange Offset und Größe gleich geblieben sind; im Zweifel vorher `esptool.py -p <Port> erase_flash` (löscht
dann auch NVS).

## 3. Wie ein Update abläuft

1. Ein Auslöser (RS485-Kommando, Konsolenbefehl oder MQTT-Button, Abschnitt 3.1) ruft `ota_start_url(url)` auf. Der Aufruf kehrt sofort zurück,
   der Download läuft in einem eigenen Task und darf aus jedem Task aufgerufen werden.
2. Das neue Image wird in den **inaktiven** Slot geschrieben. Der laufende Slot bleibt unberührt.
3. Sobald der Image-Header gelesen ist, wird er geprüft, **bevor Nutzdaten geladen werden**: `project_name` muss zur
   laufenden Firmware passen (abschaltbar mit `LBA_OTA_REQUIRE_PROJECT_NAME`). Nicht-Firmware-Dateien und fremde
   Images werden abgelehnt, der aktive Slot und der Boot-Slot bleiben unberührt.
4. Am Ende prüft die IDF das Image (Prüfsumme/Struktur). Erst dann wird der Boot-Slot umgeschaltet.
5. Nach 1 s Neustart ins neue Image.
6. Das neue Image startet im Zustand **„zu prüfen“**. Die Firmware wartet `LBA_OTA_VALIDATE_AFTER_S` Sekunden
   (Standard 30) und führt dann den Gesundheitscheck aus (`main.cpp`): Main-Loop hat in den letzten 2 s ein
   Lebenszeichen gegeben, UART-Komponente und LIN-Stack ohne Setup-Fehler.
   * Check bestanden → Image wird endgültig übernommen.
   * Check nicht bestanden → sofortiger Rollback auf den alten Slot und Neustart.
   * Firmware stürzt vorher ab oder startet (z. B. durch den Watchdog) neu → der Bootloader startet beim nächsten
     Reset wieder den **alten** Slot.

Der Gesundheitscheck verlangt bewusst **nicht**, dass WLAN oder MQTT laufen, weil beides abschaltbar ist
(`wifi.enable`). Ob das neue Image die LIN-Kommunikation tatsächlich korrekt führt, prüft er nicht (ob der CP Plus anfragt,
hängt vom Fahrzeug ab). Wer das will, ergänzt es im Lambda in `app_main`.

Die Bestätigung betrifft nur OTA-Updates. Ein per USB geflashtes Image gilt nach meiner Annahme nicht als „zu prüfen“ (nicht an Hardware geprüft); der Code bestätigt nur, wenn die IDF den Zustand „zu prüfen“ meldet.

### 3.1 Auslöser

| Weg | Befehl | Voraussetzung |
|---|---|---|
| USB-Konsole | `ota` (Status), `ota start`, `ota cancel` | WLAN an und verbunden; **kein RS485 und kein MQTT nötig** |
| RS485 | `#:CO>#` / `#:CO<#` / `#:CO#` | siehe [RS485.md](RS485.md) |
| MQTT | Button **Firmware Update** und **Cancel Firmware Update** in Home Assistant (Diagnose) | `ota.mqtt` an (Standard **aus**) |

Alle drei Wege starten dieselbe Funktion mit derselben Quelle (Abschnitt 6) und prüfen dieselben Vorbedingungen: WLAN aus oder nicht
verbunden, läuft schon ein Update. Einen Weg, ein Image von Hand (per USB oder MQTT) aufzuspielen, gibt es bewusst nicht: Das Update
kommt immer aus dem Release, nie aus einem privaten Image.

**Konsole.** `ota start` meldet sofort, ob das Update angenommen wurde (sonst Grund: WLAN aus, nicht verbunden, läuft schon, Quelle nicht
nutzbar, Details im Log). `ota` ohne Argument zeigt den Zustand, `ota cancel` bricht ab (nur solange der Download läuft).

**MQTT (`ota.mqtt`).** Einschalten: `cfg set ota.mqtt on`, `cfg save`, `reboot` (der Wert gilt erst nach dem Neustart). Danach legt der
Adapter in Home Assistant an: die Buttons *Firmware Update* und *Cancel Firmware Update* sowie die Sensoren *OTA State*, *OTA Progress*
und *OTA Message* (alle Kategorie Diagnose). Ist `ota.mqtt` aus, wird **nichts davon veröffentlicht**; Entities, die früher angelegt wurden,
werden mit einer leeren retained Nachricht aus Home Assistant entfernt.

* Befehls-Topics: `<base>/ota/start` und `<base>/ota/cancel`, Nutzlast genau `PRESS` (Groß-/Kleinschreibung egal). Alles andere
  wird ignoriert, ebenso **retained** Nachrichten (sonst würde jeder Neustart und Reconnect ein Update auslösen).
* Der Befehl trägt **keine URL**. Die Quelle steht fest in der Firmware (Abschnitt 6); wer auf den Broker schreiben kann, kann also nur
  „das aktuelle Release laden“ auslösen, aber kein fremdes Image einspielen.
* Status: `<base>/info/ota` (`idle`, `receiving`, `finishing`, `rebooting`, `failed`), `<base>/info/ota_progress` (0..100 in 5-%-Schritten),
  `<base>/info/ota_message` (Fehlergrund oder Ablehnung, z. B. „läuft bereits“). Alle retained.
* **Keine Sicherheitsabfrage:** Der Button startet sofort. Ein Fehlklick oder eine Automation löst also ein Update aus (und danach einen
  Neustart; im Slave-Betrieb fehlt die iNet Box für diese Zeit). Zugriff auf den Broker deshalb beschränken (ACL, Authentifizierung). Ein
  laufendes Update wird nicht doppelt gestartet.
* Funktioniert in beiden Rollen (Slave und Master).

## 4. Schnittstelle (`main/ota_update.h`)

```cpp
ota_init(health);                     // einmal beim Start; main.cpp erledigt das bereits
ota_start_url("https://server/lin_bus_adapter.bin");   // Pull, kehrt sofort zurück, false = schon aktiv / URL ungültig
ota_cancel();                         // laufendes Update abbrechen (true = angefordert, false = nichts zu tun / zu spät)
ota_status();                         // OtaState, bytes_done, bytes_total, message
ota_set_status_callback(cb);          // bei Zustandswechseln und je 5 % Fortschritt
ota_busy();
ota_rollback_and_reboot();            // laufende Firmware verwerfen, vorherigen Slot starten
```

Zustände: `IDLE`, `RECEIVING`, `FINISHING`, `REBOOTING`, `FAILED`. Bei `FAILED` nennt `message` den Grund, nach einem
Abbruch durch `ota_cancel()` ist der Zustand `IDLE` mit der Meldung `abgebrochen`. Ein neuer Versuch ist jeweils sofort
möglich. Es läuft immer höchstens ein Update.

Fehlermeldungen (Auswahl): `falsches Projekt im Image: '…'`, `Image-Header nicht lesbar`,
`Download konnte nicht gestartet werden: …`, `Übertragung fehlgeschlagen: …`, `Übertragung unvollständig`,
`Image ungültig (Prüfung fehlgeschlagen)`, `Abschluss fehlgeschlagen: …`.

**Mehrere Auslöser gleichzeitig (RS485, Konsole, MQTT, Abschnitt 3.1):** Nur der erste Aufruf von `ota_start_url()` (bzw. `ota_start_resolver()` bei GitHub mit Token) startet ein Update.
Jeder weitere Aufruf gibt sofort `false` zurück, schreibt `Update läuft bereits` ins Log und stört das laufende Update
nicht (Status, Fortschritt und URL bleiben unverändert). Die neue URL geht verloren. `false` bedeutet auch „URL
ungültig“ (leer oder länger als 512 Zeichen); ein Auslöser, der dem Absender eine genaue Antwort geben will,
prüft bei `false` zusätzlich `ota_busy()`.

**Abbrechen (`ota_cancel()`):** Aus jedem Task aufrufbar, kehrt sofort zurück.

| Zeitpunkt | Ergebnis |
|---|---|
| Es läuft kein Update | `false` |
| Vor Verbindungsaufbau, beim Verbinden oder während des Downloads | `true`. Das Update endet mit Zustand `IDLE` und Meldung `abgebrochen`; der halb geladene Slot wird verworfen, aktiver Slot und Boot-Slot bleiben unberührt |
| Download vollständig, Image wird geprüft und der Boot-Slot umgeschaltet (`FINISHING`) | `false`, das Update läuft normal zu Ende und startet neu |
| Wiederholter Aufruf nach einer schon angeforderten Abbruch | `true` (idempotent) |

Der Abbruch ist race-frei abgesichert: Der Download-Task sperrt das Abbruch-Flag atomar unmittelbar vor dem
Prüfen/Umschalten (Punkt ohne Rückkehr). Trifft ein Abbruch genau mit dem letzten Lesezyklus ein, aber vor dieser
Sperre, gilt er noch. Danach ist er wirkungslos. Der Abbruch wirkt zwischen zwei Lesezyklen und kann daher bis zu
einem HTTP-Timeout (`LBA_OTA_HTTP_TIMEOUT_MS`, Standard 10 s) dauern. Ein Neustart oder Stromverlust mitten im
Download ist ebenfalls unkritisch, solange der Boot-Slot noch nicht umgeschaltet wurde (nach IDF-Aufbau, nicht an
Hardware geprüft).

Der Statuscallback läuft in dem Task, der das Update ausführt (dem Download-Task), und darf nicht blockieren.
Die Auslöser (RS485, Konsole, MQTT) rufen über `start_ota()` in `main.cpp` nur `ota_start_url()` bzw. `ota_start_resolver()` auf und lesen den Fortschritt über den Status (die MQTT-Statustopics fragt `main.cpp` alle 500 ms ab, der Callback wird dafür nicht benutzt).

## 5. Update-Datei erzeugen

```bash
# Version in CMakeLists.txt erhöhen:  set(PROJECT_VER "0.1.1")
idf.py build
# Datei: build/lin_bus_adapter.bin   (nur diese .bin, nicht bootloader.bin oder partition-table.bin)
```

Die Version steht im Image (`esp_app_desc_t`) und wird beim Start geloggt (`Firmware lin_bus_adapter v0.1.0, Slot
'ota_0'`) sowie beim Update (`Laufend: … | Neu: …`). Eine Versionsprüfung (z. B. „keine älteren Versionen“) gibt es
nicht.

Pull verlangt **HTTPS** mit einem Zertifikat, das gegen das mitgelieferte CA-Bündel prüfbar ist (öffentliche CAs).
Klartext-HTTP lehnt `esp_https_ota` standardmäßig ab; dafür gibt es in `menuconfig` eine eigene IDF-Option (genaue
Bezeichnung nicht geprüft). Ein Server mit eigenem Zertifikat würde zusätzlich ein eingebettetes CA-Zertifikat
brauchen, das hier nicht enthalten ist.

## 6. Quelle des Updates: GitHub-Release (privates Repository) oder direkter Link

Welche Quelle `#:CO>#` benutzt, entscheidet **nur** `LBA_GITHUB_OTA_TOKEN` (menuconfig, *LIN-Bus-Adapter (lba) → OTA-Update*; Code: `main/github_asset.*`, `main/github_resolve.*`):

| Token | Quelle | Ablauf |
|---|---|---|
| leer (Standard) | direkter Link | `LBA_OTA_URL` (https), leer = `https://github.com/<LBA_GITHUB_REPO>/releases/latest/download/<LBA_GITHUB_ASSET_PREFIX>-<LBA_LANGUAGE_CODE>.bin` (nur öffentliche Repositories). Kein Auth-Header, keine API-Abfrage. Geht mit jedem https-Server. |
| gesetzt | GitHub-API | siehe unten |

**GitHub-API-Weg** (Repository `LBA_GITHUB_REPO`, Standard `rajiva35/lin-bus-adapter`, Asset `<LBA_GITHUB_ASSET_PREFIX>-<LBA_LANGUAGE_CODE>.bin`, z. B. `lin_bus_adapter-de.bin`; siehe „Sprachen und Asset-Namen“ unten), alles im Update-Task:

1. `GET https://api.github.com/repos/<repo>/releases/latest` mit `Authorization: Bearer <Token>`, `Accept: application/vnd.github+json`, `User-Agent: ESP32-OTA`.
   Die Antwort wird **als Strom** gelesen (kein Puffern der ganzen JSON-Antwort, kein Heap-Spitzenwert); gesucht wird in `assets[*]` das Objekt mit genau diesem `name`, dessen `id` gilt (nicht `uploader.id`, nicht die `id` des Release).
2. `GET https://api.github.com/repos/<repo>/releases/assets/<id>` mit `Accept: application/octet-stream` und denselben Auth-Headern. GitHub antwortet mit einem Redirect (302) auf eine vorsignierte URL.
3. **Dem Redirect wird nicht automatisch gefolgt.** Die `Location` wird ausgelesen (nur `https://`, keine Steuerzeichen, höchstens 4096 Zeichen), und der eigentliche Download (`esp_https_ota`, CA-Bündel) läuft mit dieser URL **ohne** Authorization-Header. So kann der Header gar nicht an den Speicherdienst gelangen (der würde ihn mit `400 InvalidArgument: Only one auth mechanism allowed` ablehnen). Das ersetzt das Löschen des Headers im `HTTP_EVENT_REDIRECT`-Handler und hängt nicht davon ab, wie ESP-IDF diesen Event behandelt.
4. Die vorsignierte URL ist nur kurz gültig und wird sofort benutzt. Sie ist lang (> 512 Zeichen möglich), deshalb sind die HTTP-Puffer des Updaters auf 2048 Byte gesetzt.

Fehler erscheinen als `FAILED` mit Text (Konsole, `OTA fehlgeschlagen: …`), nie mit dem Token: `401` Token ungültig/abgelaufen · `403` Zugriff verweigert oder Rate-Limit · `404` Release/Asset nicht gefunden (bei privatem Repository oft: Token ohne Zugriff) · `Release enthält kein Asset 'lin_bus_adapter-de.bin' (n Assets)` (der Name zeigt das Asset der eigenen Sprache) · `GitHub nicht erreichbar: …`. Ist die Konfiguration unbrauchbar (Token mit Leerzeichen, Repository nicht `owner/name`), beantwortet RS485 `#:CO>#` mit `07 00 27` und das Log nennt den Grund.

**Token:** Fine-grained Personal Access Token, nur dieses Repository, nur *Contents: Read-only*. `releases/latest` liefert das neueste veröffentlichte Release (kein Entwurf, kein Pre-Release); es wird immer das neueste verwendet, die Version wird nicht verglichen. Das Token wird nur gebraucht, solange das Repository privat ist. Danach (öffentliches Repository) bleibt das Token leer, und `https://github.com/rajiva35/lin-bus-adapter/releases/latest/download/lin_bus_adapter-de.bin` (für die englische Firmware `…-en.bin`) ist der Link (entspricht dem abgeleiteten Link bei leerem `LBA_OTA_URL`).

**Wo das Token herkommt** (höchste Priorität zuerst):

1. `cfg set ota.token <token>` (optional `cfg save`: dann im NVS, überlebt Neustart **und OTA-Updates**; `cfg reset ota.token` entfernt es).
2. `LBA_GITHUB_OTA_TOKEN` aus menuconfig: nur Standard im Image, wird nie ins NVS geschrieben.
3. Kein Token: direkter Link (`LBA_OTA_URL` bzw. abgeleiteter öffentlicher Link).

`cfg list`/`cfg get`/`cfg set` zeigen das Token **nie** an, nur `<gesetzt, N Zeichen>` (Terminal-Mitschnitte bleiben unkritisch). Der eingegebene Befehl `cfg set ota.token …` steht allerdings im Terminal; diese Zeile nicht in Logs weitergeben. Das Log beim Start nennt nur die Herkunft (`Token aus cfg` / `Token aus menuconfig`).

**Sicherheit:**

* Das Token aus menuconfig steht im **Klartext im Firmware-Image** (Flash, ohne Flash-Verschlüsselung auslesbar) und in der lokalen Datei `sdkconfig`. `sdkconfig` muss in `.gitignore` stehen (prüfen: `git check-ignore -v sdkconfig` und `git ls-files sdkconfig` muss leer sein); das Token nie in `sdkconfig.defaults` oder eine andere eingecheckte Datei schreiben.
* **Release-Images entstehen im GitHub-Workflow** (`.github/workflows/release.yml`). Der Workflow baut aus dem Repository, in dem es keine `sdkconfig` gibt, also mit **leerem** Token (und prüft das nach jedem Build). Das Token gelangt dadurch weder ins Repository noch in ein Release. Voraussetzung: das Token nicht als Secret oder Variable in den Workflow geben. Ein lokal gebautes Image mit Token darf nie von Hand an ein Release gehängt werden. **Auslöser und Release-Titel:** Der Workflow startet bei einem Tag `v*`, z. B. `git tag -a v1.0.0 -m "Text"` und `git push origin v1.0.0`. Der Release-Titel wird `<Tag> - <erste Zeile des Tag-Texts>`, z. B. `v1.0.0 - Release Version OTA`. Das geht nur mit einem **annotierten** Tag (`-a`); bei einem leichten Tag (ohne `-a`) bleibt der Titel der Tag-Name. Eine Beschreibung wird nicht erzeugt. Prüfung eines Images: `strings build/lin_bus_adapter.bin | grep -c "<erste 10 Zeichen des Tokens>"` muss `0` ergeben.
* **Update-Kette:** Ein per OTA eingespieltes Release-Image hat kein menuconfig-Token. Damit sich das Gerät danach weiter aus dem privaten Repository aktualisieren kann, das Token einmal per `cfg set ota.token …` und `cfg save` im NVS ablegen (NVS bleibt bei OTA erhalten). Ist das Repository öffentlich, wird nichts davon gebraucht.
* Das Token wird nie geloggt, nicht in Fehlertexte übernommen und nicht angezeigt; die Kopie im HTTP-Header wird nach der Anfrage überschrieben. Im NVS liegt es im Klartext (wie WLAN- und MQTT-Passwort), ausgelesen werden kann es nur mit Zugriff auf den Flash.

### Sprachen und Asset-Namen

Die Firmware gibt es in mehreren Sprachen (Konsolen- und Logtexte; Auswahl zur Compilezeit über Kconfig `LBA_LANGUAGE`). Jedes Release enthält je Sprache zwei Dateien, **immer mit Sprachkürzel** (`en`, `de`, später weitere):

| Asset | Zweck |
|---|---|
| `lin_bus_adapter-<code>.bin` | OTA-Image (nur die App). Das ist die Datei, die das Gerät lädt. |
| `lin_bus_adapter-full-<code>.bin` | Gesamtimage (Bootloader, Partitionstabelle, otadata, App) für die Erstinstallation per USB, Flash-Adresse `0x0` (README). |

Das Gerät lädt beim OTA-Update immer das Asset **seiner eigenen Sprache** (`LBA_GITHUB_ASSET_PREFIX` + `-` + `LBA_LANGUAGE_CODE` + `.bin`, zusammengesetzt im Code); es bleibt also in seiner Sprache. Ein Sprachwechsel geht nur per USB-Flash. Geräte, die noch mit dem früheren Namen `lin_bus_adapter.bin` gebaut wurden, finden das Asset nicht mehr und brauchen einmal einen USB-Flash.

## 7. Flashen neben OTA

OTA ersetzt USB nicht, es kommt dazu. Die Befehle (immer `esptool.py`) stehen in [ENTWICKLUNG.md](ENTWICKLUNG.md), Abschnitt „Flashen beim Entwickeln“. Was für OTA wichtig ist:

* **Vollständig flashen** (mit `flash_args`, einzelne Dateien) schreibt auch `otadata`; das Gerät startet danach nach meinem Wissen wieder aus `ota_0` (nicht an deiner
  Konfiguration geprüft). Der NVS-Bereich bleibt erhalten.
* **Nur die App** (Adresse 0x20000) genügt, solange sich Partitionstabelle und Bootloader nicht geändert haben. Lief das Gerät zuletzt nach einem OTA-Update aus
  `ota_1`, startet es aber weiter von dort. Dann zusätzlich `otadata` zurücksetzen (`ota_data_initial.bin` an 0xf000).
* Nach jeder Änderung an `partitions.csv` oder den Bootloader-Optionen: vollständig flashen.
* Konsole: UART0 (USB), LIN: UART2. Beides ist unabhängig.

## 8. Wichtige Einschränkungen und Risiken

**LIN während des Updates.** Beim Schreiben und Löschen des Flashs wird der Flash-Cache kurzzeitig abgeschaltet. Der
UART-Interrupt des LIN-Kerns liegt nicht im IRAM (`CONFIG_UART_ISR_IN_IRAM` ist nicht gesetzt, damit das
Zeitverhalten unverändert bleibt). Während eines Updates können deshalb LIN-Frames verloren gehen oder verspätet
bearbeitet werden. Wie `esp_https_ota` das Löschen und Schreiben der Sektoren zeitlich verteilt, habe ich nicht
geprüft, und Messwerte dazu habe ich nicht. Empfehlung: Updates nur bei ruhender Heizung ausführen und beim ersten echten Versuch beobachten
(`lin/cp_plus_connected`, Log). Zeigt sich ein Problem, wäre `CONFIG_UART_ISR_IN_IRAM` der nächste Schritt; das
verändert aber die Interrupt-Belegung des LIN-Kerns und müsste dann gesondert bewertet werden.

**Zugriffsschutz.** Der Updater prüft **nicht, wer ihn auslöst**, und das Image ist **nicht signiert**. Das Update lässt sich
per RS485-Kommando auslösen (jeder, der den RS485-Bus erreicht), über die USB-Konsole (jeder mit USB-Zugang) und, wenn `ota.mqtt` an ist,
per MQTT (jeder, der auf `<base>/ota/start` schreiben darf). Dessen Zugang sollte beschränkt werden (Broker-ACL, Authentifizierung). Secure Boot und Flash-Verschlüsselung
sind nicht aktiviert.

**Speicher.** Der Pull-Download läuft mit TLS in einem Task mit 8 KB Stack. Wie viel Heap dabei neben WLAN und einer
ggf. gleichzeitigen TLS-MQTT-Verbindung frei bleibt, habe ich nicht gemessen.

**Grenzen von Rollback.** Das neue Image wird nur zurückgenommen, wenn der Gesundheitscheck scheitert oder die
Firmware vor der Bestätigung neu startet. Ein Fehler, der erst später auftritt, wird nicht automatisch
zurückgenommen. `ota_rollback_and_reboot()` kann das von Hand auslösen, sofern ein gültiger Vorgänger vorhanden ist.

## 9. Test mit eigenem Server

Für Tests mit dem privaten Repository: **A** (mit Token, per USB geflasht) führt das Update aus, **B** ist das Release-Image (aus dem Workflow, Token leer). Zum Wiedererkennen unterscheiden sich A und B in `PROJECT_VER` (`CMakeLists.txt`, sichtbar als MQTT `info/version` und als `sw_version` in Home Assistant). Mit eigenem https-Server statt GitHub: Token leer und `LBA_OTA_URL = https://…`.

* **Erster Flash komplett per USB** (siehe [README](../README.md)): Die Rollback-Option steckt im Bootloader und wirkt erst danach.
* **https:** funktioniert mit einem Server, dessen Zertifikat von einer öffentlichen CA stammt (CA-Bündel); ein selbstsigniertes Zertifikat wird abgelehnt.
* **Größe:** das Image muss in einen Slot passen (0x1F0000 = 2.031.616 Byte).
* **Geprüft wird nur der Projektname** (`CONFIG_LBA_OTA_REQUIRE_PROJECT_NAME`), nicht die Version: dasselbe Image lässt sich also erneut einspielen.
* **Rollback ohne Codeänderung:** Direkt nach dem OTA-Neustart (vor `Neues Image bestätigt`, 30 s) `reboot` eingeben, der Bootloader startet wieder den alten Slot.
* Der RS485-Befehlsablauf steht in [RS485.md](RS485.md), die Statusabfrage zeigt das Testwerkzeug. `tools/rs485_test.py <port> ota [cancel=<Prozent>]` zeigt den OTA-Status zyklisch und bricht auf Wunsch bei einem Prozentwert ab.

## 10. Stand und offene Punkte

**Umgesetzt:**

* Auslöser per RS485: `#:CO>#` startet das Update, `#:CO<#` bricht ab, `#:CO#` meldet Status und Fortschritt (Codierung in [RS485.md](RS485.md)). Testwerkzeug: `tools/rs485_test.py <port> ota`.
* Auslöser per USB-Konsole: `ota`, `ota start`, `ota cancel` (Abschnitt 3.1).
* Auslöser per MQTT (nur mit `ota.mqtt`): Buttons und Status-Sensoren in Home Assistant, Topics `<base>/ota/start`, `<base>/ota/cancel`, `<base>/info/ota*` (Abschnitt 3.1).
* Quelle: direkter https-Link oder GitHub-API mit Token (Abschnitt 6). Sie steht fest in der Firmware (`LBA_OTA_URL` bzw. `LBA_GITHUB_*`), nur das Token lässt sich zur Laufzeit setzen (`cfg set ota.token`).
* WLAN (und damit OTA) lässt sich zur Laufzeit ein-/ausschalten, auch ohne USB per `#:CW>#`/`#:CW<#`; `wifi.enable` ist persistent (siehe [USB_DEBUGGER.md](USB_DEBUGGER.md)). Bei laufendem OTA ist Ausschalten nicht möglich, erst abbrechen.
* Die Image-Version (`PROJECT_VER`) steht über MQTT unter `<base>/info/version` ([MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md)), die Adapter-Version (`LBA_ADAPTER_VERSION`) als `hw_version` in Home Assistant.
* Die Konfiguration (auch `id.suffix`, `ota.mqtt`, `ota.token`) liegt im NVS außerhalb der OTA-Slots und bleibt bei einem Update erhalten.

**Offen:**

* Eine `update`-Entity in Home Assistant mit „neue Version verfügbar“ (der Adapter müsste dafür die neueste Version abfragen).
* Versions-/Downgrade-Schutz, Signierung der Images.
