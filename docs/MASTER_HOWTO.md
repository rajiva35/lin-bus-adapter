# Howto: Vom Protokoll zum eigenen Master-Device (Beispiel: Dometic-Kühlschrank am CI-Bus)

[🇩🇪 Deutsch](MASTER_HOWTO.md) | [🇬🇧 English](MASTER_HOWTO.en.md)

> **Ziel:** Dieses Dokument zeigt den Weg, wie man für ein Gerät an einem LIN-/CI-Bus ein **Master-Device** für diesen Adapter baut: vom Herausfinden des Protokolls
> (Reverse Engineering) über das Verifizieren mit dem USB-Debugger bis zur C++-Klasse, die autonom läuft. Als Beispiel dient der **Dometic-Kühlschrank**
> (RC/RCL/RCS/RCD 10). Das Howto zeigt nur die **Schritte**; Frames, Bits und Fehlercodes des Kühlschranks stehen in [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md).

> **Warnung:** Das Dometic-Protokoll stammt aus Community-Quellen (Stand 11.11.2026, Projekt `Morett85/esphome-dometic-cibus`, getestet an einem RCL 10.4EP) und ist **nicht von
> Dometic veröffentlicht**. Am Gerät prüfen (CI-Option im Menü aktivieren, Pinbelegung laut Montageanleitung). Ein falscher Steuerframe kann Betriebsart und Stufe verstellen.
> **Nachbau auf eigene Gefahr.**

> **Pflege:** Dieses Dokument wird beim Ausbau am echten Gerät mitgeführt. Jeder Schritt bekommt seinen Stand, sobald er am Gerät bestätigt ist. Deutsch und Englisch werden **gemeinsam** geändert.

**Stand der Verifikation (Stand 23.11.2026):**

| Schritt | Stand |
|---|---|
| Adapter als Master: Header senden, Echo prüfen (§3) | am Gerät bestätigt (Echo-Fehler durch den RX-Timeout des UART-Treibers behoben, siehe [LIN_MASTER.md](LIN_MASTER.md)) |
| Kühlschrank lesen, Status `0x0C` (§4) | **am Gerät bestätigt (23.11.2026):** `lin rx 0x0c 8` mit 19200 8N1, `enhanced` (PID `0x4C` mit Parität), Prüfsumme stimmt in allen Mitschnitten, Kühlstufe (D1) und Ein/Aus (D7 Bit 7) bestätigt, Tür-Flag und Abweichungen zur Quelle in [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md) |
| Kühlschrank steuern, Frame `0x0B` mit SYNC (§5) | offen |
| C++-Device `DometicFridge` (§7) und Host-Tests (§8) | offen |
| MQTT und Home Assistant für das Gerät (§9) | offen |
| Dauerbetrieb ohne W04 (§10) | offen |

---

## Überblick

| Phase | Ziel | Werkzeug |
|---|---|---|
| 1. Protokoll sammeln | Baudrate, IDs, Prüfsumme, Bedeutung der Bytes | Community-Quellen, Anleitung, **Observer/Sniffer** des Adapters |
| 2. Adapter vorbereiten | Rolle Master, Parameter | `role`, `lin …`, `cfg …` |
| 3. Bus prüfen | Break, Sync, Echo, Timing | `lin hdr`, Oszilloskop |
| 4. Lesen | Slave antwortet, Prüfsumme und Bytes plausibel | `lin rx`, `lin trace` |
| 5. Schreiben | Steuerframe wirkt, Gerät bestätigt | `lin tx`, `lin txrx` |
| 6. Werte speichern | Konfiguration überlebt Neustart und OTA | `cfg save` |
| 7. C++-Device | Heartbeat, Status, Schreiblogik autonom | `MasterDevice` |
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
cfg set slave.observer on
cfg set slave.baud 19200        # vermutete Baudrate, bei Bedarf variieren
cfg set slave.stop 1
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
  `lin trace on` zeigt dann die tatsächlich zurückgelesenen Bytes (`Echo empfangen=[00 55]`, bei keinem Byte `Echo empfangen=nichts` mit dem Pegel am RX-Pin). Nur für Experimente ohne Transceiver `lin echo off`.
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
lin trace on               # alle folgenden Transaktionen loggen (VOR dem ersten lin rx)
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
> Während der Handversuche sendet niemand den Heartbeat. Der Kühlschrank kann deshalb **W04 „no CI master“** zeigen. Das ist hier erwartbar und verschwindet mit dem Device aus §7.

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

