# MQTT-Schnittstelle

[🇩🇪 Deutsch](MQTT_SCHNITTSTELLE.md) | [🇬🇧 English](MQTT_SCHNITTSTELLE.en.md)

Diese Datei beschreibt die komplette MQTT-Schnittstelle des LIN-Bus-Adapters: für die Slave-Devices die iNet-Box-Emulation `inetbox` (Abschnitte 1 bis 9, Topic-Bereich `slave/truma/`) und die Alde-Beobachter (Abschnitt 11), für die Master-Devices Abschnitt 10.

**Topic-Aufbau.** Der Adapter hat ein **Basis-Topic** (Standard `lin_bus_adapter`, fest im Code, `menuconfig` → *LIN-Bus-Adapter (lba)* → *MQTT*;
Broker und Zugangsdaten per `cfg`, siehe [USB_DEBUGGER.md](USB_DEBUGGER.md)). Darunter liegen drei Bereiche, nach Rolle getrennt:

| Bereich | Topic | Inhalt |
|---|---|---|
| Adapter | `<base>/status`, `<base>/info/…`, `<base>/ota/…` | Verfügbarkeit, Image-Version, Rolle, WLAN, Laufzeit, OTA (nur mit `ota.mqtt`). Rollenunabhängig, gibt es auch im Master-Betrieb. |
| Slave | `<base>/slave/<id>/…` | Werte (und, je nach Device, Befehle) eines Slave-Devices. `<id>` ist die Kennung des Devices, **Ausnahme:** die iNet-Box-Emulation `inetbox` liegt unter `<id>` = `truma`; die Alde-Beobachter liegen unter `alde_3020` bzw. `alde_3030p`. Im Slave-Betrieb, die Alde-Beobachter auch in der Master-Rolle mit `alde.tap_pin`. |
| Master | `<base>/master/<id>/…` | Werte und Befehle eines Master-Geräts, z. B. `<base>/master/dom_rc10/…` (Abschnitt 10). Nur im Master-Betrieb und nur für aktive Geräte. |

Die Abschnitte 1 bis 9 beschreiben das Slave-Device **`inetbox`** (Truma iNet Box, kurz „Truma-Bereich“). Alle Topics in den Abschnitten 2 bis 6 sind **relativ zu `<base>/slave/truma/`** angegeben, `heater/room/mode` bedeutet also
`lin_bus_adapter/slave/truma/heater/room/mode`. Die Adapter-Topics sind in Abschnitt 2 ausdrücklich als solche gekennzeichnet. Die Alde-Beobachter
haben eine eigene Kennung (`alde_3020`/`alde_3030p` unter `<base>/slave/<id>/…`), nehmen keine Befehle an und haben ein anderes Topic-Schema (Abschnitt 11); die Master-Devices stehen in Abschnitt 10.

## 1. Grundregeln

| Thema | Regel |
|---|---|
| Zustände lesen | Auf das jeweilige Topic abonnieren. Zustände werden **retained** veröffentlicht (QoS 0), ein neuer Abonnent bekommt also sofort den letzten Wert. |
| Befehle senden | Auf `<topic>/set` veröffentlichen. Zustand und Befehl haben dasselbe Präfix: Zustand `heater/room/mode`, Befehl `heater/room/mode/set`. |
| Befehle **nicht retained** senden | Retained Befehle werden **bewusst ignoriert**. Sonst würde ein retained Befehl bei jedem Reconnect der Bridge erneut ausgeführt. In `mosquitto_pub` also **kein** `-r` bei `/set`. |
| Groß-/Kleinschreibung | Bei Befehlen egal (`HEAT`, `heat`, `Heat`), führende/folgende Leerzeichen werden entfernt. Zustände werden immer kleingeschrieben (Ausnahme: `ON`/`OFF`). |
| Schalter (Binär) | `ON` / `OFF` |
| Zahlen | Dezimalpunkt, ohne Einheit. Ganze Zahlen ohne Nachkommastelle (`22`), sonst eine Stelle (`21.5`). |
| Unbekannt | Ist ein Zahlenwert nicht verfügbar (z. B. Wassertemperatur, solange der CP Plus noch keinen liefert), ist der Payload der Text `unknown`. |
| Temperaturen | °C. Nachkommastellen in Befehlen werden **abgeschnitten** (`22.7` → `22`), wie in der ESPHome-Version. Ausnahme Klimaanlage: dort wird **gerundet**. |
| Verfügbarkeit des Adapters | `<base>/status` ist `online`, solange der Adapter am Broker hängt. Fällt sie aus, setzt der Broker über den Last-Will `offline` (retained, QoS 1). |
| Aktualisierungsrate | Der LIN-Kern meldet neue Zustände im 500-ms-Takt, die Bridge veröffentlicht nur **Änderungen**. |
| Befehlsweg | Ein Befehl wird nicht sofort „gesetzt“, sondern beim nächsten passenden Bus-Zyklus an den CP Plus übertragen. Der **Zustand ändert sich erst, wenn der CP Plus ihn bestätigt** (typisch einige Sekunden). Einzige Ausnahme: die Timer-Parameter (Abschnitt 5). |
| Rückmeldung | Jeder Befehl wird auf `command_result` quittiert (siehe 2). Das heißt nur „angenommen“ bzw. „abgelehnt“, nicht „vom CP Plus bestätigt“. |

### Nach dem Verbinden (Reihenfolge)

1. Die Bridge abonniert alle `…/set`-Topics (26 Stück) und `<discovery-prefix>/status`.
2. `<base>/status` = `online` (retained, QoS 1).
3. Alle bereits ermittelten Home-Assistant-Discovery-Nachrichten.
4. Alle zwischengespeicherten Zustände (kompletter Abgleich nach jedem Reconnect).

Die Heizungs-, Timer- und Uhr-Entities werden erst veröffentlicht, wenn der CP Plus die Geräteliste geliefert hat
(siehe 7).

## 2. System und Diagnose

| Topic | Werte | Beschreibung |
|---|---|---|
| `command_result` | `OK <topic>` oder `ERROR <topic>: <grund>` | **Nicht retained.** Quittung des letzten Befehls. `<topic>` ist der Befehlspfad ohne Basis, z. B. `heater/room/target_temperature/set`. |
| `lin/cp_plus_connected` | `ON`/`OFF` | `ON`, wenn der CP Plus in den letzten 90 s eine Anfrage gestellt hat und kein LIN-Bus-Fehler anliegt. |
| `lin/bus_fault` | `ON`/`OFF` | Busfehler der iNet-Box-Emulation, Diagnose-Entität. Die Alde-Beobachter haben ihren eigenen (Abschnitt 11). `ON`, wenn sich die Truma nicht meldet (wie `lin/cp_plus_connected` = `OFF`) oder der LIN-Stack einen Setup-Fehler hat (siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)). |
| `info/version` | Text | Version der Truma-Anwendungsschicht (`TRUMA_INETBOX_VERSION`), z. B. `1.0.52`. Die Image-Version steht unter `<base>/info/version` (Adapter-Topics, siehe unten). |
| `info/heater_device` | `none`, `combi4`, `vario`, `combi6d`, `other` | Vom CP Plus gemeldeter Heizungstyp. `combi6d` = Combi D (Diesel). |
| `info/aircon_present` | `ON`/`OFF` | Der CP Plus meldet eine Klimaanlage (Aventa). |

**Adapter-Topics** (`<base>/…`, **nicht** unter `slave/truma/`; im Slave- und im Master-Betrieb vorhanden, siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)):

