# Sprachen der Firmware

[🇩🇪 Deutsch](LANGUAGE.md) | [🇬🇧 English](LANGUAGE.en.md)

Die Firmware gibt ihre Laufzeittexte (Konsole, `help`, Fehlermeldungen, Log) in der Sprache aus, die beim Bauen gewählt wurde. Verfügbar: **Englisch (`en`)** und **Deutsch (`de`)**. Es gibt keine Standardsprache: Man wählt die Sprache bei der Erstinstallation (passende Datei aus dem Release) und das Gerät bleibt bei OTA-Updates dabei. Diese Seite erklärt, wie das aufgebaut ist und wie man eine **neue Sprache** hinzufügt (Abschnitt 3). Englische Fassung: [LANGUAGE.en.md](LANGUAGE.en.md).

## 1. Wie es funktioniert

| Baustein | Datei | Aufgabe |
|---|---|---|
| Sprachwahl | `main/Kconfig.projbuild` (Menü *Language*) | `choice LBA_LANGUAGE` (je Sprache ein `LBA_LANGUAGE_<CODE>`) und `LBA_LANGUAGE_CODE` (z. B. `"en"`, folgt der Auswahl) |
| Texttabellen | `components/lba_text/include/lba_text_<code>.h` | je Sprache eine Datei, darin für jeden Text `#define LBA_T_<NAME> "..."` |
| Auswahl beim Übersetzen | `components/lba_text/include/lba_text.h` | bindet je nach `CONFIG_LBA_LANGUAGE_<CODE>` die passende Tabelle ein |
| Benutzung im Code | `main/`, `components/lin_master/` | statt eines Stringliterals steht `LBA_T_<NAME>`, z. B. `ESP_LOGW(TAG, LBA_T_WIFI_STOPPED)` oder `con.print(LBA_T_ROLE_SAVE_FAILED)` |
| Build-Overlay | `sdkconfig.defaults.<code>` | setzt `CONFIG_LBA_LANGUAGE_<CODE>=y` für diese Sprache (eine Datei je Sprache, auch für Englisch) |
| Release | `.github/workflows/release.yml` | baut je Sprache ein OTA-Image und ein Gesamtimage (Matrix `lang`) |
| Prüfung | `tools/check_texts.sh` | prüft alle Tabellen gegeneinander (läuft auch in `host_test/run_tests.sh`) |
| Prüfung Anleitungen | `tools/check_doc_language.sh` | prüft, dass deutsche Anleitungen (`*.md`) die **deutschen** und englische (`*.en.md`) die **englischen** Konsolenmeldungen zeigen; der Befehl selbst bleibt englisch (läuft auch in `run_tests.sh`) |

Die `choice` in Kconfig braucht technisch einen Vorgabewert (`LBA_LANGUAGE_EN`). Er gilt nur für einen lokalen Build ganz ohne Overlay und ist keine Standardsprache der Releases. Welche Sprache gebaut wurde, zeigen das Build-Log („Firmware language: …“) und der Befehl `status` (Zeile `Firmware`).

Texte sind Makros mit Stringliteral. Dadurch kennt der Compiler die printf-Formate weiter (`-Wformat`), und es kostet keinen Speicher für Sprachen, die nicht gebaut werden.

**Release-Assets.** Je Sprache entstehen zwei Dateien: `lin_bus_adapter-<code>.bin` (OTA-Image) und `lin_bus_adapter-full-<code>.bin` (Gesamtimage für die Erstinstallation per USB, Adresse `0x0`). Ein Gerät lädt bei einem OTA-Update immer das Asset **seiner eigenen Sprache** (`LBA_GITHUB_ASSET_PREFIX` + `-` + `LBA_LANGUAGE_CODE` + `.bin`) und bleibt so in seiner Sprache. Ein Sprachwechsel geht nur per USB-Flash. Details: [OTA.md](OTA.md), Abschnitt „Sprachen und Asset-Namen“.

## 2. Was übersetzt wird und was nicht

**Übersetzt** werden alle Texte, die die Firmware zur Laufzeit für Menschen ausgibt: Konsolenausgaben und `help`-Zeilen, Hinweise und Schlüsselbeschreibungen von `cfg`, Fehler- und Prüfmeldungen, alle `ESP_LOGx`-Meldungen von `main/` und `components/lin_master/`. Die Menü- und Hilfetexte in den Kconfig-Dateien sind einsprachig Englisch und gehören nicht zu den Tabellen.