Der USB-Debugger war die **Verifikation**. Im Betrieb übernimmt ein `MasterDevice` den Bus. Seine Aufgaben beim Kühlschrank:

1. **Status lesen:** Frame `0x0C` zyklisch (Status parsen, bei Änderung veröffentlichen).
2. **Heartbeat senden:** Frame `0x0B` etwa **jede Sekunde**, mit den Werten **aus dem zuletzt gelesenen Status**, damit Änderungen am Gerät selbst nicht überschrieben werden.
3. **Schreiben:** Nur wenn ein gültiger Status vorliegt. Dann SYNC-Impuls (Frame mit SYNC, 40 ms, Frame ohne SYNC), danach `0x0C` lesen und prüfen; bei Abweichung wiederholen.
4. **Fehler behandeln:** Timeout oder Prüfsummenfehler zählen und nicht zum Schreiben führen. Fällt der Heartbeat aus, zeigt der Kühlschrank W04.

**Bausteine im Projekt:**

| Datei | Zweck |
|---|---|
| `components/lin_master/lin_master.h` | `MasterDevice` (`type()`, `name()`, `next(now_ms, Slot*)`, `on_done(...)`), `Slot`, `Request`, `Result`, `LinMaster::execute()`, `execute_pair()`, `execute_sequence()`, `add_device()`, `enum class MASTER_DEVICE` |
| `components/lin_master/lin_profile.h` | `LinProfile` (feste LIN-Leitung des Geräts), Frame-ID-Masken `ids()` / `id_range()` |
| `components/lin_master/lin_scheduler.cpp` | Scheduler: fragt alle aktiven Geräte mit `next()`, führt eine Sequenz aus, zählt je Gerät |
| `components/lin_master/lin_scheduled.*` | `ScheduledFrame`: kleinste Vorlage für ein Gerät (zyklischer Frame, Raster ca. 1 ms, kein Aufholen bei Verspätung) |
| `main/master_registry.*`, `main/master_devices.*` | Registry (Descriptor, Verträglichkeit, Schalter `<id>.enable`, Discovery) und Tabelle der Geräte, siehe [MASTER_DEVICES.md](MASTER_DEVICES.md) |
| `main/dometic_fridge.*` | Gerüst `dom_rc10` als Vorlage: Profil, Frame-IDs, Descriptor |
| `main/master_mqtt.*` | MQTT im Master-Betrieb (heute: `status`, `info/…` und Discovery des Adapters und der aktiven Geräte) |
| `host_test/test_lin_master.cpp`, `host_test/test_master.cpp` | Slave-Simulation und Scheduler (§8), Registry |

**Schritte:**

1. Klasse von `MasterDevice` ableiten (`type()` = `DEVICE`, `name()` = Kennung), Dateien unter `main/` anlegen und in `main/CMakeLists.txt` eintragen (Vorlage: `main/dometic_fridge.*`).
2. **Kennung** (1..8 Zeichen aus `a-z 0-9 _`, weil `<id>.enable` höchstens 15 Zeichen haben darf) und **alle festen Werte als `constexpr`**: `LinProfile` (Baudrate, Stoppbits, Prüfsumme, Break, Delimiter), Frame-ID-Maske, Version, Heartbeat-Zeit und Ähnliches. `static_assert(master_id_valid(kId))`. Es gibt keinen Konfigurationsschlüssel außer dem Schalter.
3. `MasterDeviceDesc` mit Fabrikfunktion (und, wenn das Gerät Entitäten hat, der Discovery-Funktion) anlegen und in `main/master_devices.cpp` in die Tabelle eintragen. Mehr braucht es nicht: Schalter `<id>.enable`, `master list`, Schreibwächter, Start, Leitung und Discovery-Aufräumen entstehen aus dem Eintrag. **Nicht** in `main.cpp` anmelden.
4. Die **Frame-Bau-Funktion rein** halten (nur Bytes rein, Bytes raus, keine UART-Aufrufe): Sie ist dann auf dem Host testbar.
5. Texte (Konsole, Log) wie überall über die Tabellen `lba_text_*.h` (siehe [LANGUAGE.md](LANGUAGE.md)).

