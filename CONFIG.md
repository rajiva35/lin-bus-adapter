# Laufzeit-Konfiguration (`cfg`)

Alles, was vom Fahrzeug oder der Umgebung abhängt, wird über die USB-Konsole eingestellt und in NVS gespeichert. Pins, UART-Nummern,
MQTT-Topic-Aufbau, Discovery-Namen und die OTA-URL bleiben fest im Code (Kconfig).

## Bedienung

```
cfg                      alle Werte (* = nicht gespeichert, (Standard) = Standardwert)
cfg get <key>            Wert, Hilfetext, Bereich, ob Neustart nötig ist
cfg set <key> <wert>     setzt NUR im RAM; Leerzeichen im Wert sind erlaubt, leer = ""
cfg save                 schreibt die geänderten Werte in den Speicher
cfg reset <key>|all      zurück auf Standard (RAM; dauerhaft erst mit cfg save)
```

Nach einem Neustart gilt wieder der **gespeicherte** Stand: ein Fehlversuch am Bus bleibt also nicht hängen. Werte gleich dem
Standard werden nicht gespeichert, sondern gelöscht, damit geänderte Firmware-Standards nach einem Update wirken. Geheime Werte
(Passwörter) werden bewusst im Klartext angezeigt, die Konsole ist nur per USB erreichbar.

`lin brk`, `lin cs`, `lin echo` und `lin baud` ändern den laufenden Master und übernehmen den Stand automatisch als *ungespeicherte*
Änderung in `cfg`; ein gefundener guter Wert braucht dann nur noch `cfg save`.

## WLAN, MQTT, OTA ein- und ausschalten

* **WLAN ist standardmäßig aus.** Der Schalter ist `wifi.enable` (Standard `off`). Er wirkt **sofort und ohne Neustart** und schaltet WLAN,
  MQTT und OTA gemeinsam. Eine gesetzte SSID allein schaltet nichts mehr ein.
* **Einschalten braucht `wifi.ssid`.** `cfg set wifi.enable on` ohne SSID wird abgelehnt; die Zugangsdaten müssen also zuerst über die
  USB-Konsole gesetzt werden (über RS485 lassen sie sich nicht einstellen).
* MQTT läuft, wenn WLAN läuft **und** `mqtt.uri` gesetzt ist. Beim Ausschalten meldet der Adapter vorher `offline` auf `<base>/status`.
* **Ausschalten bei laufendem OTA ist nicht möglich** (Konsole: `cfg set wifi.enable off` wird abgelehnt, RS485: Fehler `0x05`). Erst das
  Update abbrechen.
* `wifi.*` und `mqtt.*` werden bei jedem Einschalten aus dem **aktuellen RAM-Stand** gelesen, auch ungespeichert. Änderungen im laufenden
  Betrieb gelten ab dem nächsten Aus/Ein (`cfg set wifi.enable off`, dann `on`), nicht erst nach einem Neustart.
* **Dauerhaft oder nur zum Testen:**
  * Konsole: `cfg set wifi.enable on` gilt nur im RAM. Erst `cfg save` macht es dauerhaft (ein Neustart ohne Speichern schaltet WLAN wieder aus).
    So lässt sich testen, bevor man speichert.
  * RS485: `#:CW>#` / `#:CW<#` setzen **und speichern** sofort, aber nur `wifi.enable`. Andere ungespeicherte `cfg`-Änderungen bleiben
    ungespeichert. Konsole und RS485 ändern denselben Schlüssel, das eine sieht das Ergebnis des anderen.
  * Beim Start läuft WLAN, wenn der **gespeicherte** Wert `on` ist und eine SSID gesetzt ist (sonst Log-Warnung, WLAN bleibt aus).
* `wifi.ssid2`/`wifi.pass2` = Rückfallnetz (nach 5 Fehlversuchen abwechselnd). Eine nur gesetzte `ssid2` aktiviert nichts.
* Erstinbetriebnahme: `cfg set wifi.ssid …`, `cfg set wifi.pass …`, `cfg set mqtt.uri mqtt://host:1883`, `cfg set wifi.enable on`
  (testen), wenn alles passt `cfg save`. Kein Neustart nötig.