**Nicht übersetzt** werden Dinge, die Schnittstelle sind: Befehlsnamen (`status`, `cfg`, `lin tx` ...), `cfg`-Schlüssel (`wifi.ssid`), MQTT-Topics und -Payloads, Home-Assistant-Entitäten, RS485-Befehle, die Rollennamen `master`/`slave`, die Statusnamen des LIN-Masters (`ok`, `timeout` ...). Ebenfalls unverändert bleibt Fremdcode: `components/truma_inetbox/` (LIN-Kern) und `components/esphome_compat/` geben ihre englischen Meldungen aus, die Kommentare im Quelltext sind deutsch.

**Eingaben** sind sprachneutral: `cfg set` akzeptiert für Schalter `on/off/1/0/true/false` und `an/aus/ja/nein` in jeder Sprachvariante. Eine neue Sprache darf in `main/config.cpp` (Funktion zum Lesen von Schaltern) eigene Wörter ergänzen, muss aber nicht.

### Regeln für gute Texte

1. **Sinngemäß übersetzen, nicht Wort für Wort.** Fachbegriffe bleiben, wie Entwickler sie kennen: *stack, heap, debug, log, slot, image, token, broker, task, watchdog, panic, brownout, timeout, baud, break, delimiter, checksum* und ähnliche. „Console stack: at least 4144 of 8192 bytes free“ heißt deutsch „Console-Stack: mindestens 4144 von 8192 Byte frei“, nicht „Konsolen-Stapel“. Maßstab: Würde ein Entwickler dieser Sprache das englische Wort statt der Übersetzung erwarten, bleibt das englische Wort.
2. **Platzhalter bleiben in derselben Reihenfolge.** Die Argumente stehen im Code fest, `%d` und `%s` dürfen weder vertauscht noch weggelassen werden. Positionsangaben wie `%1$s` bitte nicht verwenden. Muss der Satzbau anders sein, den Satz umformulieren. `tools/check_texts.sh` meldet jede Abweichung (Anzahl, Art, Reihenfolge).
3. **Zeilenumbrüche am Anfang oder Ende** (`\n`) und Leerzeichen am Rand (`" Zeichen)"`) gehören zur Formatierung der Ausgabe und bleiben erhalten. Das Skript prüft die `\n`.
4. **Kurz und sachlich**, im Stil der vorhandenen Texte. Meldungen enthalten, wenn möglich, was zu tun ist (`cfg save`, `reboot`), und nennen Befehle und Schlüssel unverändert.
5. **Zeichensatz UTF-8.** Sonderzeichen erscheinen auf der seriellen Konsole nur, wenn das Terminal UTF-8 kann. Bei Sprachen mit anderen Schriften vorher auf dem Gerät ausprobieren.
6. **Begriffe der vorhandenen Sprachen** (zur Orientierung): WLAN = Wi-Fi, Neustart = restart (der Befehl heißt weiter `reboot`), Werkseinstellungen = factory settings, gespeichert/ungespeichert = saved/unsaved, Konsole = console, Netzwerk-Worker = network worker, Observer-Modus = observer mode.

## 3. Neue Sprache hinzufügen

Beispiel: Französisch, Code `fr`. Der Code ist das Sprachkürzel nach ISO 639-1 in Kleinbuchstaben. Er steht später im Dateinamen der Release-Assets. Es sind **fünf Dateien** anzufassen, sonst nichts:

**Schritt 1: Kconfig** (`main/Kconfig.projbuild`, Menü *Language*). In der `choice LBA_LANGUAGE` einen Eintrag ergänzen, und im Wert `LBA_LANGUAGE_CODE` eine Zeile **vor** `default "en"`:

```
        choice LBA_LANGUAGE
            ...
            config LBA_LANGUAGE_FR
                bool "Français"
        endchoice
        config LBA_LANGUAGE_CODE
            string
            default "de" if LBA_LANGUAGE_DE
            default "fr" if LBA_LANGUAGE_FR
            default "en"
```

**Schritt 2: Texttabelle.** `components/lba_text/include/lba_text_en.h` nach `lba_text_fr.h` kopieren und **nur die Werte** (den Text in Anführungszeichen) übersetzen, nie die Makronamen:

```
#define LBA_T_WIFI_STOPPED "Wi-Fi stopped"      ->   #define LBA_T_WIFI_STOPPED "Wi-Fi arrêté"
```

**Schritt 3: Auswahl.** In `components/lba_text/include/lba_text.h` einen Zweig ergänzen:

```
#elif defined(CONFIG_LBA_LANGUAGE_FR)
#include "lba_text_fr.h"
```

