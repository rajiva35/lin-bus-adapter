# Howto: Vom USB-Debugger zum echten Master-Device (Dometic CI-Bus)

[🇩🇪 Deutsch](MASTER_HOWTO.md) | [🇬🇧 English](MASTER_HOWTO.en.md)

> **Ziel:** Das CI-Bus-Protokoll des Dometic-Kühlschranks (RC/RCL/RCS/RCD 10) mit dem USB-Debugger **verifizieren**, dann die Firmware so anpassen, dass der Adapter als **autonomes Master-Device** (Heartbeat, Status-Abfrage, Schreiben nach SYNC-Regel) läuft.

> **Warnung:** Das Protokoll stammt aus Community-Quellen (Stand 11.11.2026, Projekt `Morett85/esphome-dometic-cibus`, getestet an RCL 10.4EP). **Nicht von Dometic veröffentlicht.** Am Gerät prüfen (CI-Option im Menü aktivieren, Pinbelegung laut Montageanleitung). **Nachbau auf eigene Gefahr.**

---

## 0. Voraussetzungen

| Was | Woher |
|-----|-------|
| Adapter-Hardware (ESP32 + TJA1021) | [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md) |
| Firmware geflasht, USB-Konsole erreichbar (115200 Baud) | [ENTWICKLUNG.md](ENTWICKLUNG.md) → „Flashen beim Entwickeln“ |
| Kühlschrank am CI-Bus angeschlossen, 12 V versorgt, **CI-Option im Menü aktiviert** | Pekaway-Doku, Dometic-Anleitung |
| Oszilloskop / Logikanalysator (optional, für Break-Messung) | [LIN_MASTER.md](LIN_MASTER.md) § Break messen |

---

## 1. Rolle auf Master umstellen (einmalig)

```bash
role set master
reboot
```

> Prüfen: `role` → `aktiv=master`  
> NVS-Schlüssel: `lba_role` (persistiert über Updates/OTA)

---

## 2. Master-Standardwerte prüfen / setzen (RAM, noch nicht speichern)

| Einstellung | Befehl | Sollwert (Community) | Hinweis |
|-------------|--------|----------------------|---------|
| Baudrate | `lin baud 19200 1` | 19200, 8N1 | `master.baud` / `master.stop` |
| Prüfsumme | `lin cs enhanced` | Enhanced (PID **mit** Parität) | `master.checksum` |
| Break-Länge | `lin brk bits 13.5` | 13,5 Bit (Startwert) | `master.brk_bits`; Quelle nutzt ~18 Bit → ggf. `lin brk bits 18` |
| Delimiter | `lin brk delim 0` | 0 µs extra | `master.delim` |
| Echo-Prüfung | `lin echo on` | an | `master.echo` |
| Timeout-Faktor | *(Default 1,4)* | 1,4 | `master.resp` (nur via `cfg`) |

Kontrolle:
```bash
lin status
```
zeigt alle berechneten Zeiten (Break, Delimiter, Header, Frame-Max, Antwort-Timeout).

---

## 3. Physikalischen Bus prüfen (nur Header, **keine** Datenframes)

> Optional, nur wenn Oszilloskop vorhanden: Break und Timing am TX-Pin messen.

```bash
lin hdr 0x3D 0 50      # Header (Break+Sync+PID 0x7D) alle 50 ms senden
lin stop               # beenden
lin status             # Break-, Echo-, Timing-Werte prüfen (werden übernommen)
```

Wenn der Break zu kurz oder instabil ist: `lin brk bits 18` (→ ~937 µs) testen, dann **dauerhaft** in `menuconfig` (`LIN_MASTER_BREAK_BITS_X10 = 180`) oder per `cfg set master.brk_bits 18` + `cfg save`.

**Erwartete Messwerte (Oszilloskop, optional):**
- Break-Low ≥ 13,5 Bitzeiten (bei 19200 Bd → ≥ 703 µs; Quelle ~937 µs)
- Delimiter > 104 µs
- Sync-Bitbreite 104 µs
- Header gesamt ≤ 5,25 ms

