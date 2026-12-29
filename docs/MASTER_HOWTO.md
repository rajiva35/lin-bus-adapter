# Howto: Vom Protokoll zum eigenen Master-Device (Beispiel: Dometic-Kühlschrank am CI-Bus)

[🇩🇪 Deutsch](MASTER_HOWTO.md) | [🇬🇧 English](MASTER_HOWTO.en.md)

> **Ziel:** Dieses Dokument zeigt den Weg, wie man für ein Gerät an einem LIN-/CI-Bus ein **Master-Device** für diesen Adapter baut: vom Herausfinden des Protokolls
> (Reverse Engineering) über das Verifizieren mit dem USB-Debugger bis zur C++-Klasse, die autonom läuft. Als Beispiel dient der **Dometic-Kühlschrank**
> (RC/RCL/RCS/RCD 10). Das Howto zeigt nur die **Schritte**; Frames, Bits und Fehlercodes des Kühlschranks stehen in [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md).

> **Warnung:** Das Dometic-Protokoll stammt aus Community-Quellen (Projekt `Morett85/esphome-dometic-cibus`, getestet an einem RCL 10.4EP) und ist **nicht von
> Dometic veröffentlicht**. Am Gerät prüfen (CI-Option im Menü aktivieren, Pinbelegung laut Montageanleitung). Ein falscher Steuerframe kann Betriebsart und Stufe verstellen.
> **Nachbau auf eigene Gefahr.**

> **Pflege:** Deutsch und Englisch werden **gemeinsam** geändert.

---

## Überblick

| Phase | Ziel | Werkzeug |
|---|---|---|
| 1. Protokoll sammeln | Baudrate, IDs, Prüfsumme, Bedeutung der Bytes | Community-Quellen, Anleitung, **Observer/Sniffer** des Adapters |
| 2. Adapter vorbereiten | Rolle Master, Parameter | `role`, `lin …`, `cfg …` |
| 3. Bus prüfen | Break, Sync, Echo, Timing | `lin hdr`, Oszilloskop |
| 4. Lesen | Slave antwortet, Prüfsumme und Bytes plausibel | `lin rx` |
| 5. Schreiben | Steuerframe wirkt, Gerät bestätigt | `lin tx`, `lin txrx` |
| 6. Werte speichern | Konfiguration überlebt Neustart und OTA | `cfg save` |
| 7. C++-Device | Status lesen, Schreiblogik, MQTT autonom | `MasterDevice` |
| 8. Host-Test | Logik ohne Hardware absichern | `host_test/` |
| 9. MQTT/HA, Dauertest | Bedienung und Zuverlässigkeit | MQTT, `status`, Log |

Die Phasen 2 bis 6 macht man **mit dem USB-Debugger von Hand**. Erst wenn jedes Detail am Gerät bestätigt ist, wird es in Phase 7 zu Code. So sucht man Fehler im Protokoll nicht im eigenen Programm.

## 0. Voraussetzungen

| Was | Woher |
|---|---|
| Adapter-Hardware (ESP32 + TJA1021) | [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md) |
| Firmware geflasht, USB-Konsole erreichbar (115200 Baud) | [ENTWICKLUNG.md](ENTWICKLUNG.md), Abschnitt „Flashen beim Entwickeln“ |
| Gerät am Bus, 12 V versorgt, **beim Kühlschrank: CI-Option im Menü aktiviert** | Gerätedoku, Montageanleitung |
| Oszilloskop oder Logikanalysator (optional, für Break und Timing) | [LIN_MASTER.md](LIN_MASTER.md), Abschnitt „Break messen“ |

---

## 1. Protokoll herausfinden (Reverse Engineering)

Ziel ist eine **Protokollbeschreibung** als eigene Datei im Stil von [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md): Quellen, physikalische Parameter, Frames Byte für Byte, Fehlercodes und
ein **Status je Aussage** („Quelle“ oder „am Gerät bestätigt“). Alles, was nur aus einer Quelle stammt, gilt als unverifiziert, bis es am Gerät bestätigt ist.

**1.1 Quellen sammeln.** Gerätehersteller veröffentlichen CI-/LIN-Protokolle selten. Hilfreich sind:

* Community-Projekte (ESPHome, Home Assistant, Foren) und deren Tabellenblätter. Beim Dometic ist das `Morett85/esphome-dometic-cibus`.
* Montage- und Bedienungsanleitung: Welcher Anschluss, welche Option muss am Gerät aktiviert werden, welche Fehlercodes gibt es?
* Typenschild und Baureihe notieren: Ein Protokoll gilt oft nur für eine Serie, nicht für jedes Modell.