| Topic | Werte | Beschreibung |
|---|---|---|
| `<base>/status` | `online`, `offline` | Verbindungsstatus des Adapters (Last-Will), QoS 1. Gilt als Verfügbarkeit für **alle** HA-Entities. |
| `<base>/info/version` | Text | Version des **Image** laufend, aus `esp_app_desc_t.version` (SemVer, vom Release-Build `PROJECT_VER` gesetzt, z. B. `0.1.5`). |
| `<base>/info/slot` | Text | Aktueller Boot-Slot (`ota_0`, `ota_1`) aus dem OTA-Rollback-Kontext. |
| `<base>/info/fw_status` | Text | Status des laufenden Images: `new`, `pending_verify`, `confirmed`, `invalid` oder `aborted`. |
| `<base>/info/role` | `slave`, `master` | Tatsächlich laufende Rolle am LIN-Bus. |
| `<base>/info/role_requested` | `slave`, `master` | Gewählte Rolle. Weicht sie von `info/role` ab, wurde der Master abgelehnt (Bus-Prüfung) oder ein Neustart steht aus. |
| `<base>/info/ip` | Text | IP-Adresse (alle 10 s geprüft). |
| `<base>/ota/start`, `<base>/ota/cancel` | schreiben | Nur mit `ota.mqtt`: OTA-Update starten/abbrechen, Nutzlast genau `PRESS`, retained wird ignoriert, keine URL im Befehl. Siehe [OTA.md](OTA.md), Abschnitt 3.1. |
| `<base>/info/ota`, `info/ota_progress`, `info/ota_message` | lesen | Nur mit `ota.mqtt`: Zustand (`idle`, `receiving`, `finishing`, `rebooting`, `failed`), Fortschritt 0..100 (5-%-Schritte), Fehlergrund/Ablehnung. |
| `<base>/info/wifi_rssi` | Zahl, dBm | WLAN-Empfang. |
| `<base>/info/uptime` | Zahl, Sekunden | Laufzeit. |
| `<base>/lin/bus_fault` | `ON`/`OFF` | **Globaler LIN-Busfehler (beide Rollen):** mindestens ein **LIN**-Busteilnehmer meldet einen Fehler. Der Fault-Pin (LED) und RS485 `#:CL#` zeigen dagegen LIN **oder** BT (BT: `<base>/bt/bus_fault`). Auslöser: `<base>/master/<id>/lin/bus_fault` (Master-Gerät) bzw. `<base>/slave/truma/lin/bus_fault` (Slave-Device `inetbox`), dazu `<base>/slave/<id>/lin/bus_fault` des Alde-Beobachters (in beiden Rollen, solange er läuft). Gibt es keinen solchen Teilnehmer (zum Beispiel passiver Slave), bleibt der Wert `OFF` und `#:CL#` meldet „nicht verfügbar“. HA-Entität „LIN bus fault“ am Adapter-Gerät. |
| `<base>/bt/bus_fault` | `ON`/`OFF` | **Globaler BT-Busfehler (beide Rollen):** mindestens ein BT-Device meldet einen Fehler (`<base>/bt/<id>/bus_fault`). Nur vorhanden, solange ein BT-Device läuft; die HA-Entität „BT bus fault“ am Adapter-Gerät wird sonst entfernt. Siehe [BT_DEVICES.md](BT_DEVICES.md). |

Fehlertexte in `command_result`:

| Text | Bedeutung |
|---|---|
| `invalid <was> '<wert>'` | Payload nicht erlaubt (Klammer nennt die erlaubten Werte). |
| `not accepted (no CP Plus data / device not ready)` | Der Kern hat den Befehl abgelehnt, meist weil noch keine Statusdaten vom CP Plus vorliegen oder das Gerät nicht gemeldet ist. |
| `timer status not received yet` | Timer-Parameter können erst gesetzt werden, wenn der CP Plus einmal einen Timer-Status geliefert hat. |
| `clock function only available as LIN slave …` | Uhr-Befehle funktionieren nur, solange das Slave-Gerät `inetbox` aktiv ist. |

## 3. Heizung (`heater/…`)

### Raum

| Topic | Richtung | Werte | Beschreibung |
|---|---|---|---|
| `heater/room/current_temperature` | lesen | Zahl oder `unknown` | Ist-Temperatur Raum. |
| `heater/room/target_temperature` | lesen | Zahl | Solltemperatur, **`0` = Raumheizung aus**. |
| `heater/room/target_temperature/set` | schreiben | Zahl | `< 5` (inkl. `0`) = **aus**, `5`…`29` = Soll, `≥ 30` = `30`. |
| `heater/room/mode` | lesen | `off`, `heat` | |
| `heater/room/mode/set` | schreiben | `off`, `heat` | `heat` schaltet bei ausgeschalteter Heizung mit **5 °C** ein; läuft sie schon, passiert nichts. `off` = aus. |
| `heater/room/fan_mode` | lesen | `off`, `low`, `medium`, `high` | Gebläsestufe als Klima-Fassade. |
| `heater/room/fan_mode/set` | schreiben | `off`, `low`, `medium`, `high` | Siehe Tabelle unten. Bei `low`/`medium`/`high` und Solltemperatur `< 5` wird auf **5 °C** angehoben. `off` schaltet die Raumheizung aus. |
| `heater/fan_mode` | lesen | Combi: `off`, `eco`, `high`, `boost`<br>Vario Heat: `off`, `night`, `auto`, `boost` | Gleiche Funktion wie `room/fan_mode`, mit den Originalbezeichnungen. |
| `heater/fan_mode/set` | schreiben | `off`, `eco`/`night`, `high`/`auto`, `boost` | Beide Schreibweisen werden immer akzeptiert. Wirkung wie `room/fan_mode/set`. |

Zuordnung der Gebläsestufen:

| `room/fan_mode` | `fan_mode` Combi | `fan_mode` Vario Heat |
|---|---|---|
| `off` | `off` | `off` |
| `low` | `eco` | `night` |
| `medium` | `high` | `auto` |
| `high` | `boost` | `boost` |

### Warmwasser

| Topic | Richtung | Werte | Beschreibung |
|---|---|---|---|
| `heater/water/current_temperature` | lesen | Zahl oder `unknown` | Ist-Temperatur Boiler. |
| `heater/water/target_temperature` | lesen | `0`, `40`, `60`, `80` | `0` = aus, `40` = Eco, `60` = High, `80` = Boost. |
| `heater/water/target_temperature/set` | schreiben | Zahl | `< 40` = aus, `40`…`59` = 40, `60`…`79` = 60, `≥ 80` = 80 (Boost). Es gibt nur diese vier Stufen. |
| `heater/water/mode` | lesen | `off`, `heat` | |
| `heater/water/mode/set` | schreiben | `off`, `heat` | `heat` schaltet bei ausgeschaltetem Boiler mit **40 °C** ein. |

### Energie

| Topic | Richtung | Werte | Beschreibung |
|---|---|---|---|
| `heater/energy_mix` | lesen | `gas` (bei Combi D `diesel`), `mix_1`, `mix_2`, `electric_1`, `electric_2` | `mix_1`/`electric_1` = 900 W, `mix_2`/`electric_2` = 1800 W. |
| `heater/energy_mix/set` | schreiben | `gas`, `diesel`, `mix_1`, `mix_2`, `electric_1`, `electric_2` | `gas` und `diesel` sind austauschbar (derselbe Wert am Bus). |
| `heater/electric_power_level` | lesen | `0`, `900`, `1800` | Leistungsstufe der Elektro-Heizung in W. |
| `heater/electric_power_level/set` | schreiben | `0`…`1800` | Wird auf `0` / `900` / `1800` abgebildet (`< 900` → 0, `900`…`1799` → 900, `≥ 1800` → 1800). **Kopplung:** Eine Stufe ungleich 0 schaltet von `gas` automatisch auf `mix` (`electric` bleibt `electric`); Stufe `0` erzwingt `gas`. |

Der Kern hält Energiemix und Leistungsstufe immer widerspruchsfrei: `energy_mix/set` mit `mix_*`/`electric_*` setzt die
Stufe, `gas`/`diesel` setzt sie auf 0.

### Binäre Zustände (nur lesen)

| Topic | Bedeutung |
|---|---|
| `heater/room_active` | Raumheizung hat ein Soll. |
| `heater/water_active` | Boiler hat ein Soll. |
| `heater/has_error` | Heizung meldet einen Fehler (Fehlercode ungleich 0). |
| `heater/energy_gas` | Energiemix = Gas/Diesel. (`heater/energy_diesel` ist dasselbe Signal.) |
| `heater/energy_diesel` | s. o. |
| `heater/energy_mix_1` | Mix, 900 W |
| `heater/energy_mix_2` | Mix, 1800 W |
| `heater/energy_electric` | Elektro (jede Stufe) |
| `heater/heating_demand` | *Experimentell.* Heizanforderung aus PID 0x22 (Combi-4-Bus). |
| `heater/mains_power` | *Experimentell.* 230 V vorhanden (PID 0x16, nur Combi-D-Legacy-Protokoll). |

### Diagnose (nur lesen)

| Topic | Werte | Bedeutung |
|---|---|---|
| `heater/error_code` | Zahl | `high × 100 + low` des Fehlercodes, `0` = kein Fehler. |
| `heater/operating_status` | Zahl | Rohwert des Betriebszustands. |
| `heater/operating_status_text` | Text | Betriebszustand als Text (z. B. `OFF`). |
| `heater/heating_mode_raw` | Zahl | Rohwert des Heizmodus. |
| `heater/energy_mix_raw` | Zahl | Rohwert Energiemix (`1` Gas/Diesel, `2` Elektro, `3` Mix). |
| `heater/pid22_byte0`, `heater/pid22_byte1` | Zahl | *Experimentell.* Rohbytes PID 0x22. |
| `heater/vent_mode` | Zahl | *Experimentell.* Gebläsewert aus PID 0x20. |