* **Einmaliger Effekt beim Update auf diese Version:** Ein Gerät mit gesetzter SSID, aber ohne `wifi.enable`, startet mit WLAN aus.

## Schlüssel

| Schlüssel | Wirkt | Standard | Bedeutung |
|---|---|---|---|
| `wifi.enable` | sofort | `off` | WLAN (und damit MQTT/OTA) ein/aus; Einschalten nur mit SSID. Auch per RS485 `#:CW>#`/`#:CW<#` (dort sofort gespeichert) |
| `wifi.ssid`, `wifi.pass` | beim nächsten Einschalten | leer | Primäres Netz (Passwort leer = offen, sonst 8..63 Zeichen) |
| `wifi.ssid2`, `wifi.pass2` | beim nächsten Einschalten | leer | Rückfallnetz |
| `ota.token` | beim nächsten OTA-Start | leer | GitHub-Token (PAT) für OTA aus einem privaten Repository. Leer = Standard aus menuconfig (`LBA_GITHUB_OTA_TOKEN`). **Wird nie angezeigt** (`<gesetzt, N Zeichen>`); `cfg save` legt es im NVS ab (überlebt OTA). Details: `OTA.md` |
| `mqtt.uri`, `mqtt.user`, `mqtt.pass` | beim nächsten Einschalten | leer | Broker (`mqtt://`, `mqtts://`, `ws://`, `wss://`), leer = MQTT aus |
| `tz` | Neustart | Kconfig (CET/CEST) | POSIX-Zeitzone |
| `truma.checksum` | Neustart | `enhanced` | Truma-Slave: `classic` oder `enhanced` |
| `truma.observer` | Neustart | aus | Truma-Slave: nur mithören |
| `master.baud` | sofort | 19200 | Baudrate des Masters (1200..20000) |
| `master.stop` | sofort | 1 | Stoppbits des Masters |
| `master.checksum` | sofort | `enhanced` | Standard-Prüfsumme (`classic`, `enhanced`, `enhanced-np`) |
| `master.brk_bits` | sofort | 13,5 | Break-Länge in Bitzeiten (10..30) |
| `master.delim` | sofort | 0 | Zusätzliche High-Zeit nach dem Break in µs |
| `master.echo` | sofort | an | Echo der eigenen Sendedaten prüfen |
| `master.resp` | sofort | 1,4 | Faktor für Antwort-/Frame-Timeout |
| `master.gap_ms` | sofort | 0 | Mindestabstand zwischen Frames (0 = automatisch) |

`master.*` wirkt auch in der Slave-Rolle einstellbar, greift aber erst, wenn der Master läuft. Die Rolle selbst liegt weiter im NVS-Namespace
`lba_role` (`role set …`). RS485-Baudrate ist fest (durch den Master vorgegeben).

## Verhalten bei Updates und Rollback

* Die NVS-Partition liegt außerhalb der OTA-Slots; ein Update ändert sie nicht. Verloren geht die Konfiguration nur bei einem
  Komplett-Erase des Flashs.
* **Schema nur additiv:** Neue Schlüssel bekommen Standardwerte, bestehende werden nie umbenannt oder umtypisiert. Dadurch liest auch
  die ältere Firmware nach einem Rollback dieselben Werte und ignoriert unbekannte Schlüssel. Ein inkompatibler Wunsch bekommt einen
  **neuen** Schlüsselnamen. Schlüsselnamen sind höchstens 15 Zeichen lang (NVS-Grenze, vom Test geprüft).
* Beim Laden wird jeder Wert geprüft; ein ungültiger fällt einzeln auf seinen Standard zurück und wird im Log gemeldet. Der Start bricht
  nie wegen der Konfiguration ab. Wurde die Konfiguration von einer neueren Firmware geschrieben (`_ver` größer als bekannt), steht
  eine Warnung im Log.
* Noch nicht gebaut: ein Boot-Zähler, der nach wiederholten Fehlstarts die gespeicherte Konfiguration ignoriert.