**1.2 Selbst mitschneiden (Sniffer).** Gibt es am Bus schon einen funktionierenden Master (z. B. das Originalbediengerät), kann der Adapter **nur mithören** und nichts senden:

```bash
cfg set slave.observer on       # Rolle Slave, kein Slave-Gerät aktiv (dev.inetbox aus, Standard)
cfg set slave.baud 19200        # vermutete Baudrate, bei Bedarf variieren
cfg set slave.stop 1
cfg set slave.checksum enhanced # oder classic; bei einem Truma-Bus enhanced-np
cfg save
reboot
```

Die Frames erscheinen im Log als INFO (Beschreibung: [USB_DEBUGGER.md](USB_DEBUGGER.md), „Observer / Sniffer einrichten“). Parallel zum Bus anschließen, nichts anderes senden.
Wer eine Baudrate rät, erkennt die richtige daran, dass Header und Prüfsummen sauber erscheinen und keine unvollständigen Frames gemeldet werden. Alternativ ein Logikanalysator mit LIN-Decoder.

**1.3 Bedeutung der Bytes herausfinden.** Eine Sache am Gerät ändern (Stufe, Modus, Ein/Aus), die Frames **vorher und nachher vergleichen** und festhalten, welches Bit sich bewegt hat.
Dazu gehören auch: Welche IDs sendet der Master, welche der Slave (Status)? In welchem Takt kommt der Master-Frame (Heartbeat)? Was zeigt das Gerät, wenn der Master fehlt (beim Kühlschrank: **W04 „no CI master“**)?

**1.4 Festhalten.** Alles in die Protokolldatei, mit Datum und Stand. Beispiel aus [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md) (laut Quelle): LIN 2.x, Adapter ist Master, 19200 8N1,
Prüfsumme **enhanced**, Status in ID `0x0C` vom Kühlschrank, Steuerung in ID `0x0B` vom Master, Änderungen über einen **SYNC-Impuls** im Steuerframe.

---

## 2. Adapter als Master vorbereiten (einmalig)

```bash
role set master
reboot
role                   # Ausgabe: "Gewählt: master, aktiv: master"
```

> Die Rolle liegt im NVS (Namespace `lba_role`) und bleibt über Updates und OTA erhalten. „aktiv“ weicht ab, wenn die Bus-Prüfung beim Start fehlschlug (siehe [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md)).

**Master-Parameter prüfen.** Die Standardwerte kommen aus `menuconfig` und passen für den Dometic bereits (19200, 8N1, enhanced, Break 13,5 Bit, Echo an). Für ein anderes Gerät die Werte aus Phase 1 setzen
(wirkt sofort im RAM, gespeichert wird erst in §6):

| Einstellung | Befehl | Standard | `cfg`-Schlüssel |
|---|---|---|---|
| Baudrate, Stoppbits | `lin baud 19200 1` | 19200, 1 | `master.baud`, `master.stop` |
| Prüfsumme | `lin cs enhanced` | enhanced (PID **mit** Parität) | `master.checksum` |
| Break-Länge | `lin brk bits 13.5` | 13,5 Bit | `master.brk_bits` |
| Delimiter extra | `lin brk delim 0` | 0 µs | `master.delim` |
| Echo-Prüfung | `lin echo on` | an | `master.echo` |
| Antwort-Timeout-Faktor | (nur `cfg set master.resp 1.4`) | 1,4 | `master.resp` |

`lin status` zeigt alle berechneten Zeiten (Break, Delimiter, Header, Frame-Maximum, Antwort-Timeout) und die Zähler.

---

## 3. Bus prüfen: nur Header, **keine** Datenframes

```bash
lin hdr 0x3D 100 50     # 100 Header (Break + Sync + PID 0x7D) im Abstand von 50 ms; Anzahl 0 = bis "lin stop"
lin status              # Zähler: ok=100 echo=0 erwartet
```

* Jeder `lin hdr` setzt die Zähler von `lin status` auf 0. Bei fester Anzahl meldet der Adapter am Ende `Header-Test beendet: N gesendet, M fehlgeschlagen`.
* **`ECHO_ERROR`:** Der Adapter liest seine eigenen Sendedaten auf RX zurück. Fehlt das Echo, stimmt etwas an der Hardware nicht (Transceiver fehlt oder defekt, Kollision, Kurzschluss).
  Bei `lin hdr` zeigt `lin trace on` die tatsächlich zurückgelesenen Bytes (`Echo empfangen=[00 55]`, bei keinem Byte `Echo empfangen=nichts` mit dem Pegel am RX-Pin); Konsolenbefehle wie `lin rx` und `lin tx` drucken das in ihrer eigenen Ausgabe. Nur für Experimente ohne Transceiver `lin echo off`.