## 4. Uhr (`clock/…`)

| Topic | Richtung | Werte | Beschreibung |
|---|---|---|---|
| `clock/time` | lesen | `HH:MM:SS` | Uhrzeit, die der CP Plus anzeigt. |
| `clock/sync/set` | schreiben | beliebig (Konvention: `PRESS`) | Schreibt die **ESP-Uhr** sofort in die CP-Plus-Uhr (lokale Zeit). |
| `clock/set_time/set` | schreiben | `HH:MM:SS` (auch `HH:MM` oder `HHMMSS`) | Stellt die ESP-Uhr auf diese Uhrzeit und schreibt sie in den CP Plus. **Funktioniert auch ohne Internet/NTP** (MQTT braucht aber WLAN und Broker; ohne WLAN geht es per RS485, siehe [RS485.md](RS485.md)). Das Datum behält die ESP-Uhr (ohne gültige Uhr dient das Build-Datum als Platzhalter). |
| `clock/set_time` | lesen | `HH:MM:SS` | Zuletzt erfolgreich gesetzte Uhrzeit (Zustand des HA-Textfelds). |
| `clock/from_cp` | lesen | `ON`/`OFF` | Richtung: `ON` = der CP Plus stellt die ESP-Uhr, `OFF` = die ESP-Uhr (SNTP oder gesetzt) stellt den CP Plus (Standard). |
| `clock/from_cp/set` | schreiben | `ON`/`OFF` | Richtung umschalten, **dauerhaft gespeichert** (`clock.from_cp`). Bei `ON` wird SNTP nicht benutzt. |

Die Uhr-Funktionen gibt es nur bei aktivem Slave-Gerät `inetbox` (sonst `command_result` = `ERROR …: clock function only available as LIN slave …`).
In Home Assistant erscheinen *Set Clock* (Textfeld, Muster `HH:MM[:SS]`) und der Schalter *Clock From CP Plus*. Das Textfeld ist bewusst ein `text`-
Entity wie beim Timer; HA kennt inzwischen auch ein MQTT-`time`-Entity, das aber nur in neueren Versionen vorhanden ist. Der Payload `HH:MM:SS`
entspricht dem ISO-Format, das auch ein `time`-Entity senden würde.

Ist die Richtung **ESP → CP Plus** (Standard), synchronisiert die Bridge die CP-Plus-Uhr zusätzlich **automatisch** (der LIN-Kern macht das ca. 30 s nach
der Initialisierung, sobald die Bridge per NTP eine gültige Zeit hat; bei Fehlschlag mit Wiederholungen). Gestellt wird die **lokale Zeit** gemäß Zeitzone
(`cfg set tz …`, Standard aus `menuconfig`). Bei **CP Plus → ESP** übernimmt die ESP-Uhr beim ersten Statusframe und danach bei einer Abweichung ab 2 s die
Zeit des CP Plus. Per RS485 gehen dieselben Funktionen mit `#:Ct…#` ([RS485.md](RS485.md)).

## 5. Timer (`timer/…`)

Der CP Plus braucht Start, Stop und alle Parameter in **einem** Telegramm. Darum arbeitet die Bridge mit
**gestagten Parametern**:

* Die Topics `timer/start`, `stop`, `room_temperature`, `heating_mode`, `water_temperature`, `energy_mix` zeigen
  die Parameter, die beim Aktivieren gesendet werden.
* Ein Befehl auf eines dieser Topics ändert nur den gestagten Wert und wird **sofort optimistisch** im Zustands-Topic
  gespiegelt.
* Ist der Timer **inaktiv**, passiert am Bus nichts. Erst `timer/active/set` = `ON` sendet alle Parameter und
  aktiviert den Timer.
* Ist der Timer **aktiv**, wird jede Parameteränderung **sofort** an den CP Plus gesendet (wie im
  ESPHome-Beispiel).
* Beim ersten Timer-Status des CP Plus werden die gestagten Werte aus dem CP Plus geladen. Läuft der Timer, folgen
  die Werte dem CP Plus (z. B. Änderung am Bedienpanel); nach einer eigenen Änderung werden eintreffende
  Statusmeldungen 5 s lang nicht übernommen, damit die Anzeige nicht zurückspringt.
* Die gestagten Werte liegen im RAM und gehen beim Neustart verloren (danach kommen sie wieder vom CP Plus). Das
  unterscheidet sich vom ESPHome-Beispiel, das sie per `restore_value` im Flash gehalten hat.

| Topic | Richtung | Werte | Beschreibung |
|---|---|---|---|
| `timer/active` | lesen | `ON`/`OFF` | Timer ist im CP Plus aktiv. |
| `timer/active/set` | schreiben | `ON`/`OFF` | `ON` = Parameter senden und aktivieren, `OFF` = Timer deaktivieren. |
| `timer/room_active` | lesen | `ON`/`OFF` | Timer hat ein Raum-Soll. |
| `timer/water_active` | lesen | `ON`/`OFF` | Timer hat ein Boiler-Soll. |
| `timer/start` | lesen | `HH:MM` | |
| `timer/start/set` | schreiben | `HH:MM` (24 h) | |
| `timer/stop` | lesen | `HH:MM` | |
| `timer/stop/set` | schreiben | `HH:MM` (24 h) | |
| `timer/room_temperature` | lesen | Zahl | `0` = Raumheizung im Timer aus. |
| `timer/room_temperature/set` | schreiben | `0`…`30` | `1`…`4` wird vom Kern wie `0` (aus) behandelt, `≥ 30` = 30. |
| `timer/heating_mode` | lesen | Combi: `eco`, `high`, `boost`<br>Vario Heat: `night`, `auto`, `boost` | |
| `timer/heating_mode/set` | schreiben | `eco`, `high`, `night`, `auto`, `boost` | Passend zum Heizungstyp; unpassende Werte ersetzt der Kern durch einen gültigen. |
| `timer/water_temperature` | lesen | `off`, `eco`, `high`, `boost` | Entspricht 0 / 40 / 60 / 80 °C. |
| `timer/water_temperature/set` | schreiben | `off`, `eco`, `high`, `boost`, `0`, `40`, `60`, `80` | |
| `timer/energy_mix` | lesen | wie `heater/energy_mix` | |
| `timer/energy_mix/set` | schreiben | wie `heater/energy_mix/set` | |

Beispiel: Timer 07:00–07:45, Raum 20 °C, Eco, kein Warmwasser, Diesel:

```bash
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/start/set             -m 07:00
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/stop/set              -m 07:45
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/room_temperature/set  -m 20
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/heating_mode/set      -m eco
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/water_temperature/set -m off
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/energy_mix/set        -m diesel
mosquitto_pub -t lin_bus_adapter/slave/truma/timer/active/set            -m ON      # erst jetzt geht es an den CP Plus
```

## 6. Klimaanlage Aventa (`aircon/…`, `aircon_auto/…`)

Diese Topics werden nur veröffentlicht bzw. per Discovery angelegt, wenn der CP Plus eine Klimaanlage meldet
(`info/aircon_present` = `ON`). Die Befehlstopics sind immer abonniert.

### Manuell (`aircon/…`)

| Topic | Richtung | Werte | Beschreibung |
|---|---|---|---|
| `aircon/mode` | lesen | `off`, `ventilation`, `cooling`, `heating`, `auto` | |
| `aircon/mode/set` | schreiben | wie oben | |
| `aircon/vent_mode` | lesen | `low`, `mid`, `high`, `night`, `auto` | |
| `aircon/vent_mode/set` | schreiben | wie oben | |
| `aircon/target_temperature` | lesen | Zahl | Soll. **`15`** bedeutet „aus/nicht gesetzt“ (wie in der ESPHome-Version). |
| `aircon/target_temperature/set` | schreiben | Zahl | Wird auf ganze °C **gerundet**. `< 16` = aus, `≥ 31` = 31. |
| `aircon/current_temperature` | lesen | Zahl oder `unknown` | Ist-Temperatur. |
| `aircon/light` | lesen | `0`…`5` | Helligkeitsstufe der Beleuchtung. |
| `aircon/light/set` | schreiben | `0`…`5` | |
| `aircon/climate_mode` | lesen | `off`, `cool`, `heat`, `heat_cool`, `fan_only` | Klima-Fassade für Home Assistant. |
| `aircon/climate_mode/set` | schreiben | `off`, `cool`, `heat`, `heat_cool` (auch `auto`), `fan_only` | `cool` = cooling, `heat` = heating, `heat_cool` = auto, `fan_only` = ventilation. |
| `aircon/climate_fan_mode` | lesen | `auto`, `low`, `medium`, `high` | `night` wird als `low` gemeldet. |
| `aircon/climate_fan_mode/set` | schreiben | `auto`, `low`, `medium`, `high` | `medium` = `mid`. |