> **Hinweis zur Break-Länge:** Der Standardwert von 13,5 Bit ist ein Näherungswert / Startwert. Kleine Abweichungen zwischen der theoretischen und der gemessenen Break-Länge sind normal (die Quelle geht von ~18 Bit aus, der Code von 13,5 Bit). Solange die gemessenen Werte im akzeptablen Bereich liegen (≥ 13,5 Bit Low, Delimiter > 104 µs), ist kein Anpassung nötig.

---

## 4. Bus und Slave mit `lin rx` ansprechen (Master-Request)

> **Wichtig:** `lin rx 0x0C 8` ist **kein** passives "Mitabhören", sondern initiiert eine **Master-Subscribe-Anforderung** (SUBSCRIBE). Der Master fragt den Slave explizit nach seinen Status-Daten an – genau das, was in einem LIN-Bus mit einem Master und Slave(s) normalerweise jederzeit passiert.
Wir prüfen, ob der Slave überhaupt vorhanden und antwortungsfähig ist, und wir Validieren das Protokoll (Prüfsumme, Byte-Inhalte, Timing), bevor wir erste Schreibversuche starten.

> **Ablauf:**
> 1. `lin status` – Master-Konfiguration prüfen (Baudrate, Break, Checksum etc.)
> 2. `lin trace on` – **alle** darauf folgenden Transaktionen loggen (wichtig: **vor** dem ersten `lin rx`!)
> 3. `lin rx 0x0C 8` – Slave um Status anfordern (Subscribe PID 0x4C, 8 Bytes)

> **Erwartete Ausgabe** (Beispiel, an, DC12, Performance, Stufe 5, Kompressor aus):
> ```
> LIN SUB id=0x0C pid=0x4C enhanced len=8 [22 05 00 01 00 00 80 80] -> OK 3.2 ms
> ```

> **Fehlerfälle (gründe für Abbruch vor Schritt 5):**
> - `TIMEOUT` oder `CHECKSUM` → Baudrate/Prüfsumme/Break falsch (schritt 3 anpassen)
> - `ECHO_ERROR` → Kollisionshardwareproblem
> - Kein Frame nach einiger Sekunden → Slave nicht vorhanden oder CI-Option nicht aktiviert

> Wenn der Frame kommt und die Bytes plausibel sind (siehe Plausibilitätstabelle unten), kann es mit Schritt 5 (erster Steuerframe) weitergehen.

**Plausibilitätsprüfung:**
| Byte | Erwartung (Beispiel) | Deutung |
|------|---------------------|---------|
| D0   | `0x22` = `0010 0010` | Bits 0-1=2 (DC12), Bits 3-4=0 (Performance), Bit 6=0 (Kompressor aus), Bit 5=1 |
| D1   | `0x05` | Stufe 5 |
| D2   | `0x00` | Verflüssigerlüfter aus |
| D6   | `0x00` | Kein Fehler |
| D7   | `0x80` | Bit 7=1 (ein), Bits 0-1=0 (Seite) |

Wenn Prüfsumme **nicht** OK:
- `lin cs enhanced-np` probieren (PID **ohne** Parität)
- Andere Baudrate testen: `lin baud 9600 2` (Truma-Standard), `lin baud 19200 2`
- Abweichung in [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md) dokumentieren

---

## 5. Ersten Steuerframe **mit SYNC** senden (TXRX-Methode empfohlen)

> Regel aus Quelle: **SYNC-Impuls** = Frame mit SYNC-Bit (D7 Bit 3=1) senden, ca. 40 ms warten, **denselben Frame ohne SYNC** senden, dann 0x0C lesen und bestätigen. Bei Abweichung wiederholen.

> **Wichtig:** Ein einzelner `lin tx` → warten → `lin tx` → `lin rx` kann am USB-Debugger wegen der Tippverzögerung und des `wait`-Parameters nicht sauber nachvollzogen werden. Die `txrx`-Kommandos bauen die `wait`-Zeit in den Bus-Auftrag ein.