* Mit Oszilloskop (Trigger auf die fallende Flanke am TX-Pin, 1 ms/div) bei **19200 Baud** (1 Bitzeit = 52,1 µs):
  * Break-Low mindestens 13 Bitzeiten (Spezifikation: 677 µs), der Adapter sendet standardmäßig 13,5 Bit = 703 µs. Die Dometic-Quelle sendet ca. 18 Bit (937 µs).
  * Delimiter (High nach dem Break) mindestens 1 Bitzeit (52 µs).
  * Sync-Byte `0x55`: Bitbreite 52 µs.
  * Header gesamt nominal etwa 1,8 ms, Spezifikation höchstens 2,48 ms.
* Ist der Break zu kurz oder instabil (das Gerät antwortet nicht): `lin brk bits 18` testen, dauerhaft über `cfg set master.brk_bits 18` und `cfg save` (oder Kconfig `LIN_MASTER_BREAK_BITS_X10 = 180`).
  Kleine Abweichungen zwischen Rechnung und Messung sind normal; solange die Mindestwerte eingehalten sind, ist keine Anpassung nötig.

---

## 4. Slave ansprechen und lesen (`lin rx`)

> `lin rx 0x0C 8` ist **kein** passives Mitlesen, sondern eine **Master-Anforderung** (SUBSCRIBE): Der Master sendet den Header, der Slave antwortet. Hier prüfen wir, ob der Slave
> vorhanden ist, und validieren das Protokoll (Prüfsumme, Bytes, Timing), **bevor** wir etwas schreiben.

```bash
lin status                 # Master-Konfiguration prüfen
lin rx 0x0C 8              # Status anfordern (PID 0x4C, 8 Datenbytes)
```

Beispielausgabe (Dometic: an, DC12, Performance, Stufe 5, Kompressor aus):

```
LIN SUB id=0x0C pid=0x4C enhanced len=8 [22 05 00 01 00 00 80 80] -> OK 3.2 ms
```

**Fehlerfälle (hier abbrechen, nicht schreiben):**

| Ausgabe | Bedeutung |
|---|---|
| `TIMEOUT` | Slave antwortet nicht: Baudrate, Break, Option am Gerät (CI aktiviert?), Verkabelung |
| `CHECKSUM` | Antwort kam, Prüfsumme falsch: `lin cs enhanced-np` (PID ohne Parität) oder `classic` probieren, andere Baudrate testen |
| `ECHO_ERROR` | Hardware, siehe §3 |

**Plausibilität (Dometic, Auszug):** D0 `0x22` = Versorgung DC12 (Bits 0–1 = 2), Modus Performance (Bits 3–4 = 0), Bit 5 = 1, Kompressor aus (Bit 6 = 0). D1 `0x05` = Stufe 5.
D6 `0x80` = Fehlercode 0 (Bits 0–6), D7 `0x80` = eingeschaltet. **Ändert man am Gerät etwas, muss sich das passende Bit im nächsten Status ändern.** Das ist der Beweis, dass Bytes und Deutung stimmen.
Abweichungen vom Dokumentierten gehören in die Protokolldatei.

---

## 5. Steuern: erster Schreibframe

> Vor dem ersten Schreiben: Der Status aus §4 kommt plausibel. Ein Steuerframe mit falschen Werten kann Betriebsart und Stufe verstellen. **Immer** die Bits, die das Gerät selbst vorgibt (beim Kühlschrank
> die Versorgungsbits aus D0 des Status), aus dem zuletzt gelesenen Status übernehmen.

Drei Befehle schreiben (alle laufen **in einem Bus-Auftrag**, es kommt kein anderer Verkehr dazwischen, und die Pausen hängen nicht von der Tippgeschwindigkeit ab):

| Befehl | Ablauf |
|---|---|
| `lin tx <id> <Bytes…>` | ein Frame senden |
| `lin txrx <id> <Bytes…> rx <id> [len] [wait <ms>]` | Frame senden, `wait` ms warten, einen Frame **lesen** |
| `lin txtx <id> <Bytes…> tx <id> <Bytes…> [rx <id> [len]] [wait <ms>]` | Frame senden, `wait` ms warten, **zweiten Frame senden**, optional danach einen Frame lesen |

