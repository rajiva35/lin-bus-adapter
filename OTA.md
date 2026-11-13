# OTA-Update

Die Firmware kann sich selbst über WLAN aktualisieren, ausschließlich per **Pull**: Die Firmware lädt das Image von
einer URL. Einen Push (Upload auf den ESP) gibt es nicht. **Was das Update auslöst, ist noch nicht festgelegt.**
Geplant sind MQTT und das RS485-Interface; beide rufen dieselbe Funktion `ota_start_url()` auf. **Ohne einen solchen
Auslöser tut der Updater im laufenden Betrieb nichts.** Voraussetzung ist eine bestehende WLAN-Verbindung; WLAN selbst
soll später per Konfiguration aktivierbar sein.

> **Teststand:** Die Logik des Updaters ist auf dem Host mit Fakes der ESP-IDF-API getestet (71 Prüfungen:
> Erfolgsablauf, falsches Projekt, Fehlerpfade des Downloads, fehlschlagende Image-Prüfung, Busy-Flag, Abbruch,
> Rollback-Entscheidung). Mutationstests mit absichtlich eingebauten Fehlern (Image-Prüfung, Abbruchlogik) wurden vom
> Test erkannt.
> **Nicht getestet:** Build mit echtem ESP-IDF, echtes Flashen/OTA, tatsächlicher Rollback im Bootloader, Verhalten der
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

Platz: Das gemeldete Image (1.129.241 Byte) belegt 55,6 % eines Slots, rund 902 KB sind frei.

## 2. Einmalig einrichten (per USB)

Bootloader (Rollback-Option) und Partitionstabelle ändern sich. Das geht **nur per USB**:

```bash
rm sdkconfig               # WICHTIG: sdkconfig.defaults wird nur ausgewertet, wenn es keine sdkconfig gibt
idf.py build               # am Ende: "Smallest app partition is 0x1f0000 bytes" prüfen
idf.py flash               # schreibt Bootloader + Partitionstabelle + App
```

Ohne `rm sdkconfig` bleibt die alte Partitionstabelle („Single factory app“) aktiv. Der Inhalt von `nvs` bleibt
erhalten, solange Offset und Größe gleich geblieben sind; im Zweifel `idf.py erase-flash` vor dem Flashen (löscht
dann auch NVS).

Danach funktioniert das normale Flashen aus VS Code weiter (siehe 6).

## 3. Wie ein Update abläuft

1. Ein Auslöser (z. B. MQTT-Befehl oder RS485-Kommando) ruft `ota_start_url(url)` auf. Der Aufruf kehrt sofort zurück,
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

Der Gesundheitscheck verlangt bewusst **nicht**, dass WLAN oder MQTT laufen, weil beides später abschaltbar sein
soll. Ob das neue Image die LIN-Kommunikation tatsächlich korrekt führt, prüft er nicht (ob der CP Plus anfragt,
hängt vom Fahrzeug ab). Wer das will, ergänzt es im Lambda in `app_main`.

Die Bestätigung betrifft nur OTA-Updates. Ein per USB geflashtes Image gilt nach meiner Annahme nicht als „zu prüfen“ (nicht an Hardware geprüft); der Code bestätigt nur, wenn die IDF den Zustand „zu prüfen“ meldet.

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

**Zwei Auslöser gleichzeitig (z. B. MQTT und RS485):** Nur der erste Aufruf von `ota_start_url()` startet ein Update.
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
Ein RS485- oder MQTT-Handler ruft nur `ota_start_url()` auf und liest den Fortschritt über Status bzw. Callback.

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

## 6. Normales Flashen funktioniert weiter

OTA ersetzt USB nicht, es kommt dazu:

* `idf.py flash` / Flash-Button in VS Code: schreibt Bootloader, Partitionstabelle und App und startet danach aus
  `ota_0`. Nach meinem Wissen wird dabei auch die Slot-Auswahl in `otadata` zurückgesetzt (nicht an Ihrer
  Konfiguration geprüft).
* `idf.py app-flash`: schreibt nur die App. Ausreichend, solange sich Partitionstabelle und Bootloader nicht geändert
  haben.
* Nach jeder Änderung an `partitions.csv` oder den Bootloader-Optionen: vollständig flashen.
* Konsole: UART0 (USB), LIN: UART2. Beides ist unabhängig.

## 7. Wichtige Einschränkungen und Risiken

**LIN während des Updates.** Beim Schreiben und Löschen des Flashs wird der Flash-Cache kurzzeitig abgeschaltet. Der
UART-Interrupt des LIN-Kerns liegt nicht im IRAM (`CONFIG_UART_ISR_IN_IRAM` ist nicht gesetzt, damit das
Zeitverhalten unverändert bleibt). Während eines Updates können deshalb LIN-Frames verloren gehen oder verspätet
bearbeitet werden. Wie `esp_https_ota` das Löschen und Schreiben der Sektoren zeitlich verteilt, habe ich nicht
geprüft, und Messwerte dazu habe ich nicht. Empfehlung: Updates nur bei ruhender Heizung ausführen und beim ersten echten Versuch beobachten
(`lin/cp_plus_connected`, Log). Zeigt sich ein Problem, wäre `CONFIG_UART_ISR_IN_IRAM` der nächste Schritt; das
verändert aber die Interrupt-Belegung des LIN-Kerns und müsste dann gesondert bewertet werden.