**Empfohlene Vorgehensweise (`txrx` baut Wartezeit ein):**

```bash
# Step 1: Frame WITH SYNC → ~40 ms Wartezeit → read status
lin txrx 0x0B 22 04 80 00 00 00 00 88 rx 0x0C 8 wait 40

# Step 2: Frame WITHOUT SYNC → read status
lin txrx 0x0B 22 04 80 00 00 00 00 80 rx 0x0C 8 wait 0
```

Wenn der Status nach dem zweiten Frame **Stufe 4** zeigt → **Protokoll verifiziert**.

> **Hinweis:** Ein einzelner `lin txrx` sendet nur **ein** Frame. Den kompletten SYNC-Impuls (mit SYNC → 40 ms warten → ohne SYNC) erfordert daher **zwei `lin txrx`** hintereinander. Die `wait 40` im ersten Kommando überbrückt die Tippverzögerung automatisch.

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

> Ab jetzt gilt nach jedem `reboot` / OTA diese Konfiguration.

---

## 7. Nächste Schritte: Echtes Master-Device in Firmware umsetzen

Der USB-Debugger war nur **Verifikation**. Für den Produktivbetrieb braucht der Adapter einen **autonomen Master-Task** (`MasterDevice::poll()`), der:

1. **Heartbeat** sendet: Frame 0x0B **zyklisch (~1 s)** mit den **aus Status gelesenen Werten** (damit manuelle Änderungen am Gerät nicht überschrieben werden).
2. **Status abfragt**: Frame 0x0C **zyklisch** lesen, Werte parsen, bei Änderung MQTT.publish.
3. **Schreib-Logik** (MQTT → Bus): Nur nach **erfolgreichem Lesen** von 0x0C (Versorgungsbits D0 Bits 0-1 übernehmen), dann **SYNC-Puls** wie in Schritt 5, Bestätigung durch erneutes Lesen von 0x0C.
4. **Fehlerbehandlung**: W04 „no CI master“ → Kühlschrank meldet Fehler, wenn Master ausfällt → Heartbeat muss **zuverlässig** laufen.

**Code-Stellen (Stand Projekt):**
- `components/lin_master/include/lin_master.h` → `MasterDevice` (virtuell: `type()`, `name()`, `poll()`)
- `components/lin_master/src/lin_master.cpp` → `LinMaster::execute()`, `ScheduledFrame`
- `main/` → Master-Task starten, `MasterDevice`-Instanzen **vor** `start_task()` registrieren
- `components/mqtt/…` → MQTT-Commands (`climate/mode/set`, `climate/target_temperature/set` → in 0x0B übersetzen)

**Minimales Gerüst (Pseudocode):**
```cpp
class DometicFridge : public MasterDevice {
  LinMaster* master;
  uint8_t last_status[8] = {};
  bool status_valid = false;

  void poll() override {
    // 1. Status lesen (Subcribe 0x0C)
    auto r = master->execute(0x0C, LinMaster::SUBSCRIBE, 8, LIN_CS_ENHANCED);
    if (r.result == OK) {
      memcpy(last_status, r.data, 8);
      status_valid = true;
      // MQTT publish, falls geändert
    }

    // 2. Heartbeat senden (Publish 0x0B mit letzten Werten)
    if (status_valid) {
      uint8_t hb[8] = build_control_frame(last_status, /*sync=*/false);
      master->execute(0x0B, LinMaster::PUBLISH, 8, LIN_CS_ENHANCED, hb);
    }

    // 3. Ausstehende MQTT-Schreibaufträge → SYNC-Puls + Bestätigung
    if (pending_write && status_valid) {
      uint8_t frame_sync[8]  = build_control_frame(last_status, /*sync=*/true,  new_values);
      uint8_t frame_nosync[8] = build_control_frame(last_status, /*sync=*/false, new_values);
      master->execute(0x0B, LinMaster::PUBLISH, 8, LIN_CS_ENHANCED, frame_sync);
      vTaskDelay(pdMS_TO_TICKS(40));
      master->execute(0x0B, LinMaster::PUBLISH, 8, LIN_CS_ENHANCED, frame_nosync);
      // Bestätigung: 0x0C lesen & prüfen
      pending_write = false;
    }
  }
};
```