Beispiel Dometic (Stufe 4, Performance, an, DC12), Frame `0x0B`; die Bytes stehen in [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md). Der **SYNC-Impuls** der Quelle (*Frame mit SYNC, rund 40 ms warten, derselbe Frame ohne SYNC, danach Status lesen*) ist genau ein `lin txtx`:

```bash
lin txtx 0x0B 22 04 80 00 00 00 00 88 tx 0x0B 22 04 80 00 00 00 00 80 rx 0x0C 8 wait 40
```

Zeigt der Status danach **Stufe 4**, ist die Schreibrichtung verifiziert. Zum Gegenprüfen der Quelle lassen sich Pause und Reihenfolge variieren (`wait 20`, `wait 80`, ohne zweiten Frame mit `lin txrx`):
So findet man heraus, wie genau der Kühlschrank die 40 ms nimmt und ob der SYNC-Frame allein reicht. **Ergebnisse hier eintragen.**

> Die Pause läuft über den FreeRTOS-Tick (1 ms) und überlappt mit dem normalen Frame-Abstand des Masters; sie ist also auf etwa 1 ms genau und mindestens `wait` lang. Wer es wissen will, misst sie am Oszilloskop
> zwischen den beiden Headern.
>
> Während der Handversuche sendet niemand Steuerframes. Der Kühlschrank kann deshalb **W04 „no CI master“** zeigen. Das ist hier erwartbar und verschwindet mit dem Device aus §7.

---

## 6. Gute Werte **dauerhaft speichern**

```bash
cfg set master.baud 19200
cfg set master.stop 1
cfg set master.checksum enhanced
cfg set master.brk_bits 13.5      # oder 18, falls gemessen
cfg set master.delim 0
cfg set master.echo on
cfg set master.resp 1.4
cfg save
```

Nach jedem `reboot` und OTA gilt diese Konfiguration. Danach alles aus §2 bis §5 einmal ohne Handeingriff wiederholen (`lin status`, `lin rx`).

---

## 7. Das C++-Device (`MasterDevice`)

Der USB-Debugger war die **Verifikation**. Im Betrieb übernimmt ein `MasterDevice` den Bus. Das Gerät `dom_rc10` (Kühlschrank) in `main/dometic_fridge.*` ist die vollständige Vorlage. Seine Aufgaben:

1. **Status lesen:** Frame `0x0C` zyklisch (alle 2 s), Zustand und Verfügbarkeit bei Änderung veröffentlichen. Mehrere Fehler in Folge machen das Gerät „offline“.
2. **Schreiben:** Nur auf Befehl und nur auf Basis eines **frisch gelesenen** Status (alle nicht geänderten Werte und die Versorgungsbits kommen von dort, damit Änderungen am Gerät selbst nicht überschrieben werden). Dann SYNC-Impuls (Frame mit SYNC, 40 ms, Frame ohne SYNC), danach `0x0C` lesen und prüfen; bei Abweichung begrenzt wiederholen.
3. **Fehler behandeln:** Timeout oder Prüfsummenfehler zählen und nicht zum Schreiben führen. Ist das Gerät offline, Befehle sofort ablehnen und nichts auf Vorrat halten.
4. **Heartbeat:** Die Quelle des Protokolls sendet den Steuerframe zusätzlich zyklisch. `dom_rc10` tut das nicht. Zeigt das Gerät im Betrieb W04, ist ein zyklischer Frame mit den zuletzt gelesenen Werten nachzurüsten (zweiter Slot mit niedrigerer Priorität). Ob und in welchem Abstand das Gerät einen Heartbeat braucht, lässt sich vorher mit `lin repeat <abstand_ms> tx …` ausprobieren (siehe [USB_DEBUGGER.md](USB_DEBUGGER.md)). Ohne echtes Gerät hilft ein zweiter Adapter als **Debug-Slave** (`dev.dbg_slave`, feste Antworten auf eine Frame-ID, [SLAVE_DEVICES.md](SLAVE_DEVICES.md), Abschnitt 7).
5. **MQTT:** Zustand (JSON), Verfügbarkeit, Befehle und Quittungen über die allgemeine Schnittstelle `MqttDevice` (Schritt 6).
6. **RS485:** Funktionen lesen und schreiben sowie den Schreibstatus über die allgemeine Schnittstelle `Rs485Device` (Schritt 7).

**Bausteine im Projekt:**