**Schritt 4: Overlay.** Datei `sdkconfig.defaults.fr` im Projektstamm mit dem Inhalt `CONFIG_LBA_LANGUAGE_FR=y` (Vorlage: `sdkconfig.defaults.de`; jede Sprache hat ihre eigene Datei).

**Schritt 5: Release-Workflow.** In `.github/workflows/release.yml` den Code in die Liste der Matrix aufnehmen: `lang: [en, de, fr]`. Der Workflow hängt das Overlay selbst an (`sdkconfig.defaults.<code>`), prüft nach dem Build den Sprachcode und veröffentlicht `lin_bus_adapter-fr.bin` und `lin_bus_adapter-full-fr.bin` zusammen mit den anderen Sprachen. Wichtig: das Release entsteht erst, wenn **alle** Sprachen gebaut wurden.

Nichts weiter nötig: CMake (die Komponente `lba_text` enthält nur Header), die Host-Tests und der Syntaxcheck sind sprachgenerisch und erfassen neue `lba_text_<code>.h` automatisch. Optional: in den Dokumenten die Sprache erwähnen (README, diese Seite).

### Prüfen

```bash
bash tools/check_texts.sh             # gleiche Texte und printf-Platzhalter wie Englisch, keine toten Einträge
bash tools/check_doc_language.sh     # Konsolenmeldungen in den Anleitungen in der Sprache der Anleitung
bash host_test/syntax_check_main.sh   # übersetzt die ESP-Dateien einmal je Sprache (kein Ersatz für einen echten IDF-Build)
bash host_test/run_tests.sh           # Host-Tests (laufen fest auf Englisch, rufen check_texts.sh mit auf)
```

Lokal bauen (alte `sdkconfig` vorher löschen, sonst werden die Overlay-Werte nicht übernommen):

```bash
rm -f sdkconfig
idf.py -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.fr" build
grep LBA_LANGUAGE sdkconfig           # CONFIG_LBA_LANGUAGE_FR=y und CONFIG_LBA_LANGUAGE_CODE="fr"
```

Danach auf dem Gerät `status`, `help`, `cfg list` und eine Fehlermeldung (z. B. `cfg set wifi.enable maybe`) ansehen: Sieht die Ausgabe sauber aus (Umlaute, Spaltenbreite, Satzbau)?

## 4. Texte im Code ändern oder ergänzen

* **Nie ein Stringliteral für einen Text direkt in den Code schreiben**, sondern ein Makro `LBA_T_<NAME>` anlegen: erst in `lba_text_en.h`, dann in jeder anderen Sprachdatei (in derselben Reihenfolge, die Namen beginnen mit dem Bereich: `LIN_`, `CFG_`, `CC_` (cfg-Befehl), `OTA_`, `NET_`, `WIFI_`, `MQTT_`, `GH_` (GitHub), `ST_` (status), `ROLE_` ...).
* Verwendung als Format: `ESP_LOGW(TAG, LBA_T_MAIN_ROLE_SLAVE, uart, tx, rx);` Zum Verketten mit Variablen `std::string(LBA_T_X) + wert` oder zwei Makros hintereinander (`LBA_T_CFG_SAVE_KEY_A` + Name + `LBA_T_CFG_SAVE_KEY_B`), wenn die Variable mitten im Satz steht.
* Jedes Makro muss im Code benutzt werden und umgekehrt. `tools/check_texts.sh` meldet fehlende, überzählige und ungenutzte Einträge.
* **Host-Tests** prüfen Textteile auf Englisch (`has("Usage: lin tx")`). Prüfe in Tests Textfragmente nur dort, wo der Text selbst Teil des Verhaltens ist, und beachte: Ein verneinter Test (`!has("...")`) wird bei einer Textänderung unbemerkt wirkungslos, deshalb nach Textänderungen die verneinten Prüfungen mit ansehen.
* Gehört ein Text zu einer Schnittstelle (Topic, Schlüssel, Befehl), gehört er **nicht** in die Tabelle.

## 5. Übersetzung der Dokumentation

Die Dokumente in `docs/` gibt es als Deutsch (`NAME.md`) und Englisch (`NAME.en.md`). In den deutschen Dokumenten steht alles, was die deutsche Firmware ausgibt, auf Deutsch (Meldungen, Beispielausgaben), in den englischen Dokumenten auf Englisch, jeweils so, wie die Firmware es ausgibt. Ändert sich ein Text in `lba_text_<code>.h`, muss er auch in den Dokumenten der betreffenden Sprache nachgezogen werden (im Ordner `docs/` nach dem alten Text suchen). Weitere Sprachen der Dokumentation sind unabhängig von der Firmware-Sprache und derzeit nicht vorgesehen.