### Klimaautomatik des CP Plus (`aircon_auto/…`, experimentell)

Wie im Original **nicht an echter Hardware bestätigt**; in Home Assistant standardmäßig deaktiviert.

| Topic | Richtung | Werte | Beschreibung |
|---|---|---|---|
| `aircon_auto/active` | lesen | `ON`/`OFF` | |
| `aircon_auto/mode` | lesen | `off`, `auto` | |
| `aircon_auto/mode/set` | schreiben | `off`, `auto` | `auto` schaltet mit der zuletzt bekannten Solltemperatur ein, sonst **22 °C**. |
| `aircon_auto/target_temperature` | lesen | Zahl | `0` = aus. |
| `aircon_auto/target_temperature/set` | schreiben | Zahl | Gerundet auf ganze °C; `< 18` = aus, `≥ 25` = 25. |
| `aircon_auto/current_temperature` | lesen | Zahl oder `unknown` | Raumtemperatur. |

## 7. Home-Assistant-Discovery

Aktiv, wenn in `menuconfig` *Home-Assistant MQTT-Discovery senden* eingeschaltet ist (Standard).

* **Topic:** `<discovery-prefix>/<komponente>/<node_id>/<object_id>/config`, retained, QoS 1.
  `object_id` ist der Topic-Pfad mit `_` statt `/`, z. B. `homeassistant/climate/lin_bus_adapter_truma/heater_room/config`.
* **Geräte:** Der **Adapter** (`identifiers` = Node-ID, Name = *Gerätename*, `sw_version` = Image-Version,
  `hw_version` = Adapter-Version, fest: `manufacturer` = `Rajiva Stevenson`, `configuration_url` = `https://github.com/rajiva35/lin-bus-adapter`)
  trägt `info/role`, `info/ip`, `info/wifi_rssi`, `info/uptime`. Die Image-Version steht in `sw_version`, die Adapter-Version in `hw_version`. Das Topic `<base>/info/version` enthält ebenfalls die Image-Version (die Adapter-Version steht nur als `hw_version` im Gerät). Jedes aktive Device ist ein **eigenes Gerät** mit `via_device` = Adapter: die **Truma** (iNet-Box-Emulation, `identifiers` = `<node_id>_truma`,
  `sw_version` = Truma-Version) trägt alle Entities des Bereichs `slave/truma/`, Master-Devices und Alde-Beobachter erscheinen als `<node_id>_<id>` (Abschnitte 10 und 11).
  `unique_id` = `<node_id>_<object_id>` (Adapter) bzw. `<node_id>_truma_<object_id>` (Truma); bei Master-Devices `<node_id>_<id>_<object_id>`, bei Alde-Beobachtern `<node_id>_<id>_bus_<Schlüssel>`. Das Topic-Segment `<node_id>` ist beim
  Truma-Gerät ebenfalls `<node_id>_truma`.
* **MQTT abschalten, ohne die Konfiguration zu löschen:** `cfg set mqtt.enable off` (sofort, mit `cfg save` dauerhaft). Der Adapter meldet vorher `offline` auf `<base>/status`; `mqtt.uri`, `user` und `pass` bleiben gespeichert. `status` zeigt `MQTT aus (mqtt.enable)`.
* **OTA über MQTT (`ota.mqtt`):** Nur wenn eingeschaltet, kommen zum Adapter-Gerät die Buttons *Firmware Update* und *Cancel Firmware Update*
  (`button`, Diagnose, `command_topic` `<base>/ota/start` bzw. `/cancel`, `payload_press` `PRESS`) und die Sensoren *OTA State*, *OTA Progress*,
  *OTA Message* dazu. Ist `ota.mqtt` aus, wird nichts davon veröffentlicht; früher angelegte Entities werden mit einer leeren retained
  Nachricht auf ihr Discovery-Topic entfernt.
* **Mehrere Adapter (`id.suffix`):** Mit `cfg set id.suffix <name>`, `cfg save`, `reboot` bekommt jeder Adapter eigene Kennungen, ohne die Firmware
  neu zu bauen; der Wert liegt im NVS und überlebt OTA. Ist ein Suffix gesetzt, ändert sich: Base-Topic `lin_bus_adapter_<name>`, Node-ID
  `lin_bus_adapter_<name>` (Truma: `lin_bus_adapter_<name>_truma`), Gerätename `LIN-Bus-Adapter <name>`, MQTT-Client-ID und Hostname
  `lin-bus-adapter-<name>` (im Hostnamen wird `_` zu `-`). Erlaubt sind Buchstaben, Ziffern, `-` und `_` (1 bis 16 Zeichen, Anfang und Ende
  Buchstabe oder Ziffer, keine Leerzeichen). Ohne Suffix (Standard) bleibt alles wie in der Kconfig. Die Client-ID muss je Broker eindeutig sein, sonst
  werfen sich zwei Adapter gegenseitig aus der Verbindung. Nach einer Änderung bleiben die retained Discovery-Einträge der **alten** Kennung im
  Broker stehen (Entities „nicht verfügbar“), bis man sie löscht (`mosquitto_pub -r -n -t <topic>`).
* **Master-Betrieb:** Das **Adapter-Gerät** (`info/role`, `info/ip`, `info/wifi_rssi`, `info/uptime`, zusätzlich `lin/bus_fault`) wird in beiden Rollen angelegt, auch
  wenn noch kein Master-Gerät existiert. Im Master-Betrieb abonniert der Adapter dafür `<discovery-prefix>/status` und sendet nach jedem
  (Re)Connect und bei der „online“-Nachricht von Home Assistant erneut: zuerst `<base>/status`, dann die Discovery, dann die `info/…`-Werte.
  Die **Truma**-Entities gibt es nur im Slave-Betrieb **und nur bei eingeschaltetem `dev.inetbox`** ([SLAVE_DEVICES.md](SLAVE_DEVICES.md)), die Entities der Master-Geräte (z. B. Dometic) kommen mit den Geräten dazu: nur **aktive** Geräte (`dev.<id>`) werden gemeldet, früher gemeldete und jetzt inaktive Geräte entfernt der Adapter mit leeren retained Discovery-Nachrichten ([MASTER_DEVICES.md](MASTER_DEVICES.md), Abschnitt 5).
* **Verfügbarkeit:** `<base>/status` (`online`/`offline`) gilt für alle Geräte; die Alde-Beobachter haben zusätzlich ihr eigenes `availability` (Abschnitt 11).
* **Unbekannte Werte:** Zahlen-Sensoren und Klima-Ist-Temperaturen haben ein `value_template`, das den Payload
  `unknown` als „unbekannt“ darstellt.
* **Erneutes Senden:** Nach jedem (Re)Connect und wenn Home Assistant seine „online“-Nachricht auf
  `<discovery-prefix>/status` sendet.
* **Entities entfernen:** Leeren retained Payload auf das jeweilige `…/config`-Topic senden, z. B.
  `mosquitto_pub -r -n -t homeassistant/sensor/lin_bus_adapter/info_ip/config`.

### Wann erscheinen die Entities?

| Gruppe | Zeitpunkt |
|---|---|
| Adapter-Gerät (`info/…`) | sofort nach dem Verbinden, in beiden Rollen |
| Bus-Status der Truma (`lin/…`, `info/version`, …) | sofort nach dem Verbinden (nur Slave-Betrieb, nur `inetbox`) |
| Heizung, Timer, Uhr | sobald der CP Plus die Geräteliste geliefert hat (Heizungstyp bekannt) |
| Klimaanlage | sobald der CP Plus eine Klimaanlage meldet |
| Alde-Beobachter (`slave/alde_…`) | Werte je nach dem ersten empfangenen Wert, `lin/bus_fault` sofort (Abschnitt 11) |
| Master-Devices | sofort nach dem Verbinden, nur aktive Devices (Abschnitt 10) |

Der Zeitpunkt ist bewusst nachgelagert, weil Optionen vom Typ abhängen: Combi vs. Vario Heat (Gebläsestufen
`eco/high/boost` vs. `night/auto/boost`) und Gas vs. Diesel (`gas`/`diesel` im Energiemix). Wird der Typ nach der
ersten Veröffentlichung gewechselt (anderer CP Plus), müssen die Discovery-Topics gelöscht und die Bridge neu
gestartet werden.

