# BT-Devices (Bluetooth Low Energy)

[🇩🇪 Deutsch](BT_DEVICES.md) | [🇬🇧 English](BT_DEVICES.en.md)

BT-Devices sind die **dritte Gerätekategorie** neben den [Master-Devices](MASTER_DEVICES.md) und den [Slave-Devices](SLAVE_DEVICES.md). Sie hängen **nicht am LIN-Bus**, sondern sprechen
Geräte über Bluetooth Low Energy (BLE) an: entweder mit einer Verbindung (zum Beispiel ein Kühlgerät mit Bluetooth-Schnittstelle) oder passiv, indem sie nur die Werbepakete von
Sensoren mitlesen. Sie laufen **in jeder Rolle** (Master oder Slave), auch neben dem einen Slave-Device, und es dürfen **mehrere BT-Devices gleichzeitig** laufen.

| | Master-Device | Slave-Device | BT-Device |
|---|---|---|---|
| Anbindung | LIN-Bus, Adapter ist Master | LIN-Bus, Adapter ist Slave oder Beobachter | Bluetooth Low Energy |
| Rolle | nur Master | nur Slave | **beide** |
| gleichzeitig | mehrere (wenn sie zusammenpassen) | höchstens eins | **mehrere** (Grenzen siehe Abschnitt 3) |
| Schalter | `dev.<id>` | `dev.<id>` | `dev.<id>` und `<id>.mac` |
| MQTT | `<base>/master/<id>/…` | `<base>/slave/<id>/…` | `<base>/bt/<id>/…` |
| RS485 | `CM` | `CS` | `CA` (mit Kommandos) und `Ca` (nur Daten) |
| Busfehler | `<base>/master/<id>/lin/bus_fault` | `<base>/slave/<id>/lin/bus_fault` | `<base>/bt/<id>/bus_fault` |

Welche BT-Devices die Firmware kennt, zeigt `bt list`. Jedes Gerät hat ein eigenes Kapitel mit seinen Werten, Funktionen und Einstellungen:

| Gerät | Kennung | Art | RS485 | Kapitel |
|---|---|---|---|---|
| Ruuvi-Sensoren (bis 8) | `ruuvi` | passiv | `Ca` 1 | [BT_RUUVI.md](BT_RUUVI.md) |
| Reifendrucksensoren (bis 8) | `tpms` | passiv | `Ca` 2 | [BT_TPMS.md](BT_TPMS.md) |
| Victron-Geräte (bis 8) | `victron` | passiv | `Ca` 3 | [BT_VICTRON.md](BT_VICTRON.md) |
| Rotarex DIMES / SRG WAVE (bis 8) | `dimes` | passiv | `Ca` 4 | [BT_GAS.md](BT_GAS.md) |
| Mopeka Pro (bis 8) | `mopeka` | passiv | `Ca` 5 | [BT_GAS.md](BT_GAS.md) |
| Mopeka Standard (bis 8) | `mopeka_std` | passiv | `Ca` 6 | [BT_GAS.md](BT_GAS.md) |
| Senso4s Flaschenwaagen (bis 8) | `senso4s` | passiv | `Ca` 7 | [BT_GAS.md](BT_GAS.md) |
| Govee-Thermometer (bis 8) | `govee` | ohne Verbindung, aktiver Scan | `Ca` 8 | [BT_GOVEE.md](BT_GOVEE.md) |
| Truma LevelControl (bis 8) | `truma_lc` | kurze Verbindung je Messung, zusammen ein Platz | `Ca` 9 | [BT_GAS.md](BT_GAS.md) |
| Truma Cooler C44 | `cooler_c44` | verbunden | `CA` 1 | [BT_COOLER.md](BT_COOLER.md) |
| Truma Cooler C69, C96 | `cooler_c69` | verbunden | `CA` 2 | [BT_COOLER.md](BT_COOLER.md) |
| Dometic FreshJet FJX4, FJX7, FJZ7 | `freshjet` | verbunden | `CA` 3 | [BT_FRESHJET.md](BT_FRESHJET.md) |

## 1. BT-Device einschalten

Ein BT-Device braucht die **MAC-Adresse** des Geräts, das es ansprechen soll (`AA:BB:CC:DD:EE:FF`). Die Reihenfolge ist wichtig: Ohne gültige MAC lehnt `cfg set dev.<id> on` ab.