| Datei | Zweck |
|---|---|
| `components/lin_master/lin_master.h` | `MasterDevice` (`type()`, `name()`, `next(now_ms, Slot*)`, `on_done(...)`), `Slot`, `Request`, `Result`, `LinMaster::execute()`, `execute_pair()`, `execute_sequence()`, `add_device()`, `enum class MASTER_DEVICE` |
| `components/lin_master/lin_profile.h` | `LinProfile` (feste LIN-Leitung des Geräts), Frame-ID-Masken `ids()` / `id_range()` |
| `components/lin_master/lin_scheduler.cpp` | Scheduler: fragt alle aktiven Geräte mit `next()`, führt eine Sequenz aus, zählt je Gerät |
| `components/lin_master/lin_scheduled.*` | `ScheduledFrame`: kleinste Vorlage für ein Gerät (zyklischer Frame, Raster ca. 1 ms, kein Aufholen bei Verspätung) |
| `main/master_registry.*`, `main/master_devices.*` | Registry (Descriptor, Verträglichkeit, Schalter `dev.<id>`, Discovery) und Tabelle der Geräte, siehe [MASTER_DEVICES.md](MASTER_DEVICES.md) |
| `main/dometic_fridge.*`, `main/dometic_proto.*` | `dom_rc10` als Vorlage: Profil, Frame-IDs, Descriptor, Zustandsmaschine (Lesen, Schreiben, MQTT); Protokoll als reine Funktionen |
| `main/master_device_mqtt.h` | `MqttDevice`: MQTT-Schnittstelle eines Geräts (allgemein) |
| `main/rs485_device.h` | `Rs485Device`: RS485-Schnittstelle eines Geräts (allgemein) |
| `main/master_mqtt.*` | MQTT im Master-Betrieb: `status`, `info/…`, Discovery des Adapters und der aktiven Geräte, Topics der Geräte unter `<base>/master/<id>/…` |
| `host_test/test_lin_master.cpp`, `host_test/test_master.cpp`, `host_test/test_dometic.cpp` | Slave-Simulation und Scheduler (§8), Registry, Kühlschrank-Gerät gegen eine Kühlschrank-Simulation |
| `host_test/test_rs485_master.cpp`, `host_test/dometic_sim.h` | RS485-Befehl `CM` gegen ein Fake-Gerät und gegen die Kühlschrank-Simulation (`dometic_sim.h` teilt sich der Test mit `test_dometic.cpp`) |

**Schritte:**

1. Klasse von `MasterDevice` ableiten (`type()` = `DEVICE`, `name()` = Kennung), Dateien unter `main/` anlegen und in `main/CMakeLists.txt` eintragen (Vorlage: `main/dometic_fridge.*`).
2. **Kennung** (1..11 Zeichen aus `a-z 0-9 _`, weil `dev.<id>` höchstens 15 Zeichen haben darf) und **alle festen Werte als `constexpr`**: `LinProfile` (Baudrate, Stoppbits, Prüfsumme, Break, Delimiter), Frame-ID-Maske, Version, Lesetakt und Ähnliches. `static_assert(master_id_valid(kId))`. Es gibt keinen Konfigurationsschlüssel außer dem Schalter.
3. `MasterDeviceDesc` mit Fabrikfunktion (und, wenn das Gerät Entitäten hat, der Discovery-Funktion) anlegen und in `main/master_devices.cpp` in die Tabelle eintragen. Mehr braucht es nicht: Schalter `dev.<id>`, `master list`, Schreibwächter, Start, Leitung und Discovery-Aufräumen entstehen aus dem Eintrag. **Nicht** in `main.cpp` anmelden.
4. Die **Frame-Bau-Funktion rein** halten (nur Bytes rein, Bytes raus, keine UART-Aufrufe): Sie ist dann auf dem Host testbar.
5. Texte (Konsole, Log) wie überall über die Tabellen `lba_text_*.h` (siehe [LANGUAGE.md](LANGUAGE.md)).
6. **MQTT-Anbindung:** Zusätzlich von `MqttDevice` (`main/master_device_mqtt.h`) erben: `command_suffixes()` (z. B. `power/set`), `on_command()` (Main-Loop, kurz, nie auf dem Bus warten), `collect(full, out)` (nur Änderungen liefern, bei `full` alles; abgefragt wird erst wieder, wenn die vorige Ausgabe angenommen ist. Wer viele Werte hat, verteilt sie auf mehrere Abfragen und merkt sich `full` selbst). Im Descriptor `mqtt_of` setzen und, wenn das Gerät Entitäten hat, die Discovery-Funktion. `MasterMqtt` legt die Topics unter `<base>/master/<id>/…` an, abonniert die Befehle und veröffentlicht die Werte; das Gerät kennt nur Endstücke wie `state`.