### Angelegte Entities

| HA-Typ | Entities |
|---|---|
| `climate` | *Room* (`heater/room`, Modi off/heat, Gebläse off/low/medium/high, 5–30 °C), *Water* (`heater/water`, off/heat, 40–80 °C in 20er-Schritten), *Aircon* (`aircon`, off/cool/heat/heat_cool/fan_only, Gebläse auto/low/medium/high, 16–31 °C), *Aircon Auto* (`aircon_auto`, experimentell, standardmäßig deaktiviert) |
| `sensor` | Raum-/Wassertemperatur, Aircon-Temperatur, Fehlercode, Betriebszustand (Zahl/Text), CP-Plus-Uhr, iNet-Box-Software, Heizungstyp, IP, WLAN-Signal, Laufzeit; deaktiviert: Rohwerte, PID-22-Bytes, Vent-Mode |
| `binary_sensor` | CP Plus verbunden, LIN-Bus-Fehler, Raum-/Wasserheizung aktiv, Heizungsfehler, Energiemix (Gas **oder** Diesel je nach Typ, Mix 1/2, Elektro), Timer Raum/Wasser, Klimaanlage vorhanden; deaktiviert: Heizanforderung, 230 V, Aircon Auto aktiv |
| `number` | Raum-Soll (0–30), Wasser-Soll (0–80, Schritt 20), Elektro-Leistung (0–1800, Schritt 900), Timer-Raumtemperatur (0–30), Aircon-Soll (15–31), Aircon-Licht (0–5); deaktiviert: Aircon-Auto-Soll |
| `select` | Gebläse (Heizungstyp-abhängig), Energiemix, Timer-Gebläse, Timer-Wasser, Timer-Energiemix, Aircon-Modus, Aircon-Gebläse |
| `switch` | Timer (`timer/active`), Clock From CP Plus (`clock/from_cp`) |
| `text` | Timer Start, Timer Stop (Muster `HH:MM`), Set Clock (Muster `HH:MM[:SS]`) |
| `button` | CP-Plus-Uhr stellen |

Hinweis zur Anzeige: Die Klima-Entities zeigen als Soll „unbekannt“, solange die jeweilige Heizung/Klimaanlage
ausgeschaltet ist (Soll `0` bzw. `15`); das entspricht dem Verhalten der ESPHome-Climate-Entities.

**Löschen nur, was veröffentlicht war:** Der Adapter merkt sich im NVS, für welche Discovery-Topics er Inhalt gesendet hat, und sendet nur für diese eine Löschnachricht (Gerät ausgeschaltet, Platz frei). Vergessen wird
ein Topic erst, wenn der Broker die Löschung bestätigt hat. Ohne gespeicherten Stand (erster Start mit dieser Funktion, gelöschter Flash) sendet er einmal alle Löschungen. Nach einem gelöschten Flash bleiben
Einträge von Geräten, die danach ausgeschaltet sind, erhalten, wenn diese Löschungen den Broker nicht erreichen; sie lassen sich in Home Assistant löschen. `status` zeigt bei Log-Stufe `debug` die Zahl der
gemerkten Einträge und der ausgelassenen Löschungen.

## 8. Beispiele

```bash
# Alles mitlesen
mosquitto_sub -v -t 'lin_bus_adapter/#'

# Raumheizung auf 21 °C, Gebläse Boost (Beispiel für den Truma-Bereich: <base>/slave/truma/…)
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/room/target_temperature/set -m 21
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/fan_mode/set -m boost

# Raumheizung aus (ebenfalls Beispiel für den Truma-Bereich)
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/room/mode/set -m off

# Warmwasser Boost (80 °C) (Truma-Bereich)
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/water/target_temperature/set -m 80

# Gas + 900 W Zusatz (Truma-Bereich)
mosquitto_pub -t lin_bus_adapter/slave/truma/heater/energy_mix/set -m mix_1

# CP-Plus-Uhr stellen (ESP-Uhr übertragen) bzw. auf eine Uhrzeit setzen, auch ohne Internet/NTP (Truma-Bereich)
mosquitto_pub -t lin_bus_adapter/slave/truma/clock/sync/set -m PRESS
mosquitto_pub -t lin_bus_adapter/slave/truma/clock/set_time/set -m 13:45:00

# CP Plus stellt die ESP-Uhr (SNTP aus) (Truma-Bereich)
mosquitto_pub -t lin_bus_adapter/slave/truma/clock/from_cp/set -m ON

# Quittungen beobachten
mosquitto_sub -v -t lin_bus_adapter/slave/truma/command_result
```

Die Topics der Slave-Geräte liegen alle unter `<base>/slave/<id>/…`. Die iNet-Box-Emulation ist hier der Fall `<id>` = `truma`; die Alde-Beobachter haben ihren eigenen Fall (`<id>` = `alde_3020` bzw. `alde_3030p`, siehe Abschnitt 11).

## 9. Fehlersuche

| Symptom | Ursache / Abhilfe |
|---|---|
| Keine Heizungs-Entities in HA | CP Plus hat noch keine Geräteliste geliefert: `lin/cp_plus_connected` und `info/heater_device` prüfen, LIN-Verkabelung/Treiber kontrollieren. |
| Befehl wirkt nicht, `command_result` = `OK …` | Der Befehl wurde angenommen, der CP Plus hat ihn noch nicht (oder nicht) übernommen. Zustands-Topic beobachten. |
| `ERROR …: not accepted …` | Noch keine Statusdaten vom CP Plus (Heizungstyp unbekannt). |
| Befehl auf `…/set` passiert gar nichts, keine Quittung | Befehl wurde **retained** gesendet (wird ignoriert) oder das Topic ist falsch geschrieben. |
| Werte werden nach Neustart der Bridge erst nach einigen Sekunden aktuell | Normal: zuerst kommen die zwischengespeicherten Zustände, aktuelle Werte erst nach den ersten CP-Plus-Frames. |

## 10. Master-Geräte (`master/<id>/…`)

Dieselben Funktionen gibt es rein passiv ohne Events über RS485 (`#:CM…#`, [RS485.md](RS485.md)). Änderungen von dort erscheinen hier wie jede Änderung am Gerät.

Im Master-Betrieb stellt jedes **aktive** Master-Gerät mit MQTT-Schnittstelle seine Werte unter `<base>/master/<id>/…` bereit (`<id>` ist die Kennung des Geräts, z. B. `dom_rc10`; aktiv wird es mit `dev.<id>`,
siehe [MASTER_DEVICES.md](MASTER_DEVICES.md)). In Home Assistant erscheint es als eigenes Gerät `<node_id>_<id>`, verbunden mit dem Adapter. Die Regeln aus Abschnitt 1 gelten sinngemäß:
Befehle auf `…/set`, **nicht retained** (retained Befehle werden ignoriert), Groß-/Kleinschreibung egal.

Diese Topics hat jedes Master-Gerät mit MQTT (relativ zu `<base>/master/<id>/`):

| Topic | Richtung | Inhalt |
|---|---|---|
| `state` | Zustand | Alle Werte als ein JSON-Objekt, retained (QoS 0), nur bei Änderung, nach jedem Reconnect vollständig |
| `availability` | Zustand | `online` / `offline`, retained: ob das Gerät am Bus antwortet |
| `lin/bus_fault` | Zustand | `ON` / `OFF`, retained, nur bei Änderung (nach jedem Reconnect immer): Busfehler **dieses** Geräts (letzte Sequenz mit `TIMEOUT`, `CHECKSUM`, `ECHO_ERROR` oder `UART_ERROR`, gelöscht durch die nächste erfolgreiche Sequenz dieses Geräts). Ein Gerät mit MQTT bekommt es automatisch; der globale Wert steht in `<base>/lin/bus_fault` |
| `<name>/set` | Befehl | Die Befehle des Geräts (siehe dort), nicht retained |
| `command_result` | Quittung | Eine Zeile je Befehl, nicht retained: `OK master/<id>/<name>/set` oder `ERROR master/<id>/<name>/set: <Grund>` (Pfad ohne Basis-Topic) |

### Dometic RC 10 (`master/dom_rc10/…`)

Der Adapter liest den Status des Kühlschranks alle 2 Sekunden und veröffentlicht Änderungen. Antwortet der Kühlschrank dreimal in Folge nicht, ist er `offline`; mit dem ersten gültigen Status wieder `online`. Der `state` wird auch dann veröffentlicht, wenn noch nie ein Status gelesen wurde (Kühlschrank nicht erreichbar): `diagnostics.alive` ist `offline`, `diagnostics.error` ist `No response from fridge`.
Die Werte stammen aus Frame `0x0C`, siehe [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md).