1. **MAC finden:** `bt scan` sucht 8 s lang nach BLE-Geräten in der Umgebung (`bt scan 20` länger, 1..30 s) und zeigt MAC, Signalstärke, Namen und ob das Gerät verbindbar ist. Adressen, die schon einem Gerät zugeordnet sind (`<id>.mac`), tragen den Hinweis `eingerichtet: ruuvi 1` (Gerät und Platz, bei ausgeschaltetem Gerät zusätzlich `(dev.ruuvi aus)`): Geräte ohne Hinweis sind neu.
   Ein Gerät, das gerade anderswo verbunden ist (zum Beispiel mit einer Handy-App), **wirbt nicht** und erscheint deshalb nicht: die App vorher trennen. Das stärkste Signal steht oben.
2. **MAC setzen:** `cfg set <id>.mac AA:BB:CC:DD:EE:FF`
3. **Einschalten:** `cfg set dev.<id> on`, danach `cfg save` und `reboot`.
4. **Prüfen:** `bt list <id>` zeigt den Zustand und je MAC, ob das Gerät beworben hat, ob die Verbindung steht und wann der nächste Versuch kommt.

Der Bluetooth-Stack startet **erst**, wenn ein BT-Device aktiv ist oder `bt scan` benutzt wird, und läuft dann bis zum nächsten Neustart. Wer keine BT-Devices benutzt, bezahlt zur Laufzeit nichts.

## 2. Arten

| Art | Was es tut | Verbindungsplatz |
|---|---|---|
| **verbindend** | baut eine GATT-Verbindung zum Gerät auf, fragt es ab und schickt Kommandos | ja, einen je MAC |
| **passiv** | liest nur die Werbepakete des Geräts mit, nichts wird gesendet | nein |

Der **BT-Host** hinter allen Geräten kümmert sich um Scan, Verbindungsaufbau und Wiederverbinden; die Geräte bekommen nur fertige Ereignisse.

* Der Scan läuft **passiv und dauernd**. Werbepakete von Geräten, die zu keinem aktiven BT-Device gehören, werden verworfen.
* Verbindungen werden **nacheinander** aufgebaut (immer nur ein Aufbau zur gleichen Zeit), und **nur wenn das Gerät kurz vorher geworben hat** (höchstens 20 s). So bremst ein fehlendes Gerät den Scan
  der anderen nicht, und ein Gerät, das schon mit jemand anderem verbunden ist und nicht wirbt, wird nicht bestürmt.
* Nach einem Fehler oder Verbindungsverlust wartet der Host 2 s, dann 4, 8, 16, 32 und höchstens 60 s. Eine Verbindung, die mindestens 10 s hielt, setzt die Wartezeit zurück.
* Kommt auf einen Verbindungsaufbau nach 20 s keine Antwort, wird er abgebrochen.

## 3. Wann behindern sich BT-Devices?

Fast nie. Es gibt nur drei Grenzen:

1. **Eine MAC gehört genau einem Gerät.** `cfg set <id>.mac …` lehnt eine MAC ab, die schon ein anderes BT-Device hat.
2. **Verbindungsplätze.** Jede MAC eines verbindenden Geräts belegt eine gleichzeitige Verbindung. Wie viele es gibt, legt `LBA_BT_MAX_CONN` fest (Vorgabe 3, höchstens so viele, wie der Stack hält,
   `CONFIG_BT_NIMBLE_MAX_CONNECTIONS` in `sdkconfig.defaults`). `cfg set dev.<id> on` lehnt ab, wenn die Plätze nicht reichen; beim Start läuft ein Gerät ohne freien Platz nicht (Warnung im Log,
   `bt list`: „kein freier Verbindungsplatz“). Passive Geräte brauchen keinen Platz und sind unbegrenzt (nur durch den RAM).
3. **Das Funkmodul** teilen sich Bluetooth und WLAN; der Scan ist deshalb mit 60 ms alle 100 ms bewusst nicht dauernd offen.

BT-Devices stören **weder Master- noch Slave-Devices**: Es gibt keinen Konflikt wie bei zwei Master-Geräten an derselben Leitung, und das Ein-Gerät-Gebot der Slave-Devices gilt für BT-Devices nicht.
Ein BT-Device einzuschalten schaltet nie ein anderes Gerät aus, und umgekehrt.

## 4. Konfiguration

| Schlüssel | Typ | Bedeutung |
|---|---|---|
| `dev.<id>` | on/off | BT-Device ein/aus, in jeder Rolle (wirkt nach `reboot`) |
| `<id>.mac` | Text | MAC-Adresse des Geräts. Geräte, die mehrere gleiche Geräte bedienen (zum Beispiel mehrere Sensoren), nehmen mehrere MACs, mit Komma getrennt (höchstens 8); wie viele, steht beim Gerät |
| `<id>.<name>` | Zahl | Einstellung eines Geräts (wirkt nach `reboot`), zum Beispiel `ruuvi.interval` (Sekunden zwischen neuen Werten je Sensor, 1..3600, Standard 10); `bt list <id>` zeigt sie mit dem aktuellen Wert |

