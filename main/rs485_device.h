// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// RS485-Schnittstelle eines Geräts (allgemein, nicht gerätespezifisch), Gegenstück zu MqttDevice (master_device_mqtt.h). Gilt für Master-Geräte (Befehl CM)
// und Slave-Geräte (Befehl CS); beide Befehle benutzen dieselbe Schnittstelle und denselben Antwortrahmen.
// Das Gerät meldet sich in seinem Descriptor (MasterDeviceDesc::rs485_id + rs485_of bzw. SlaveDeviceDesc::rs485_id). Die Befehle (rs485_commands.*)
// adressieren es über die feste Nummer rs485_id und rufen nur diese Schnittstelle auf; Nummer, Funktion, Wert und Antwortrahmen bleiben im Befehl.
//
// Adressierung: #:CM[>]<Master*65536 + Funktion*256 + Wert>#  und  #:CS[>]<Slave*65536 + Funktion*256 + Wert>#  (dezimal, siehe docs/RS485.md).
// Adresse 0 ist der Adapter (Bitmaske der aktiven Geräte), Geräte 1..14. Die Adressräume von CM und CS sind getrennt.
// Funktionen: 0x01..0x0F gelten für jedes Gerät (Meta, hier als eigene Methoden), 0x10..0xBF legt das Gerät fest (rs485_read/rs485_write, Wert 8 Bit),
// 0xC0..0xFF sind **breite Funktionen** (rs485_read/rs485_write16, Wert 11 Bit, siehe unten).
// Die Handler laufen im RS485-Task: kurz und nicht blockierend. Lesen liefert den Stand der letzten Abfrage bzw. der zuletzt gesehenen Frames und löst nie Busverkehr aus.
// Threads: wie bei MqttDevice, der gemeinsame Zustand liegt im Gerät hinter seiner Sperre.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lin_bus_adapter {

// Adresse 13 (0x0D) wird nie vergeben: Sie ist das Abschlussbyte "Erfolg" (RS485_OK), und eine Erfolgsantwort mit Daten begänne damit (rs485_commands.h).
constexpr uint8_t kRs485AddrReserved = 13;
constexpr uint8_t kRs485MasterMin = 1;   // Adresse 0 ist der Adapter selbst
constexpr uint8_t kRs485MasterMax = 14;  // 15 passt nur mit eingeschränkter Funktion in 6 Ziffern (999999 = 0x0F423F)
constexpr uint8_t kRs485SlaveMin = kRs485MasterMin;  // Slave-Geräte (Befehl CS): gleicher Bereich, eigener Adressraum
constexpr uint8_t kRs485SlaveMax = kRs485MasterMax;

// Meta-Funktionen (alle Geräte)
constexpr uint8_t kRs485FnOnline = 0x01;       // 0 offline, 1 online
constexpr uint8_t kRs485FnBusFault = 0x02;     // 0/1 (wie <base>/master/<id>/lin/bus_fault bzw. <base>/slave/<id>/lin/bus_fault)
constexpr uint8_t kRs485FnWriteState = 0x03;   // Rs485WriteState
constexpr size_t kRs485MaxData = 32;  // längste Antwort von CA/Ca in Datenbytes (rs485_read_bytes)
constexpr uint8_t kRs485FnDeviceFirst = 0x10;  // ab hier gerätespezifisch (0x04..0x0F sind frei, aber unbekannt: Fehler "Funktion unbekannt")

// Breite Funktionen: Die Zahl des Befehls trägt Adresse (4 Bit), Funktion und Wert in 16 Bit (Adresse * 65536 + 16 Bit, höchstens 999999). Das Funktions-Byte
// 0xC0..0xFF hat das Muster 11fffvvv: fff = Nummer der breiten Funktion (0..7), vvv = obere 3 Bit des Werts; zusammen mit dem Wert-Byte ein 11-Bit-Wert (0..2047).
// Die Funktionskennung (rs485_wide_fn) ist das Funktions-Byte mit Wert 0 (0xC0, 0xC8, ... 0xF8); mit ihr rufen die Befehle rs485_read/rs485_write16 des Geräts auf
// und sie steht beim Lesen im Echo. Beim Lesen muss der Wert 0 sein (sonst Fehler 0x01).
constexpr uint8_t kRs485FnWideFirst = 0xC0;
constexpr uint16_t kRs485WideMax = 2047;
constexpr bool rs485_fn_is_wide(uint8_t fn) { return fn >= kRs485FnWideFirst; }
constexpr uint8_t rs485_wide_fn(uint8_t index) { return static_cast<uint8_t>(kRs485FnWideFirst | ((index & 7u) << 3)); }  // index 0..7 -> 0xC0, 0xC8, ... 0xF8
constexpr uint8_t rs485_wide_id(uint8_t fn_byte) { return static_cast<uint8_t>(fn_byte & 0xF8u); }                       // Funktionskennung aus dem Funktions-Byte
constexpr uint16_t rs485_wide_value(uint8_t fn_byte, uint8_t value_byte) { return static_cast<uint16_t>(((fn_byte & 7u) << 8) | value_byte); }