Beispiel für `state`:

```json
{"status":{"power_on":true,"power_source":"DC12","user_mode":"performance","set_step":3,"compressor_on":true,"condenser_fan_on":true,"door_status":false},
 "diagnostics":{"alive":"online","error_code":0,"error":"none","fan1_available":true,"fan2_available":false,"lock":false,"c_mode":true,"sync":false,"page":0}}
```

| Feld | Werte |
|---|---|
| `status.power_on` | `true` = eingeschaltet |
| `status.power_source` | `AC`, `DC12`, `DC24`, `unknown` |
| `status.user_mode` | `performance`, `silent`, `turbo`, `unknown` |
| `status.set_step` | Kühlstufe 1 bis 5 (0 = nicht plausibel gelesen) |
| `status.compressor_on`, `status.condenser_fan_on` | Kompressor bzw. Verflüssigerlüfter läuft |
| `status.door_status` | `true` = Tür offen |
| `diagnostics.alive` | `online` / `offline` (wie `availability`; bei `offline` stehen in `status` die zuletzt gelesenen Werte, ohne je gelesenen Status die Vorgaben) |
| `diagnostics.error_code`, `diagnostics.error` | Fehlercode 0 bis 127 und Klartext (`none`, `W04 No connection to CI master`, `unknown` für nicht beschriebene Codes). Texte immer englisch. Bei `offline` lautet der Text `No response from fridge`, der Code bleibt der zuletzt gelesene (0 ohne gelesenen Status). |
| `diagnostics.fan1_available`, `diagnostics.fan2_available` | Lüfter 1 / 2 vorhanden |
| `diagnostics.lock`, `diagnostics.c_mode`, `diagnostics.sync`, `diagnostics.page` | Bits aus Statusbyte D7 (nur lesen), Seite 0 bis 3 |

Befehle:

| Topic | Payload | Wirkung |
|---|---|---|
| `power/set` | `ON`, `OFF` | Kühlschrank ein- oder ausschalten |
| `mode/set` | `performance`, `silent`, `turbo` | Betriebsart |
| `setting/set` | `1` bis `5` | Kühlstufe |

Ablauf eines Befehls: Der Adapter liest zuerst den Status frisch, ändert nur das Gewünschte, sendet es mit dem SYNC-Impuls und liest zur Kontrolle zurück (höchstens drei Versuche). Mehrere Befehle kurz hintereinander
werden zu einem Schreibvorgang zusammengefasst. Ist der Zielwert schon erreicht, wird nichts geschrieben und mit `OK` quittiert. Die Quittung `OK` heißt: Der Kühlschrank meldet den neuen Wert.

Gründe bei `ERROR`:

| Grund | Bedeutung |
|---|---|
| `offline` | Der Kühlschrank antwortet nicht; es wird nichts auf Vorrat gehalten |
| `invalid value` | Payload ungültig (z. B. `setting/set` mit `6`) |
| `no status` | Der frische Status vor dem Schreiben konnte nicht gelesen werden; es wurde nichts geschrieben |
| `not applied` | Nach drei Versuchen meldet der Kühlschrank den Wert nicht |

**Home-Assistant-Entitäten** (Gerät „Dometic RC 10“):

| Typ | Name | Quelle |
|---|---|---|
| Switch | Power | `status.power_on`, Befehl `power/set` |
| Select | Mode, Setting | `status.user_mode` / `status.set_step`, Befehle `mode/set` / `setting/set` |
| Binary Sensor | Compressor running (Symbol `mdi:fridge-industrial`), Door, Condenser fan running (Symbol `mdi:fan`) | `status.compressor_on`, `status.door_status`, `status.condenser_fan_on` |
| Binary Sensor | Online | `diagnostics.alive` |
| Binary Sensor (Diagnose) | Fan 1 present, Fan 2 present | `diagnostics.fan1_available`, `diagnostics.fan2_available` |
| Binary Sensor (Diagnose) | LIN bus fault | `lin/bus_fault` (eigenes Topic, nur vom Adapter abhängig) |
| Sensor | Power source, Error | `status.power_source`, `diagnostics.error` |
| Sensor (Diagnose) | Error code | `diagnostics.error_code` |

`lock`, `c_mode`, `sync` und `page` haben keine Entität, sie stehen nur im JSON. Alle Entitäten außer „Online“, „Error“ und „LIN bus fault“ sind zusätzlich von `availability` abhängig und gelten bei `offline` als nicht verfügbar; „Online“, „Error“ und „LIN bus fault“ hängen nur
am Adapter (`<base>/status`).

Beispiele:

```
mosquitto_sub -v -t 'lin_bus_adapter/master/dom_rc10/#'
mosquitto_pub -t lin_bus_adapter/master/dom_rc10/power/set   -m OFF
mosquitto_pub -t lin_bus_adapter/master/dom_rc10/mode/set    -m silent
mosquitto_pub -t lin_bus_adapter/master/dom_rc10/setting/set -m 4
```

### Alde Compact 3020 / 3030 Plus (`master/alde_3020/…`, `master/alde_3030p/…`)

Beide Geräte haben dieselben Topics; sie schließen sich gegenseitig aus (eine Heizung). Der Adapter liest den Status (Frame `0x1B`) jede Sekunde und veröffentlicht Änderungen. Antwortet die Heizung dreimal in Folge nicht, ist sie `offline`;
mit dem ersten gültigen Status wieder `online`. Solange sie offline ist, geht jedem Lesen der Anmeldeframe voraus. Frames, Annahmen und Unterschiede der Modelle: [CIBUS_ALDE.md](CIBUS_ALDE.md). **Beide Geräte sind am Bus ungetestet.**

Beispiel für `state` (3030 Plus):

```json
{"status":{"panel_on":true,"zone1_temp":21.5,"zone1_setpoint":20.0,"outdoor_temp":5.0,"gas_on":false,"gas_valve_open":false,"electric_power":"off","water_mode":"normal","pump_running":true,"ac_available":true,"error":false},
 "diagnostics":{"alive":"online","panel_busy":false}}
```

| Feld | Werte |
|---|---|
| `status.panel_on` | `true` = Panel an |
| `status.zone1_temp`, `status.outdoor_temp` | Grad Celsius, `null` ohne gültigen Wert (kein Fühler, außerhalb des Bereichs) |
| `status.zone1_setpoint` | Sollwert 5,0 bis 30,0 in 0,5-Schritten, `null` ohne gültigen Wert |
| `status.gas_on` | Gas angefordert |
| `status.gas_valve_open` | Rückmeldung der Heizung (nicht schreibbar) |
| `status.electric_power` | `off`, `1kW`, `2kW`, `3kW` |
| `status.water_mode` | `off`, `normal`, `boost`, nur 3020 zusätzlich `auto` (bei der 3030 Plus zählt ein gelesenes Auto als `normal`) |
| `status.pump_running`, `status.ac_available`, `status.error` | Pumpe läuft, Netzspannung (AC) vorhanden, Fehler (ohne Code) |
| `status.zone2_temp`, `status.zone2_setpoint`, `status.ac_auto` | **nur 3020** |
| `diagnostics.alive` | `online` / `offline` (wie `availability`; bei `offline` stehen in `status` die zuletzt gelesenen Werte) |
| `diagnostics.panel_busy` | Panel beschäftigt (nur lesen) |

Befehle:

| Topic | Payload | Wirkung |
|---|---|---|
| `panel/set` | `ON`, `OFF` | Panel ein- oder ausschalten |
| `setpoint/set` | `5` bis `30`, nur Vielfache von 0,5 (`20`, `20.5`) | Sollwert Zone 1 |
| `gas/set` | `ON`, `OFF` | Gas anfordern |
| `electric/set` | `off`, `1kW`, `2kW`, `3kW` (auch `0` bis `3`) | Elektro-Leistung |
| `water/set` | `off`, `normal`, `boost`, nur 3020 auch `auto` | Warmwasser |
| `setpoint2/set` | wie `setpoint/set` | Sollwert Zone 2 (**nur 3020**) |
| `ac_auto/set` | `ON`, `OFF` | AC-Automatik (**nur 3020**) |

Ablauf eines Befehls: Der Adapter liest zuerst den Status frisch, ändert nur das Gewünschte, sendet den kompletten Steuerframe und liest nach 300 ms zur Kontrolle zurück (höchstens drei Versuche). Mehrere Befehle kurz hintereinander werden zu einem
Frame zusammengefasst. Ist der Zielwert schon erreicht, wird nichts geschrieben und mit `OK` quittiert. Der Adapter sendet nie von selbst (kein Heartbeat).