**Minimales Gerüst** (gekürzt; `next()` und `on_done()` laufen im Master-Task, dürfen nur kurze Aktionen ausführen und nie blockierend warten, deshalb Zeitplan über `now_ms` statt `vTaskDelay`):

```cpp
class DometicFridge : public lin::MasterDevice {
 public:
  static constexpr const char *kId = "dom_rc10";
  static constexpr uint32_t kHeartbeatMs = 1000;  // fest im Quelltext, nicht per cfg einstellbar

  lin::MASTER_DEVICE type() const override { return lin::MASTER_DEVICE::DEVICE; }
  const char *name() const override { return kId; }

  // Was will das Gerät als Nächstes auf dem Bus? Idempotent, kurz, nie blockieren (der Scheduler fragt etwa jede Millisekunde).
  bool next(uint32_t now_ms, lin::Slot *out) override {
    if (due(now_ms, next_status_ms_)) {  // 1. Status lesen (Subscribe 0x0C, 8 Bytes); Prüfsumme: Profil des Geräts (enhanced)
      next_ = Next::STATUS;
      *out = lin::Slot::single(status_request(), kPrioStatus, next_status_ms_);
      return true;
    }
    if (!valid_) return false;  // ohne gültigen Status wird nichts geschrieben
    if (pending_) {  // 2. Schreibauftrag (von MQTT oder Konsole gesetzt): SYNC-Impuls in EINER Sequenz
      next_ = Next::WRITE;
      out->count = 3;
      out->steps[0] = {control_request(status_, wanted_, /*sync=*/true), 0};
      out->steps[1] = {control_request(status_, wanted_, /*sync=*/false), 40};  // 40 ms nach dem ersten
      out->steps[2] = {status_request(), 0};                                    // danach Status lesen (Subscribe 0x0C)
      out->priority = kPrioWrite;
      out->due_ms = now_ms;
      return true;
    }
    if (due(now_ms, next_heartbeat_ms_)) {  // 3. Heartbeat: derselbe Frame ohne SYNC mit den Werten aus dem Status
      next_ = Next::HEARTBEAT;
      *out = lin::Slot::single(control_request(status_, wanted_, /*sync=*/false), kPrioHeartbeat, next_heartbeat_ms_);
      return true;
    }
    return false;
  }

  // Nach der Ausführung: Ergebnisse auswerten, Zeitplan fortschreiben. Der Scheduler hat die Sequenz ausgeführt.
  void on_done(const lin::Slot &, const lin::Result *r, size_t n, uint32_t now_ms) override {
    switch (next_) {
      case Next::STATUS:
        next_status_ms_ = now_ms + kStatusPeriodMs;
        if (r[0].status == lin::Status::OK) {
          memcpy(status_, r[0].data, 8);
          valid_ = true;
          failures_ = 0;
          // bei Änderung an MQTT melden
        } else if (++failures_ >= kMaxFailures) {
          valid_ = false;
        }
        break;
      case Next::WRITE:
        pending_ = false;
        next_status_ms_ = now_ms + kStatusPeriodMs;
        // r[2] = gelesener Status: Stufe wie gewünscht? Sonst pending_ = true (wiederholen)
        break;
      case Next::HEARTBEAT:
        next_heartbeat_ms_ = now_ms + kHeartbeatMs;
        break;
    }
  }
};
```

`control_request()` ist die reine Bau-Funktion aus Schritt 4 (Byte-Layout: [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md)). Das Gerät ruft `execute()` **nicht** selbst auf: Der Scheduler führt die Sequenz aus, in der Reihenfolge der Prioritäten (kleinere Zahl zuerst, bei Gleichstand reihum). Eine Sequenz belegt den Bus für ihre Dauer (beim SYNC-Impuls rund 40 ms plus zwei Frames); `master list <id>` zeigt die längste Busdauer und die Verspätung je Gerät.