`cfg set` prüft: MAC-Format (Groß- oder Kleinbuchstaben), keine MAC doppelt (auch nicht in einer Liste), nicht mehr MACs als das Gerät nimmt, keine MAC, die ein anderes BT-Device hat, vor dem
Einschalten eine gültige MAC, eine MAC nicht leeren, solange das Gerät eingeschaltet ist, und die Verbindungsplätze. Weitere Einstellungen eines Geräts stehen bei dem Gerät.

## 5. Konsole `bt`

```
bt                     alle BT-Devices (wie bt list)
bt list                alle BT-Devices: Art, RS485-Adresse, MAC, Zustand
bt list <id>           ein Gerät, dazu je MAC: Verbindung, Signal, letztes Werbepaket
bt scan [Sekunden]     BLE-Geräte in der Umgebung suchen (Vorgabe 8 s, 1..30)
```

**Speicher des Bluetooth-Stacks:** Er belegt etwa 38 KB Heap (gemessen mit passivem Lauschen). Die Puffer sind in `sdkconfig.defaults` auf passives Lauschen (Ruuvi) verkleinert (NimBLE MSYS_1 8 und MSYS_2 12 Blöcke, Adv-Report-Flusskontrolle 50, Duplikat-Cache 20). `status` zeigt bei Log-Stufe `debug` je NimBLE-Puffer die kleinste freie Zahl seit dem Start (`NimBLE msys_2: kleinste freie Zahl 11 von 12`). Bleibt sie unter der Hälfte der Blöcke, den Wert in `sdkconfig.defaults` wieder erhöhen. **Geräte mit Verbindung (Kühler) brauchen mehr: dort erneut messen.**

`cfg list` kennzeichnet BT-Geräte hinter dem Schalter: `(BT-Gerät, passiv: liest Werbepakete)` oder `(BT-Gerät, verbindet sich)`; `status` zeigt eine Zeile `Bluetooth: …` mit dem Zustand des Stacks, den aktiven Geräten und den belegten Verbindungsplätzen.

Zustände in `bt list`: `aus` · `aktiv` · `aktiv, nach Neustart aus` · `an, nach Neustart aktiv` · `an, nicht gestartet (keine MAC-Adresse: <id>.mac setzen)` ·
`an, nicht gestartet (kein freier Verbindungsplatz, Grenze N)`. Verbindungszustände je MAC: `hört zu` (passiv), `wartet auf das Werbepaket des Geräts`, `verbindet`, `verbunden`,
`nächster Versuch in N s`. Der Befehl funktioniert in beiden Rollen. Gehört Bluetooth nicht zum Build (`LBA_BT_ENABLE` aus), gibt es keine BT-Schlüssel und `bt` meldet das.

## 6. MQTT

Jedes aktive BT-Device mit MQTT-Schnittstelle liegt unter **`<base>/bt/<id>/…`** (in Home Assistant als eigenes Gerät `<node_id>_<id>`, verbunden mit dem Adapter). Die Regeln sind die des
Master-Bereichs ([MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md), Abschnitt 10): Befehle auf `…/set`, nicht retained, Werte nur bei Änderung, nach jedem Reconnect vollständig. Dazu:

| Topic | Inhalt |
|---|---|
| `<base>/bt/<id>/bus_fault` | `ON`/`OFF`, retained, nur bei Änderung: BT-Busfehler **dieses** Geräts (siehe Abschnitt 7). Diagnose-Entität in Home Assistant |
| `<base>/bt/bus_fault` | `ON`/`OFF`, retained: **globaler** BT-Busfehler (mindestens ein BT-Device). Nur vorhanden, solange ein BT-Device läuft. HA-Entität „BT bus fault“ am Adapter-Gerät; sie wird entfernt, wenn kein BT-Device mehr läuft |

Das gilt in **jeder Rolle**, auch im Slave-Betrieb mit `inetbox`: Dort übernimmt eine zweite MQTT-Instanz nur die BT-Devices, der Adapter selbst (Status, Adapter-Discovery, Truma-Topics) bleibt bei
der Truma-Bridge. Home-Assistant-Entitäten inaktiver BT-Devices werden entfernt.

Werte mehrerer Sensoren gehen nacheinander hinaus: Ruuvi, TPMS, Govee und die Gassensoren liefern je Abfrage die Messwerte eines Sensors (reihum), und das nächste Gerät kommt erst an die Reihe, wenn der MQTT-Client alles Bisherige angenommen hat. Mit vielen Sensoren dauert es nach dem Verbinden entsprechend etwas länger, bis alle Werte aktuell sind.