Gründe bei `ERROR`:

| Grund | Bedeutung |
|---|---|
| `offline` | Die Heizung antwortet nicht; es wird nichts auf Vorrat gehalten |
| `invalid value` | Payload ungültig (z. B. `setpoint/set` mit `20.3` oder `31`) |
| `not supported` | Wert gibt es bei diesem Modell nicht (`water/set` mit `auto` bei der 3030 Plus) |
| `no status` | Der frische Status vor dem Schreiben konnte nicht gelesen werden; es wurde nichts geschrieben |
| `bus error` | Der Steuerframe ging nach drei Versuchen nicht auf den Bus |
| `not applied` | Nach drei Versuchen meldet die Heizung den Wert nicht |

**Home-Assistant-Entitäten** (Gerät „Alde Compact 3020“ bzw. „Alde Compact 3030 Plus“; 3020: 17, 3030 Plus: 14):

| Typ | Name | Quelle |
|---|---|---|
| Switch | Panel, Gas, (3020: AC auto) | `status.panel_on`, `status.gas_on`, `status.ac_auto`; Befehle `panel/set`, `gas/set`, `ac_auto/set` |
| Number | Setpoint, (3020: Setpoint zone 2) | `status.zone1_setpoint`, `status.zone2_setpoint`; 5 bis 30 °C, Schritt 0,5 |
| Select | Electric power, Water mode | `status.electric_power`, `status.water_mode`; Befehle `electric/set`, `water/set` |
| Sensor | Temperature, Outdoor temperature, (3020: Temperature zone 2) | `status.zone1_temp`, `status.outdoor_temp`, `status.zone2_temp` |
| Binary Sensor | Gas valve open (`mdi:valve`), Pump running (`mdi:pump`), AC power available, Error, Panel busy (Diagnose), Online | `status.gas_valve_open`, `status.pump_running`, `status.ac_available`, `status.error`, `diagnostics.panel_busy`, `diagnostics.alive` |
| Binary Sensor | LIN bus fault (Diagnose) | `lin/bus_fault` dieses Geräts |

### Thetford T2000 / N4000 (`master/thet_t2000/…`, `master/thet_n4000/…`)

Beide Geräte haben fast dieselben Topics; sie schließen sich gegenseitig aus (ein Kühlschrank), ebenso mit `dom_rc10` (gleiche Frame-IDs). Der Adapter liest den Status (Frame `0x0C`) alle 5 s und veröffentlicht Änderungen.
Antwortet der Kühlschrank dreimal in Folge nicht, ist er `offline`; mit dem ersten gültigen Status wieder `online`. Solange er offline ist, geht jedem Lesen ein Weckheader voraus. Frames, Annahmen und Unterschiede der Modelle:
[CIBUS_THETFORD.md](CIBUS_THETFORD.md). **Beide Geräte sind am Bus ungetestet.**

Beispiel für `state` (N4000):

```json
{"status":{"power_on":true,"mode":"dc12","night":false,"fridge_level":3,"freezer_level":1,"dc_voltage":12.9,"ac_voltage":0,"d_plus":true,"door_heater":false},
 "diagnostics":{"alive":"online","error_code":0,"error":"none","frame":"05 02 40 00 00 81 00 00"}}
```

| Feld | Werte |
|---|---|
| `status.power_on` | `true` = an (Betriebsart Auto, Gas, 12 V oder 230 V) |
| `status.mode` | `off`, `auto`, `gas`, `dc12`, `ac230`, `unknown` (beim T2000 nur `off` und `auto`) |
| `status.night` | Nachtbetrieb (nur bei laufendem Gerät `true`) |
| `status.fridge_level`, `status.freezer_level` | Stufe 1 bis 5, `0` = nicht plausibel gelesen |
| `status.dc_voltage` | Bordspannung in Volt (Byte 5 × 0,1) |
| `status.ac_voltage` | Netzspannung in Volt, **nur N4000** (`0` = keine gemeldet) |
| `status.d_plus`, `status.door_heater` | D+ Signal, Türheizung, **nur N4000** |
| `diagnostics.alive` | `online` / `offline` (wie `availability`; bei `offline` stehen in `status` die zuletzt gelesenen Werte) |
| `diagnostics.error_code`, `diagnostics.error` | Fehlercode (Byte 3) und Text (Tabelle in [CIBUS_THETFORD.md](CIBUS_THETFORD.md), Abschnitt 4); bei `offline` steht im Text `No response from fridge` |
| `diagnostics.frame` | der zuletzt gelesene Rohframe als Hex (leer, solange nie einer gelesen wurde), für Mitschnitte |

Befehle:

| Topic | Payload | Wirkung |
|---|---|---|
| `power/set` | `ON`, `OFF` | Ein- oder Ausschalten (Einschalten: Auto) |
| `night/set` | `ON`, `OFF` | Nachtbetrieb (bei ausgeschaltetem Gerät nur zusammen mit dem Einschalten) |
| `fridge_level/set` | `1` bis `5` | Stufe Kühlteil |
| `freezer_level/set` | `1` bis `5` | Stufe Gefrierfach |
| `mode/set` | `off`, `auto`, `gas`, `dc12`, `ac230` (**nur N4000**) | Betriebsart; `off` schaltet aus, alles andere ein |
| `door_heater/set` | `ON`, `OFF` (**nur N4000**) | Türheizung |

Ablauf eines Befehls: Der Adapter liest zuerst den Status frisch, ändert nur das Gewünschte, sendet den kompletten Steuerframe und liest nach 1 s zur Kontrolle zurück (höchstens drei Versuche). Mehrere Befehle kurz hintereinander werden zu einem
Frame zusammengefasst. Ist der Zielwert schon erreicht, wird nichts geschrieben und mit `OK` quittiert. Der Adapter sendet nie von selbst (kein Heartbeat).

Gründe bei `ERROR`:

| Grund | Bedeutung |
|---|---|
| `offline` | Der Kühlschrank antwortet nicht; es wird nichts auf Vorrat gehalten |
| `invalid value` | Payload ungültig (z. B. `fridge_level/set` mit `6`) |
| `fridge is off` | Nachtbetrieb einschalten, obwohl der Kühlschrank aus ist und nicht gleichzeitig eingeschaltet wird |
| `no status` | Der frische Status vor dem Schreiben konnte nicht gelesen werden; es wurde nichts geschrieben |
| `bus error` | Der Steuerframe ging nach drei Versuchen nicht auf den Bus |
| `not applied` | Nach drei Versuchen meldet der Kühlschrank den Wert nicht |

**Home-Assistant-Entitäten** (Gerät „Thetford T2000“ bzw. „Thetford N4000“; T2000: 9, N4000: 13):

| Typ | Name | Quelle |
|---|---|---|
| Switch | Power, Night mode, (N4000: Door heater) | `status.power_on`, `status.night`, `status.door_heater`; Befehle `power/set`, `night/set`, `door_heater/set` |
| Select | Fridge level, Freezer level, (N4000: Mode) | `status.fridge_level`, `status.freezer_level`, `status.mode`; Befehle `fridge_level/set`, `freezer_level/set`, `mode/set` |
| Sensor | DC voltage, (N4000: AC voltage), Error | `status.dc_voltage`, `status.ac_voltage`, `diagnostics.error` |
| Sensor (Diagnose) | Error code | `diagnostics.error_code` |
| Binary Sensor | Online, (N4000: D+ signal) | `diagnostics.alive`, `status.d_plus` |
| Binary Sensor (Diagnose) | LIN bus fault | `lin/bus_fault` (eigenes Topic, nur vom Adapter abhängig) |

`diagnostics.frame` hat keine Entität, es steht nur im JSON. Alle Entitäten außer „Online“, „Error“ und „LIN bus fault“ sind zusätzlich von `availability` abhängig.

### Dometic RM 10 (`master/dom_rm10/…`)

Absorber-Kühlschrank der 10er-Serie. **Nur lesen**: Es gibt keine Befehls-Topics und kein `command_result`. Er schließt sich mit den anderen Kühlschrank-Geräten (`dom_rc10`, `thet_t2000`, `thet_n4000`) gegenseitig aus (gleiche Frame-IDs).
Der Adapter liest den Status (Frame `0x0C`) jede Sekunde und veröffentlicht Änderungen. Antwortet der Kühlschrank dreimal in Folge nicht, ist er `offline`; mit dem ersten gültigen Status wieder `online`.
Frames, Annahmen und Prüfliste: [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md), Teil 2. **Ungetestet am Bus.**

Beispiel für `state`:

```json
{"status":{"power_on":true,"mode":"auto","active_source":"ac230","level":4,"door_open":false},
 "diagnostics":{"alive":"online","error_code":0,"error":"none","frame":"19 04 02 00 06 15 00 00"}}
```

| Feld | Werte |
|---|---|
| `status.power_on` | `true` = an (Modus Auto, Gas, 12 V oder 230 V) |
| `status.mode` | gewählter Modus: `off`, `auto`, `gas`, `dc12`, `ac230`, `unknown` |
| `status.active_source` | genutzte Energiequelle (**Annahme**, [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md) Teil 2, Nr. 4): `none`, `gas`, `dc12`, `ac230` |
| `status.level` | Stufe 1 bis 5, `0` = nicht plausibel gelesen |
| `status.door_open` | Tür offen |
| `diagnostics.alive` | `online` / `offline` (wie `availability`; bei `offline` stehen in `status` die zuletzt gelesenen Werte) |
| `diagnostics.error_code`, `diagnostics.error` | Fehlercode (Byte 3) und Text: `none`, `12 V cables disconnected` (6), `No gas` (50), sonst `unknown`; bei `offline` steht im Text `No response from fridge` |
| `diagnostics.frame` | der zuletzt gelesene Rohframe als Hex (leer, solange nie einer gelesen wurde), für Mitschnitte |

**Home-Assistant-Entitäten** (Gerät „Dometic RM 10“, 9 Stück, alle nur lesend):

| Typ | Name | Quelle |
|---|---|---|
| Binary Sensor | Power, Door, Online | `status.power_on`, `status.door_open`, `diagnostics.alive` |
| Sensor | Mode, Level, Error | `status.mode`, `status.level`, `diagnostics.error` |
| Sensor (Diagnose) | Active source, Error code | `status.active_source`, `diagnostics.error_code` |
| Binary Sensor (Diagnose) | LIN bus fault | `lin/bus_fault` (eigenes Topic, nur vom Adapter abhängig) |

`diagnostics.frame` hat keine Entität, es steht nur im JSON. Alle Entitäten außer „Online“, „Error“ und „LIN bus fault“ sind zusätzlich von `availability` abhängig.

## 11. Alde-Beobachter (`slave/alde_3020/…`, `slave/alde_3030p/…`)

Läuft der Adapter als **Slave** und ist `dev.alde_3020` oder `dev.alde_3030p` eingeschaltet (siehe [SLAVE_DEVICES.md](SLAVE_DEVICES.md)), liest er den internen 9600-Baud-Bus der Alde-Heizung nur mit und veröffentlicht die dekodierten
Werte unter `<base>/slave/<id>/…`. Der Adapter sendet dabei nichts. Das ist die Gegenseite zu Abschnitt 10: dieselbe Kennung, andere Rolle. In der Master-Rolle gibt es dieselben Topics, wenn `alde.tap_pin` gesetzt ist ([CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 9). In Home Assistant erscheint ein Gerät `<node_id>_<id>`, verbunden mit dem Adapter.
Frames, Einheiten und Grenzen der Werte: [CIBUS_ALDE.md](CIBUS_ALDE.md), Abschnitt 7. **Der Beobachter ist am Bus ungetestet.**

| Topic | Richtung | Inhalt |
|---|---|---|
| `state` | Zustand | Alle bisher empfangenen Werte als ein JSON-Objekt, retained (QoS 0), höchstens einmal je Sekunde und nur bei Änderung, nach jedem Reconnect und nach dem Neustart von Home Assistant vollständig |
| `availability` | Zustand | `online`, solange gültige Frames eintreffen; `offline`, wenn 30 s lang kein gültiger Frame kam (Bus still, zum Beispiel Bedienteil getrennt); retained |
| `lin/bus_fault` | Zustand | `ON`/`OFF`, retained. `ON`, wenn 30 s lang kein gültiger Frame kam, gerechnet ab dem Start, solange noch keiner kam (dieselbe Frist wie `availability`). Diagnose-Entität „LIN bus fault“ von Anfang an, ihre Verfügbarkeit hängt nur am Adapter (`<base>/status`), sie bleibt also auch bei stillem Bus sichtbar. Fließt in den globalen `<base>/lin/bus_fault` ein. |

Es gibt keine Befehls-Topics.

Schlüssel in `state` (ein Schlüssel steht erst im JSON, wenn sein Wert zum ersten Mal empfangen wurde):

| Schlüssel | Wert | 3020 HE | 3030 Plus |
|---|---|---|---|
| `glycol_temp` | Glykol, °C | ja | ja |
| `hot_water_temp` | Warmwasser, °C | nein | ja |
| `heat_command` | Wärmebefehl, °C (Sollwert nur ohne aktive Klimaanlage) | ja | nein |
| `hot_water_target` | Warmwasser-Ziel, °C (0 = aus) | ja | nein |
| `room_temp` | Raumtemperatur, °C | ja | nein |
| `hot_water_boost` | `true` / `false` | ja | nein |
| `gas_on` | `true` / `false` | ja | nein |
| `electric_allowed` | erlaubte Elektro-Leistung, W | ja | nein |
| `electric_applied` | angewendete Elektro-Leistung, W | ja | nein |
| `pcb_temp` | Platinentemperatur, °C | ja | nein |
| `water_temp` | Wassertemperatur, °C | ja | nein |
| `battery_voltage` | Batteriespannung, V | ja | nein |
| `mains_current` | Netzstrom, A | ja | nein |
| `burner_fan` | Brennerlüfter, U/min | ja | nein |

Beispiel (3030 Plus): `{"glycol_temp":45.2,"hot_water_temp":57.2}`

**Home-Assistant-Entities:** Eine Entity erscheint erst, wenn ihr Wert zum ersten Mal empfangen wurde. Ein Modell, das einen Wert nicht liefert, bekommt die Entity nie. Alle haben die Verfügbarkeit des Adapters und des Beobachters.
Die Namen sind `Glycol temperature`, `Hot water temperature`, `Heat command`, `Hot water target`, `Room temperature`, `Hot water boost` (Binary Sensor), `Gas` (Binary Sensor), `Electric power allowed`, `Electric power applied`,
`PCB temperature` (Diagnose), `Water temperature`, `Battery voltage` (Diagnose), `Mains current` und `Burner fan`. Kennung `<node_id>_<id>_bus_<Schlüssel>`, Discovery-Topic
`<discovery_prefix>/sensor/<node_id>_<id>/bus_<Schlüssel>/config` (`binary_sensor` für die beiden Binary Sensoren).

| Symptom | Ursache / Abhilfe |
|---|---|
| Keine Entities, `availability` = `online` | Falsches Modell eingeschaltet (dieselbe Frame-ID hat bei der 3020 HE und der 3030 Plus einen anderen Inhalt) oder die Werte liegen außerhalb der Grenzen. `slave.observer on` zeigt die Frames im Log. |
| Keine Entities, `availability` fehlt | Es kommen keine gültigen Frames an: Verkabelung, LIN-Baustein und Leitung prüfen (3020 HE: 9600 8N2, 3030 Plus: 9600 8N1, enhanced). `slave.observer on` zeigt, was ankommt. Nach 30 s geht `lin/bus_fault` auf `ON`. |
| `availability` = `offline` | Seit 30 s kein gültiger Frame: Bedienteil getrennt oder Bus still. Die Werte bleiben in `state` stehen, die Werte-Entities sind in Home Assistant nicht verfügbar. Gleichzeitig geht `lin/bus_fault` auf `ON` (auch kurz nach dem Start, wenn noch nie ein Frame kam). |

## 12. BT-Devices (`bt/<id>/…`)

Jedes **aktive** BT-Device mit MQTT-Schnittstelle stellt seine Werte unter `<base>/bt/<id>/…` bereit (`<id>` ist die Kennung des Geräts; aktiv wird es mit `dev.<id>` und `<id>.mac`, siehe [BT_DEVICES.md](BT_DEVICES.md)).
Das gilt **in jeder Rolle**, auch im Slave-Betrieb mit `inetbox`. In Home Assistant erscheint es als eigenes Gerät `<node_id>_<id>`, verbunden mit dem Adapter. Die Regeln und die Topics `state`, `availability`, `<n>/set` und `command_result`
sind die des Master-Bereichs (Abschnitt 10, mit `bt/<id>` statt `master/<id>`); der Busfehler heißt hier **`bt/<id>/bus_fault`** (nicht `lin/bus_fault`), `ON`/`OFF`, retained, nur bei Änderung. Die Werte eines Geräts
stehen bei dem Gerät. Dieselben Funktionen gibt es über RS485 (`#:CA…#` und `#:Ca…#`, [RS485.md](RS485.md)).