7. **RS485-Anbindung (optional):** Zusätzlich von `Rs485Device` (`main/rs485_device.h`) erben und im Descriptor eine **feste Adresse** `rs485_id` (1..14 ohne 13, eindeutig, nie ändern) samt Hook `rs485_of` setzen; mehr braucht der Befehl `CM` ([RS485.md](RS485.md)) nicht. Das Gerät liefert die Meta-Werte (`rs485_online()`, `rs485_bus_fault()`, `rs485_write_state()`) und legt die Funktionen ab `0x10` selbst fest (`0x01`..`0x0F` sind Meta und nie selbst zu belegen): `rs485_read(fn, &wert)` liefert 16 Bit aus dem Stand der zyklischen Abfrage, ohne Busverkehr (offline: `rs485_dev::OFFLINE`, keine veralteten Werte). `rs485_write(fn, wert)` prüft, merkt den Wunsch **wie ein MQTT-Befehl** vor und antwortet sofort (nicht schreibbar oder Wert ungültig: `BAD_PARAM`, unbekannt: `UNKNOWN_FUNCTION`, offline: `OFFLINE`). Funktionen ab `0xC0` sind **breit** (11-Bit-Wert, [RS485.md](RS485.md), Abschnitt „Breite Funktionen“): Lesen läuft über `rs485_read` mit der Funktionskennung (`rs485_wide_fn(n)` = `0xC0`, `0xC8`, …), Schreiben über `rs485_write16(fn, wert)`. Ein Gerät ohne breite Funktionen muss nichts tun (Vorgabe: `UNKNOWN_FUNCTION`) und vergibt eigene Funktionen nur im Bereich `0x10`..`0xBF`. Das Ergebnis meldet der Schreibstatus: bei der Annahme sofort `RS485_WS_RUNNING`, am Ende `RS485_WS_OK` oder `RS485_WS_FAILED`; ein später vorgemerkter Wunsch darf das Ergebnis eines früheren nicht als fertig melden (Vorlage: `finish_rs485()`). Die Methoden laufen im RS485-Task, kurz und ohne zu blockieren, der Zustand liegt hinter dem Mutex des Geräts. Das Ergebnis steht nicht in `command_result` (nur MQTT); Änderungen erreichen MQTT über den gelesenen Status.

**Minimales Gerüst** (gekürzt, nach `main/dometic_fridge.*`; `next()` und `on_done()` laufen im Master-Task, dürfen nur kurze Aktionen ausführen und nie blockierend warten, deshalb Zeitplan über `now_ms` statt `vTaskDelay`; die MQTT-Methoden laufen in der Main-Loop, die RS485-Methoden im RS485-Task, der gemeinsame Zustand liegt hinter einem Mutex):

```cpp
class DometicFridge : public lin::MasterDevice, public MqttDevice, public Rs485Device {
 public:
  static constexpr const char *kId = "dom_rc10";
  static constexpr uint32_t kPollMs = 2000;  // fest im Quelltext, nicht per cfg einstellbar

  lin::MASTER_DEVICE type() const override { return lin::MASTER_DEVICE::DEVICE; }
  const char *name() const override { return kId; }

  // Was will das Gerät als Nächstes auf dem Bus? Idempotent, kurz, nie blockieren (der Scheduler fragt etwa jede Millisekunde).
  bool next(uint32_t now_ms, lin::Slot *out) override {
    std::lock_guard<std::mutex> lock(mu_);
    if (phase_ == Phase::WRITE) {  // 3. SYNC-Impuls in EINER Sequenz (in on_done gebaut)
      *out = write_slot_;
      return true;
    }
    if (phase_ == Phase::PRE_READ || pending_.any()) {  // 2. Befehl vorgemerkt: erst ein frischer Status
      phase_ = Phase::PRE_READ;
      *out = lin::Slot::single(status_request(), kPrioWrite, now_ms);
      return true;
    }
    if (!have_deadline_ || (int32_t) (now_ms - next_poll_ms_) >= 0) {  // 1. Status lesen (Subscribe 0x0C, 8 Bytes)
      *out = lin::Slot::single(status_request(), kPrioStatus, now_ms);
      return true;
    }
    return false;
  }

  // Nach der Ausführung: Ergebnisse auswerten, Zeitplan fortschreiben. Der Scheduler hat die Sequenz ausgeführt.
  void on_done(const lin::Slot &, const lin::Result *r, size_t n, uint32_t now_ms) override {
    std::lock_guard<std::mutex> lock(mu_);
    next_poll_ms_ = now_ms + kPollMs;
    have_deadline_ = true;
    handle_status(r[0]);  // Status übernehmen, Fehler in Folge zählen (offline nach kOfflineAfter)
    if (phase_ == Phase::PRE_READ) {
      // Ziel = frischer Status + Wunsch. Schon erreicht: nichts schreiben, "OK". Sonst write_slot_ bauen:
      //   {Frame mit SYNC, 0}, {derselbe Frame ohne SYNC, 40 ms}, {Status lesen, 40 ms}; phase_ = WRITE
    } else if (phase_ == Phase::WRITE) {
      // r[2] = zurückgelesener Status. Ziel erreicht: "OK". Sonst dieselbe Sequenz wiederholen (höchstens kWriteTries),
      // danach "ERROR … not applied". Am Ende phase_ = IDLE.
    }
  }

  // MqttDevice (Main-Loop): Endstücke der Befehle, Befehl annehmen (ungültig oder offline: sofort ablehnen, sonst Wunsch merken),
  // Werte liefern (Zustand als JSON, Verfügbarkeit, Quittungen).
  std::vector<std::string> command_suffixes() const override;
  void on_command(const std::string &suffix, const std::string &payload) override;
  void collect(bool full, std::vector<MqttOut> *out) override;

  // Rs485Device (RS485-Task): Meta-Werte, Funktionen ab 0x10 lesen, schreiben (merkt den Wunsch vor wie on_command, Ergebnis im Schreibstatus).
  bool rs485_online() const override;
  bool rs485_bus_fault() const override;
  uint8_t rs485_write_state() const override;
  uint8_t rs485_read(uint8_t fn, uint16_t *value) override;
  uint8_t rs485_write(uint8_t fn, uint8_t value) override;
};
```