## 7. BT-Busfehler und LED

Wie jeder Busteilnehmer hat jedes BT-Device ein **eigenes Fehler-Flag**:

* Es wird gesetzt, wenn **30 s lang kein gültiger Datensatz** vom Gerät kam, gerechnet ab dem Start, solange noch keiner kam. Ein gültiger Datensatz löscht es. Bei verbindenden Geräten heißt das:
  keine Antwort auf die Abfragen, bei passiven: kein Werbepaket. Ein ausgeschaltetes, weit entferntes oder (bei verbindenden Geräten mit nur einer Verbindung) anderswo verbundenes Gerät hält den
  Fehler und damit die LED dauerhaft an.
* Kann der Bluetooth-Stack nicht starten, melden alle BT-Devices nach 30 s einen Fehler.

| Wert | Wo | Bedeutung |
|---|---|---|
| je Gerät | MQTT `<base>/bt/<id>/bus_fault`, RS485 Funktion `0x02` des Geräts | nur dieses Gerät |
| BT gesamt | MQTT `<base>/bt/bus_fault` | mindestens ein BT-Device meldet einen Fehler |
| LIN gesamt | MQTT `<base>/lin/bus_fault`, `lin status` | mindestens ein LIN-Teilnehmer (nur LIN, ohne BT) |
| **LED/Fault-Pin**, RS485 `#:CL#` | | **LIN oder BT**: die LED zeigt nur, dass etwas nicht in Ordnung ist |
| Quelle | RS485 `#:CL1#` und `CA`/`Ca` Adresse 0 Funktion 1 | welche Gruppe bzw. welches Gerät ([RS485.md](RS485.md)) |

## 8. RS485

BT-Devices haben zwei Befehle ([RS485.md](RS485.md), Abschnitt „CA und Ca“): **`CA`** für Geräte, die **Kommandos annehmen**, **`Ca`** für Geräte, die **nur Daten** liefern und keine Einstellungen haben. Jeder
Befehl hat einen eigenen Adressraum 1..14 (ohne 13); die Adresse eines Geräts ist fest. Die Antworten beim Lesen haben einen Rahmen mit Längenbyte, damit ein Gerät beliebig viele Daten
auf einmal liefern kann (zum Beispiel alle Messwerte eines Sensors).

## 9. Build und Speicher

* `LBA_BT_ENABLE` (Kconfig „Bluetooth (BT devices)“, Vorgabe an): Der NimBLE-Stack (nur BLE, nur Central und Observer, siehe `sdkconfig.defaults`) und die BT-Devices gehören zum Build.
  Ohne bleibt die Tabelle leer, es gibt keine BT-Schlüssel, `bt` meldet „nicht Teil dieses Builds“. Dafür auch `CONFIG_BT_ENABLED` aus `sdkconfig.defaults` entfernen.
* `LBA_BT_MAX_CONN` (Vorgabe 3, 1..9): gleichzeitige Verbindungen, begrenzt durch `CONFIG_BT_NIMBLE_MAX_CONNECTIONS`.
* Der Stack kostet Flash und RAM, auch wenn er nie startet (Flash und IRAM) beziehungsweise nur beim Start (Heap). Wer das nicht braucht, schaltet `LBA_BT_ENABLE` aus.
* **IRAM:** Der Bluetooth-Controller des ESP32 belegt viel IRAM; ohne Gegenmaßnahme läuft der Linker über (`section '.iram0.text' will not fit in region 'iram0_0_seg'`). `sdkconfig.defaults` schaltet deshalb die
  IRAM-Optimierungen des WLAN-Treibers ab (`CONFIG_ESP_WIFI_IRAM_OPT`, `CONFIG_ESP_WIFI_RX_IRAM_OPT`; der Adapter braucht den WLAN-Durchsatz nicht) und übersetzt auf Größe (`CONFIG_COMPILER_OPTIMIZATION_SIZE`).
  Nach jeder Änderung an `sdkconfig.defaults` die `sdkconfig` löschen (`rm -f sdkconfig`, siehe [README.md](../README.md)). Reicht das nicht, kommt `CONFIG_FREERTOS_PLACE_FUNCTIONS_INTO_FLASH=y` dazu.

## 10. Ein BT-Device ergänzen

Der Aufbau eines Geräts (Schnittstelle `BtDevice`, Descriptor, Tabelle, Tests) steht in `main/bt_device.h`, `main/bt_registry.h` und `main/bt_devices.cpp`.