// Schreibstatus (Meta-Funktion 0x03): Ergebnis des letzten über RS485 erteilten Schreibauftrags
enum Rs485WriteState : uint8_t {
  RS485_WS_IDLE = 0,    // noch kein Auftrag seit dem Start
  RS485_WS_RUNNING = 1,  // angenommen, noch nicht abgeschlossen (wird beim Annehmen sofort gesetzt)
  RS485_WS_OK = 2,       // zuletzt abgeschlossen und angewendet
  RS485_WS_FAILED = 3,   // zuletzt abgeschlossen, aber nicht angewendet (Gerät antwortet nicht, Wert wurde nicht übernommen)
};

// Ergebnis von rs485_read/rs485_write. Die Zahlen sind die Fehlergründe des Protokolls (Rs485Reason in rs485_commands.h, per static_assert gesichert).
namespace rs485_dev {
constexpr uint8_t OK = 0;
constexpr uint8_t BAD_PARAM = 0x01;         // Funktion nicht schreibbar oder Wert außerhalb des Bereichs
constexpr uint8_t UNKNOWN_FUNCTION = 0x0E;  // Funktion gibt es bei diesem Gerät nicht
constexpr uint8_t OFFLINE = 0x0F;           // Gerät antwortet nicht (oder noch nie ein Status gelesen)
}  // namespace rs485_dev

class Rs485Device {
 public:
  virtual ~Rs485Device() = default;
  // Meta (jederzeit abfragbar, auch offline)
  virtual bool rs485_online() const = 0;
  virtual bool rs485_bus_fault() const = 0;
  virtual uint8_t rs485_write_state() const = 0;  // Rs485WriteState
  // Gerätefunktionen (fn >= kRs485FnDeviceFirst). Ergebnis siehe rs485_dev. Lesen: *value (16 Bit) nur bei OK gesetzt.
  virtual uint8_t rs485_read(uint8_t fn, uint16_t *value) = 0;
  // Schreiben nimmt den Wunsch nur an (Ergebnis später über rs485_write_state); wie ein MQTT-Befehl, auch die Zusammenfassung mehrerer Wünsche.
  virtual uint8_t rs485_write(uint8_t fn, uint8_t value) = 0;
  // Lesen mit beliebig langer Antwort (nur die Befehle CA und Ca der BT-Devices, docs/RS485.md): liefert die Daten der Funktion als Bytes (höchstens
  // kRs485MaxData). Meta-Funktionen und alle Geräte mit 16-Bit-Werten brauchen nichts zu tun: die Vorgabe packt rs485_read in zwei Bytes (hi, lo).
  virtual uint8_t rs485_read_bytes(uint8_t fn, std::vector<uint8_t> *out) {
    uint16_t v = 0;
    const uint8_t res = rs485_read(fn, &v);
    if (res == rs485_dev::OK)
      *out = {static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
    return res;
  }
  // Breite Funktionen (fn = Funktionskennung 0xC0, 0xC8, ... 0xF8; Wert 0..2047). Lesen läuft über rs485_read mit derselben Kennung. Ein Gerät ohne breite
  // Funktionen muss nichts tun: die Vorgabe antwortet "Funktion unbekannt".
  virtual uint8_t rs485_write16(uint8_t fn, uint16_t value) {
    (void) fn;
    (void) value;
    return rs485_dev::UNKNOWN_FUNCTION;
  }
};

}  // namespace lin_bus_adapter