`build_control()` (in `main/dometic_proto.*`) ist die reine Bau-Funktion aus Schritt 4 (Byte-Layout: [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md)). Das Gerät ruft `execute()` **nicht** selbst auf: Der Scheduler führt die Sequenz aus, in der Reihenfolge der Prioritäten (kleinere Zahl zuerst, bei Gleichstand reihum). Eine Sequenz belegt den Bus für ihre Dauer (beim SYNC-Impuls rund 40 ms plus zwei Frames); `master list <id>` zeigt die längste Busdauer und die Verspätung je Gerät.

---

## 8. Host-Test ohne Hardware

Die Logik wird **vor** dem ersten Einsatz am Gerät auf dem PC geprüft (`host_test/run_tests.sh`, siehe [ENTWICKLUNG.md](ENTWICKLUNG.md)). `test_lin_master.cpp` enthält eine Slave-Simulation,
die auf bestimmte PIDs mit vorgegebenen Bytes antwortet; `test_dometic.cpp` simuliert den Kühlschrank selbst (Status lesen, Änderung erst nach SYNC-Impuls übernehmen) und treibt `next()`/`on_done()` mit eigenen Zeitpunkten. Dafür zu prüfen:

* Die Frame-Bau-Funktion liefert für jede Kombination die erwarteten Bytes (Versorgungsbits aus dem Status, SYNC-Bit nur im SYNC-Frame).
* **Kein** Schreiben ohne gültigen Status; nach mehreren Fehlschlägen ist das Gerät offline und lehnt Befehle ab.
* Der SYNC-Impuls sendet erst den Frame mit, dann den ohne SYNC, in dieser Reihenfolge und ohne anderen Verkehr dazwischen.
* Der Schreibframe baut auf einem **frisch** gelesenen Status auf, nicht auf dem der letzten Routinelesung (Änderung am Gerät zwischen zwei Lesungen).
* Wiederholung, wenn das Gerät die Änderung nicht übernimmt, und Abbruch nach der letzten Wiederholung mit Fehlerquittung; Befehle zusammenfassen; kein Schreiben, wenn der Zielwert schon erreicht ist.
* Fehlerpfade: Timeout, falsche Prüfsumme, Echo-Fehler.

Zusätzlich lohnen **Mutationstests**: absichtlich Fehler einbauen (z. B. SYNC-Bit immer gesetzt, Statusbits nicht übernommen) und prüfen, dass ein Test fehlschlägt.

---

## 9. MQTT, Home Assistant und Dauertest