**Zugriffsschutz.** Der Updater prüft **nicht, wer ihn auslöst**, und das Image ist **nicht signiert**. Sobald ein
MQTT-Befehl oder ein RS485-Kommando das Update auslösen kann, kann es jeder, der diesen Weg erreicht. Für den späteren
Auslöser sollte der Zugang beschränkt werden (Broker-ACL, Authentifizierung). Secure Boot und Flash-Verschlüsselung
sind nicht aktiviert.

**Speicher.** Der Pull-Download läuft mit TLS in einem Task mit 8 KB Stack. Wie viel Heap dabei neben WLAN und einer
ggf. gleichzeitigen TLS-MQTT-Verbindung frei bleibt, habe ich nicht gemessen.

**Grenzen von Rollback.** Das neue Image wird nur zurückgenommen, wenn der Gesundheitscheck scheitert oder die
Firmware vor der Bestätigung neu startet. Ein Fehler, der erst später auftritt, wird nicht automatisch
zurückgenommen. `ota_rollback_and_reboot()` kann das von Hand auslösen, sofern ein gültiger Vorgänger vorhanden ist.

## 8. Noch offen

* **Test mit eigenem Server:** `tools/ota_slow_server.py` (gedrosselt, für Abbruchtests) und `tools/rs485_test.py <port> ota`; Ablauf in der Hardwaretest-Checkliste (Abschnitt 5a). `http://` braucht in ESP-IDF `CONFIG_ESP_HTTPS_OTA_ALLOW_HTTP` (nur Test).
* **Erledigt (RS485):** `#:CO>#` startet das Update, `#:CO<#` bricht ab, `#:CO#` meldet Status und Fortschritt (Codierung in `LIN_MASTER.md`,
  Abschnitt 5). Die URL steht fest in der Firmware (`CONFIG_LBA_OTA_URL`, Standard ist der ungültige Platzhalter `http://OTA-URL.de`),
  es gibt keinen Weg, sie zur Laufzeit zu ändern. Noch offen: Auslöser per MQTT und Statusmeldungen (`ota/…`-Topics o. ä.).
* **Erledigt:** WLAN (und damit OTA) lässt sich zur Laufzeit ein-/ausschalten, auch ohne USB per `#:CW>#`/`#:CW<#`; `wifi.enable` ist
  persistent (siehe `CONFIG.md`). Bei laufendem OTA ist Ausschalten nicht möglich, erst abbrechen.
* Versionsanzeige über MQTT (aktuell nur im Log).
* Versions-/Downgrade-Schutz, Signierung der Images.

## Test mit eigenem Server

Die URL steht fest in der Firmware (`LBA_OTA_URL`, menuconfig unter *LIN-Bus-Adapter → OTA*). Für Tests baust du zwei Images mit derselben Test-URL
(`http://<pc-ip>:8000/lin_bus_adapter.bin`): **A** wird per USB geflasht und führt das Update aus, **B** liegt auf dem Server. Für B ändere zum
Wiedererkennen `LBA_ADAPTER_VERSION` in `main/lba_version.h` (sichtbar als MQTT `info/version`).

* **Erster Flash komplett per USB** (`idf.py flash`): Die Rollback-Option steckt im Bootloader und wirkt erst danach.
* **http:// statt https://:** ESP-IDF lehnt `http://` ab, solange `CONFIG_ESP_HTTPS_OTA_ALLOW_HTTP` nicht gesetzt ist (menuconfig, *Component config →
  ESP HTTPS OTA*; Name aus der Erinnerung, nicht gegen die IDF geprüft). Nur für das Testimage A setzen, nie für die Auslieferung. Mit https://
  funktioniert ein Server, dessen Zertifikat von einer öffentlichen CA stammt (CA-Bündel); ein selbstsigniertes Zertifikat wird abgelehnt.
* **Server:** `python3 -m http.server 8000` im Ordner `build/`, oder gedrosselt für Abbruch-Tests `python3 host_test/tools/ota_slow_server.py build/lin_bus_adapter.bin 150 8000`.
* **Größe:** das Image muss in einen Slot passen (0x1F0000 = 2.031.616 Byte).
* **Geprüft wird nur der Projektname** (`CONFIG_LBA_OTA_REQUIRE_PROJECT_NAME`), nicht die Version: dasselbe Image lässt sich also erneut einspielen.
* **Rollback ohne Codeänderung:** Direkt nach dem OTA-Neustart (vor `Neues Image bestätigt`, 30 s) `reboot` eingeben, der Bootloader startet wieder den alten Slot.
* Der RS485-Befehlsablauf steht in `LIN_MASTER.md`, die Schritt-für-Schritt-Prüfung in der Hardwaretest-Checkliste. `host_test/tools/rs485_test.py poll` zeigt den
  OTA-Status zyklisch.