---

## 8. Host-Test ohne Hardware

Die Logik wird **vor** dem ersten Einsatz am Gerät auf dem PC geprüft (`host_test/run_tests.sh`, siehe [ENTWICKLUNG.md](ENTWICKLUNG.md)). `test_lin_master.cpp` enthält eine Slave-Simulation,
die auf bestimmte PIDs mit vorgegebenen Bytes antwortet. Dafür zu prüfen:

* Die Frame-Bau-Funktion liefert für jede Kombination die erwarteten Bytes (Versorgungsbits aus dem Status, SYNC-Bit nur im SYNC-Frame).
* **Kein** Schreiben ohne gültigen Status; nach mehreren Fehlschlägen wird der Status ungültig.
* Der SYNC-Impuls sendet erst den Frame mit, dann den ohne SYNC, in dieser Reihenfolge und ohne anderen Verkehr dazwischen.
* Der Heartbeat läuft im Takt weiter und verwendet die Werte aus dem Status, nicht den Wunschwert.
* Fehlerpfade: Timeout, falsche Prüfsumme, Echo-Fehler.

Zusätzlich lohnen **Mutationstests**: absichtlich Fehler einbauen (z. B. SYNC-Bit immer gesetzt, Statusbits nicht übernommen) und prüfen, dass ein Test fehlschlägt.

---

## 9. MQTT, Home Assistant und Dauertest

* Topics und Home-Assistant-Entitäten des Geräts in [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md) beschreiben und in `main/master_mqtt.*` anbinden. Befehle (z. B. Stufe, Modus) setzen nur einen Wunschwert; geschrieben wird vom Device nach §7.
* Dauerbetrieb prüfen: WLAN/MQTT an und aus, OTA, Neustart, Broker weg. Das Gerät darf **keinen** Fehler (beim Kühlschrank W04) zeigen, und der Heartbeat darf nicht ausfallen.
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
| ☐ | `lin trace on` + `lin rx` → plausible Status-Frames, Bits folgen den Änderungen am Gerät |
| ☐ | Steuerframes mit SYNC: Gerät übernimmt die Änderung, Status bestätigt |
| ☐ | `cfg save`, Test nach `reboot` |
| ☐ | `MasterDevice` implementiert, Host-Tests und Mutationstests grün, in `main` angemeldet |
| ☐ | Heartbeat, Status-Abfrage, SYNC-Schreiblogik, MQTT/HA laufen |
| ☐ | Dauerbetrieb (WLAN/MQTT, OTA, Neustart): **kein** W04 |

---

## 11. Häufige Fallstricke

| Symptom | Wahrscheinliche Ursache | Abhilfe |
|---|---|---|
| `lin rx` → `TIMEOUT` oder `CHECKSUM` | Baudrate, Prüfsumme oder Break falsch | `lin baud …`, `lin cs …`, `lin brk bits …` systematisch durchprobieren |
| `ECHO_ERROR` bei jedem Frame | Transceiver/Rückleitung fehlt oder defekt (nicht der Break) | `lin trace on` zeigt `Echo empfangen=[…]`; Hardware prüfen |
| Status kommt, Werte passen nicht (z. B. Stufe immer 0) | Parität der PID oder Byte-Reihenfolge | `lin cs enhanced-np` testen, Rohbytes mit der Quelle vergleichen |
| Gerät stellt nach `lin tx` **falsche** Werte ein | Vom Gerät vorgegebene Bits nicht aus dem Status übernommen | Erst `lin rx` lesen, diese Bits in den Steuerframe kopieren |
| Nach Neustart oder OTA ist der Master weg | Rolle oder `cfg` nicht gespeichert | `role set master`, `reboot`; `cfg save` nach Parameteränderung |
| W04 „no CI master“ im Dauerbetrieb | Heartbeat fehlt, Master-Task blockiert oder abgestürzt, Watchdog | Stack prüfen (`status`, Task `lin_master`), Heartbeat-Takt und blockierende Aufrufe prüfen |
| W04 nur während der Handversuche | Kein Heartbeat ohne Device | erwartbar, verschwindet mit dem Device (§7) |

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