* Topics und Home-Assistant-Entitäten des Geräts in [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md) beschreiben und über `MqttDevice` anbinden (Schritt 6 in §7); `MasterMqtt` übernimmt Abo, Weiterleitung in die Main-Loop und Veröffentlichen. Befehle (z. B. Stufe, Modus) setzen nur einen Wunschwert; geschrieben wird vom Device nach §7.
* Dauerbetrieb prüfen: WLAN/MQTT an und aus, OTA, Neustart, Broker weg. Das Gerät darf **keinen** Fehler (beim Kühlschrank W04) zeigen, und die Lesungen dürfen nicht ausfallen (`master list <id>`: fehlgeschlagene Läufe, Verspätung).
* `status` zeigt den freien Stack des Master-Tasks (`lin_master`); bei knappem Rest den Stack vergrößern.

---

## 10. Checkliste „Echtes Master-Device“

| ✅ | Schritt |
|----|---------|
| ☐ | Protokoll gesammelt und mitgeschnitten, Protokolldatei mit Status je Aussage |
| ☐ | Hardware gebaut, Bus verdrahtet, Option am Gerät aktiviert |
| ☐ | Rolle `master`, `reboot`, `role` zeigt „aktiv: master“ |
| ☐ | `lin status`: Parameter wie in Phase 1 |
| ☐ | `lin hdr` ohne Echo-Fehler (optional mit Oszilloskop: Break, Delimiter, Sync) |
| ☐ | `lin rx` → plausible Status-Frames, Bits folgen den Änderungen am Gerät |
| ☐ | Steuerframes mit SYNC: Gerät übernimmt die Änderung, Status bestätigt |
| ☐ | `cfg save`, Test nach `reboot` |
| ☐ | `MasterDevice` implementiert, Host-Tests und Mutationstests grün, in `main` angemeldet |
| ☐ | Status-Abfrage, SYNC-Schreiblogik, MQTT/HA laufen |
| ☐ | Dauerbetrieb (WLAN/MQTT, OTA, Neustart): **kein** W04 |

---

## 11. Häufige Fallstricke

| Symptom | Wahrscheinliche Ursache | Abhilfe |
|---|---|---|
| `lin rx` → `TIMEOUT` oder `CHECKSUM` | Baudrate, Prüfsumme oder Break falsch | `lin baud …`, `lin cs …`, `lin brk bits …` systematisch durchprobieren |
| `ECHO_ERROR` bei jedem Frame | Transceiver/Rückleitung fehlt oder defekt (nicht der Break) | Die Ausgabe zeigt `Echo empfangen=[…]` (bei `lin hdr`: `lin trace on`); Hardware prüfen |
| Status kommt, Werte passen nicht (z. B. Stufe immer 0) | Parität der PID oder Byte-Reihenfolge | `lin cs enhanced-np` testen, Rohbytes mit der Quelle vergleichen |
| Gerät stellt nach `lin tx` **falsche** Werte ein | Vom Gerät vorgegebene Bits nicht aus dem Status übernommen | Erst `lin rx` lesen, diese Bits in den Steuerframe kopieren |
| Nach Neustart oder OTA ist der Master weg | Rolle oder `cfg` nicht gespeichert | `role set master`, `reboot`; `cfg save` nach Parameteränderung |
| W04 „no CI master“ im Dauerbetrieb | Master-Task blockiert oder abgestürzt, Watchdog; oder das Gerät braucht den zyklischen Heartbeat der Quelle | Stack prüfen (`status`, Task `lin_master`), blockierende Aufrufe prüfen; sonst Heartbeat nachrüsten (§7, Punkt 4) |
| W04 nur während der Handversuche | Ohne Device sendet niemand Steuerframes | erwartbar, verschwindet mit dem Device (§7) |

---

## 12. Referenzen

* [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md): Protokoll des Beispielgeräts (Frames, Bits, Fehlercodes)
* [USB_DEBUGGER.md](USB_DEBUGGER.md): alle `lin …`, `cfg …` und `log …` Befehle, Observer/Sniffer
* [LIN_MASTER.md](LIN_MASTER.md): Master-Architektur, Zeiten, Break-Messung, `ScheduledFrame`
* [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md): Hardware, Pins, Rollenumschaltung (IO27)
* [CONFIG.md](CONFIG.md): Kconfig-Standardwerte (`LIN_MASTER_BAUD`, `LIN_MASTER_BREAK_BITS_X10`, …)
* [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md): Topics, Discovery, Home Assistant
* [ENTWICKLUNG.md](ENTWICKLUNG.md): Build, Flashen, Host-Tests

> **Nächster Meilenstein:** Ist die Checkliste in §10 vollständig ✅, läuft der Adapter als **echtes Master-Device**: autonom, per MQTT steuerbar, OTA-fähig und ohne USB-Debugger.