---

## 8. Checkliste für „Echtes Master-Device“

| ✅ | Schritt |
|----|---------|
| ☐ | Hardware gebaut, CI-Bus verdrahtet, Kühlschrank CI-Option an |
| ☐ | Rolle `master`, `reboot` |
| ☐ | `lin status` → 19200 8N1, enhanced, Break 13.5 Bit |
| ☐ | `lin hdr 0x3D 0 50` (optional: + Oszilloskop → Break/Delimiter/Sync OK) |
| ☐ | `lin trace on` + `lin rx 0x0C 8` → plausible Status-Frames |
| ☐ | `lin txrx 0x0B … 88 rx 0x0C 8 wait 40` + `lin txrx 0x0B … 80 rx 0x0C 8 wait 0` → Stufe geändert, Status bestätigt |
| ☐ | `cfg save` |
| ☐ | `DometicFridge` als `MasterDevice` implementiert, in `main` registriert |
| ☐ | Heartbeat (~1 s), Status-Abfrage, SYNC-Schreiblogik, MQTT-Bridge laufen |
| ☐ | Dauerbetrieb testen (WLAN/MQTT an/aus, OTA, Reboot) → Kühlschrank zeigt **kein W04** |

---

## 9. Referenzen (alle intern)

- [CIBUS_DOMETIC.md](CIBUS_DOMETIC.md) – Protokoll-Details, Frames, Fehlercodes
- [USB_DEBUGGER.md](USB_DEBUGGER.md) – Alle `lin …` / `cfg …` / `log …` Befehle
- [LIN_MASTER.md](LIN_MASTER.md) – Master-Architektur, Zeiten, Break-Messung, ScheduledFrame
- [LIN_BUS_ADAPTER.md](LIN_BUS_ADAPTER.md) – Hardware, Pins, Rollenumschaltung (IO27)
- [CONFIG.md](CONFIG.md) – Kconfig-Defaults (`LIN_MASTER_BAUD`, `LIN_MASTER_BREAK_BITS_X10`, …)
- [MQTT_SCHNITTSTELLE.md](MQTT_SCHNITTSTELLE.md) – Topics, Discovery, HA-Integration
- [ENTWICKLUNG.md](ENTWICKLUNG.md) – Build, Flash, Host-Tests

---

## 10. Häufige Fallstricke

| Symptom | Wahrscheinliche Ursache | Abhilfe |
|---------|------------------------|---------|
| `lin rx 0x0C` → `TIMEOUT` / `CHECKSUM` | Falsche Baudrate / Prüfsumme / Break | `lin baud …`, `lin cs …`, `lin brk bits …` systematisch durchprobieren |
| Status kommt, aber Werte **stimmen nicht** (z. B. Stufe immer 0) | Falsche PID-Parität / Byte-Reihenfolge | `lin cs enhanced-np` testen; Raw-Bytes mit Quelle abgleichen |
| `lin tx 0x0B` → Kühlschrank stellt **falsche** Stufe ein | Versorgungsbits (D0 Bits 0-1) nicht aus Status übernommen | Immer erst `lin rx 0x0C` lesen, D0 Bits 0-1 in D0 des Steuerframes kopieren |
| Nach Reboot/OTA ist Master weg | `role` nicht gespeichert / `cfg` nicht gesaved | `role set master` → `reboot` prüfen; `cfg save` nach Parameteränderung |
| W04 „no CI master“ auf Display | Heartbeat fehlt / Master-Task abgestürzt / Watchdog | Stack prüfen (`status` → `lin_master` Task), Heartbeat-Logik hardening |

---

> **Nächster Meilenstein:** Wenn die Checkliste in §8 vollständig ✅ ist, läuft der Adapter als **echtes Master-Device** – autonom, MQTT-steuerbar, OTA-updatbar, ohne USB-Debugger.