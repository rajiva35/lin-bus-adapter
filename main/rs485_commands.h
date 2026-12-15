// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// RS485-Befehle (Zuordnung Befehl -> Funktion). Reine Logik, host-testbar: die Aktionen kommen über Rs485Env.
//
// Antwortformat (roh, ohne Rahmen):   [Daten...] 0x0D   Erfolg (mit Daten, oder 0x0D allein = einfach ok)
//                                      [Grund]    0x1B   Fehler (mit Grund, oder 0x1B allein = Fehler ohne Details)
// So wertet der Master eine Antwort aus (festgelegt, vom Test abgesichert): (1) das erste Byte ist 0x0D oder 0x1B -> Antwort ohne Daten;
// oder (2) die Länge der Antwort ist je Befehl fest und das letzte Byte ist 0x0D (Erfolg) oder 0x1B (Fehler). Trifft keins von beiden zu,
// gilt die Antwort als fehlerhaft. Deshalb: ein Daten- oder Grundbyte an erster Stelle ist nie 0x0D/0x1B (Status 0..4, WLAN-Status 0..2, Ct-Richtung 0..1,
// Gründe 1..12), das Prozentbyte darf jeden Wert haben (13 = 0x0D und 27 = 0x1B bleiben unverändert), und bei CO hat der Fehler dieselbe
// Länge wie der Erfolg: <Status> <Prozent> 0x0D gegen <Grund> 0x00 0x1B (Füllbyte). Sonst sähe "01 1B" (Prozent 27) nach 2 Byte wie ein
// Fehler aus. CW: Status <Wert> 0x0D und Fehler <Grund> 0x1B haben beide 2 Byte; CW> / CW< melden Erfolg mit 0x0D allein (Regel 1).
// Liegt eine Information sofort vor, steht sie in der Antwort. Kann ein Ergebnis erst später abgefragt werden, kommt nur 0x0D/0x1B und
// der Status wird mit einem eigenen Befehl abgefragt. Ein bekannter Befehl mit unpassendem Flag oder Wert wird mit 0x01 0x1B
// abgewiesen; unbekannte Befehle bleiben ohne Antwort (der Master läuft in seinen Timeout).
//
// Befehle (Flag > = ein/starten, < = aus/abbrechen, kein Flag = Status; ein Wert ist nie erlaubt, außer 0, bei Ct zusätzlich Uhrzeit/Richtung):
//   #:CW>#  WLAN ein (sofort 0x0D, Verbindung kommt später; dauerhaft gespeichert, wie "cfg set wifi.enable on" + "cfg save")
//   #:CW<#  WLAN aus (dauerhaft gespeichert); bei laufendem OTA Fehler 0x05
//   #:CW#   WLAN-Status: 0x00 aus | 0x01 an, nicht verbunden | 0x02 an und verbunden, jeweils gefolgt von 0x0D
//   #:CO>#  OTA-Update starten (URL fest in der Firmware): <Status> <Prozent> 0x0D | <Grund> 0x00 0x1B
//   #:CO<#  OTA-Update abbrechen: <Status> <Prozent> 0x0D (auch wenn nichts läuft) | 0x06 0x00 0x1B (zu spät)
//   #:CO#   OTA-Status (Polling): <Status> <Prozent> 0x0D
//   #:Ct>#  ESP-Uhr in den CP Plus schreiben (wie MQTT clock/sync/set); #:Ct>HHMMSS# stellt zuerst die ESP-Uhr auf diese Uhrzeit und schreibt
//           sie dann in den CP Plus (Sekunden-genau, z. B. #:Ct>134500# = 13:45:00). Die Uhrzeit 00:00:00 ist wie #:Ct># ohne Wert: 000001 nehmen.
//           Antwort 0x0D / Fehler 0x08 (CP Plus nicht bereit), 0x09 (nur im Slave-Betrieb ohne Observer), 0x01 (ungültige Uhrzeit)
//   #:Ct<1# CP Plus stellt die ESP-Uhr (SNTP wird dann nicht benutzt); #:Ct<0# oder #:Ct<# die ESP-Uhr stellt den CP Plus (Standard).
//           Dauerhaft gespeichert. Antwort 0x0D | Fehler 0x09 / 0x07 (Speichern fehlgeschlagen)
//   #:Ct#   Richtung: 0x00 ESP stellt CP Plus | 0x01 CP Plus stellt ESP, gefolgt von 0x0D | 0x09 0x1B
//   #:CR>#  Neustart (Antwort 0x0D, der Neustart folgt kurz danach); nur mit Flag ">" und ohne Wert, sonst Fehler 0x01. Bei laufendem OTA
//           Fehler 0x05 (erst abbrechen). Ein Neustart auf diesem Weg zählt nicht als Fehlstart (Start-Schutz).
//   #:CPx#  Debugger: GPIO-Pin x ändern, nichts wird gespeichert (Neustart stellt alles wieder her). Das Vorzeichen "-" gehört zum Befehl:
//           #:CP>x# Ausgang | #:CP<x# Eingang (ohne Pull) | #:CPx# High (Eingang: Pullup, Ausgang: High) | #:CP-x# Low (Eingang: kein Pull,
//           Ausgang: Low) | #:CP>-x# Low (Eingang: Pulldown, Ausgang: Low) | #:CP<-x# Status. Setzen: 0x0D | <Grund> 0x1B.
//           Status: <Modus> <Pegel> <Pull> 0x0D | <Grund> 0x00 0x00 0x1B. Modus 0 Eingang, 1 Ausgang, 2 unverändert (unbekannt);
//           Pegel 0/1 am Pin; Pull 0 keiner, 1 Pullup, 2 Pulldown (bei Ausgang und unverändert 0). Gründe 0x0A bis 0x0C (siehe Rs485Reason).
//           Geschützt: RX/TX von UART0..2 und der Rollen-Pin; CS und Fault sind änderbar (stört die laufende Funktion bis zum Neustart).
//   #:CL#   Busfehler abfragen (beide Rollen, nur lesen): 0x00 0x0D kein Fehler | 0x01 0x0D Fehler (wie die LED: LIN oder BT). Mit Flag oder anderem Wert: 0x01 0x1B.
//   #:CL1#  Quellen des Fehlers: <LIN> <BT> 0x0D | <Grund> 0x00 0x1B. LIN: Bit 0 Master-Gerät, Bit 1 Slave, Bit 2 Alde-Beobachter; BT: Bit 0 Gerät der Gruppe CA, Bit 1 der Gruppe Ca.
//   #:CM[>]n#  Master-Geräte (docs/RS485.md): n = Master*65536 + Funktion*256 + Wert, dezimal (Master 0 = Adapter, Geräte 1..14, feste Adresse je Gerät,
//           rs485_device.h). Ohne Flag lesen (Wert muss 0 sein): <Master> <Funktion> <Wert hi> <Wert lo> 0x0D; mit ">" schreiben: 0x0D (angenommen,
//           das Ergebnis steht im Schreibstatus, Funktion 0x03). Fehler: <Grund> <Master> <Funktion> 0x00 0x1B (immer 5 Byte wie der Erfolg, das erste Byte
//           ist nie 0x0D/0x1B, deshalb wird die Adresse 13 = 0x0D nie vergeben). Flag "<", Vorzeichen: 0x01. Master 0, Funktion 0 liest die Bitmaske der aktiven Master (Bit n = Adresse n).
//           Funktionen ab 0xC0 sind breit (rs485_device.h): Funktions-Byte 11fffvvv + Wert-Byte = 11-Bit-Wert; Lesen mit der Funktionskennung (Wert 0), sonst Fehler 0x01.
//   #:CS[>]n#  Slave-Geräte (docs/RS485.md): Aufbau, Antwortrahmen und Fehler wie CM, aber eigener Adressraum (SlaveDeviceDesc::rs485_id, 1..14; inetbox 1,
//           alde_3020 2, alde_3030p 3). Es ist höchstens ein Slave-Gerät aktiv; CS Adresse 0 Funktion 0 liefert die Bitmaske. Zuständig ist, was wirklich läuft
//           (auch der Alde-Beobachter am Pin in der Master-Rolle), sonst Fehler 0x0D.
//   #:CA[>]n# / #:Ca[>]n#  BT-Devices (docs/RS485.md): Kodierung wie CM, je Befehl ein eigener Adressraum 1..14. CA = Geräte mit Kommandos, Ca = Geräte, die nur Daten liefern
//           (Ca weist jedes Schreiben mit 0x01 ab). Lesen liefert einen Rahmen mit Längenbyte: 0x00 <Adresse> <Funktion> <Länge> <Daten ...> 0x0D (Länge 0..32);
//           Schreiben und Fehler wie CM (0x0D, <Grund> <Adresse> <Funktion> 0x00 0x1B). Adresse 0: Funktion 0 = Bitmaske der aktiven Geräte, Funktion 1 = der Geräte mit Busfehler.
//   OTA-Status: 0x00 IDLE | 0x01 RECEIVING | 0x02 FINISHING | 0x03 REBOOTING | 0x04 FAILED (wie OtaState)
//   Prozent:    0..100, 0xFF = unbekannt (Gesamtgröße noch nicht bekannt, z. B. beim Verbindungsaufbau)
// Fehlergründe (Byte vor 0x1B), siehe Rs485Reason. Sie sind fortlaufend nummeriert, aber 0x0D (= Erfolg) wird übersprungen, und 0x1B (= Fehler) darf nie
// vergeben werden: als erstes Byte würde die Auswertung des Masters sie als "Antwort ohne Daten" lesen (der Test prüft das).
#include <cstdint>
#include <functional>

#include "rs485_device.h"
#include "ota_update.h"
#include "pin_control.h"
#include "rs485.h"

namespace lin_bus_adapter {

// Abschlussbytes: ASCII 13 (CR) = Erfolg, ASCII 27 (ESC) = Fehler, dezimal gemeint (nicht hexadezimal 0x13 / 0x27).
constexpr uint8_t RS485_OK = 13;    // 0x0D
constexpr uint8_t RS485_ERR = 27;   // 0x1B
constexpr uint8_t RS485_FILL = 0x00;  // Füllbyte: bei CO haben Fehler dieselbe Länge wie der Erfolg (3 Byte), der Master liest immer 3 Byte

enum Rs485Reason : uint8_t {
  RS485_R_BAD_PARAM = 0x01,         // Flag oder Wert passt nicht zum Befehl
  RS485_R_WIFI_OFF = 0x02,          // WLAN ist nicht eingeschaltet
  RS485_R_WIFI_NOT_CONNECTED = 0x03,  // WLAN ist an, aber nicht verbunden (keine IP)
  RS485_R_NO_SSID = 0x04,           // keine SSID konfiguriert
  RS485_R_OTA_BUSY = 0x05,          // OTA läuft bereits / läuft (blockiert WLAN aus)
  RS485_R_OTA_TOO_LATE = 0x06,      // OTA-Abbruch nicht mehr möglich (Image wird geprüft/umgeschaltet)
  RS485_R_INTERNAL = 0x07,          // interner Fehler (z. B. Task nicht startbar, Speichern fehlgeschlagen)
  RS485_R_CP_NOT_READY = 0x08,      // CP Plus nicht bereit (unbekannt, C3-Version, Gerät nicht bereit)
  RS485_R_NOT_AVAILABLE = 0x09,     // Funktion nur im Slave-Betrieb ohne Observer verfügbar
  RS485_R_PIN_UNAVAILABLE = 0x0A,   // CP: Pin gibt es nicht oder er ist reserviert (Flash)
  RS485_R_PIN_PROTECTED = 0x0B,     // CP: Pin ist geschützt (RX/TX von UART0..2, Rollen-Pin)
  RS485_R_PIN_NOT_SUPPORTED = 0x0C, // CP: Funktion am Pin nicht möglich (GPIO 34..39: Ausgang, Pullup, Pulldown)
  RS485_R_FUNC_UNKNOWN = 0x0E,      // CM/CS: Funktion gibt es bei diesem Gerät nicht
  RS485_R_DEVICE_OFFLINE = 0x0F,    // CM/CS: Gerät antwortet nicht (oder noch nie ein Status gelesen)
  RS485_R_MASTER_UNKNOWN = 0x10,    // CM/CS: Adresse unbekannt oder das Gerät ist nicht aktiv (CM im Slave-Betrieb jede Adresse, CS ohne laufendes Slave-Gerät)
};

struct Rs485OtaInfo {
  OtaStatus status;
  bool busy{false};  // ota_busy(): ein Update läuft (der Zustand kann kurz nach dem Start noch IDLE/FAILED vom letzten Lauf zeigen)
};

struct Rs485Env {
  std::function<uint8_t()> wifi_state;      // 0 aus | 1 an | 2 an und verbunden
  std::function<uint8_t(bool on)> wifi_set; // 0 = ok, sonst Rs485Reason; schaltet sofort um und speichert dauerhaft
  std::function<Rs485OtaInfo()> ota_info;
  std::function<bool()> ota_start;          // false = konnte nicht gestartet werden
  std::function<bool()> ota_cancel;         // false = zu spät
  // Uhr (Ct). Nicht gesetzt = nicht verfügbar (Fehler 0x09).
  std::function<uint8_t()> clock_mode;               // 0 = ESP stellt CP Plus, 1 = CP Plus stellt ESP, 0xFF = nicht verfügbar
  std::function<uint8_t(bool from_cp)> clock_mode_set;  // 0 = ok, sonst Rs485Reason; speichert dauerhaft
  std::function<uint8_t(int32_t hms)> clock_write;      // hms 0 = aktuelle ESP-Zeit, sonst HHMMSS; 0 = ok, sonst Rs485Reason
  // Busfehler (CL): 0 = kein Fehler, 1 = Fehler (Slave: Fault-Pin meldet Fehler, Master: Busfehler eines Master-Geräts), 0xFF = nicht verfügbar.
  std::function<uint8_t()> bus_fault;
  // Quellen des Fehlers (CL1): lin = Bit 0 Master-Gerät, Bit 1 Slave (inetbox / LIN-Stack), Bit 2 Alde-Beobachter; bt = Bit 0 BT-Gerät der Gruppe CA, Bit 1 der Gruppe Ca.
  // Rückgabe false = nicht verfügbar (Fehler 0x09). Nicht gesetzt = CL1 nicht verfügbar. bus_fault (CL) ist die Summe: 1, wenn irgendeine Quelle (auch BT) meldet.
  std::function<bool(uint8_t *lin, uint8_t *bt)> bus_fault_sources;
  // BT-Devices (CA: Kommandos, Ca: nur Daten), gleiche Regeln wie die Master-Geräte, je ein eigener Adressraum. Nicht gesetzt = keine Geräte. fault_mask: Bit n = BT-Busfehler
  // des Geräts n (CA/Ca Adresse 0 Funktion 1).
  std::function<Rs485Device *(uint8_t id)> bt_rw_find, bt_ro_find;
  std::function<uint16_t()> bt_rw_mask, bt_ro_mask, bt_rw_fault_mask, bt_ro_fault_mask;
  // Neustart (CR>). Nicht gesetzt = Fehler 0x09. Die Funktion muss den Neustart verzögern, damit die Antwort noch gesendet wird.
  std::function<void()> reboot;
  // Master-Geräte (CM). Nicht gesetzt = keine Master (jede Adresse außer 0 unbekannt, Bitmaske 0). Die Geräte und der Zeiger müssen für die Laufzeit des
  // Programms gelten (sie werden vor dem Start des Ports angelegt und nie entfernt).
  std::function<Rs485Device *(uint8_t id)> master_find;  // nullptr = Adresse unbekannt/nicht aktiv
  std::function<uint16_t()> master_mask;                 // Bit n = Adresse n aktiv (Bit 0 immer 0)
  // Slave-Geräte (CS), gleiche Regeln wie die Master-Geräte. Nicht gesetzt = keine Slave-Geräte (jede Adresse außer 0 unbekannt, Bitmaske 0).
  std::function<Rs485Device *(uint8_t id)> slave_find;   // nullptr = Adresse unbekannt/nicht aktiv
  std::function<uint16_t()> slave_mask;                  // Bit n = Adresse n aktiv (Bit 0 immer 0)
  // Pin-Debugger (CP). nullptr = nicht verfügbar (Fehler 0x09). Der Dispatcher braucht den Zeiger für die Laufzeit des Programms.
  PinControl *pins{nullptr};
};

// Prozentwert für die Antwort (0xFF = Gesamtgröße unbekannt).
uint8_t rs485_ota_percent(size_t done, size_t total);

void register_rs485_commands(Rs485Dispatcher &dispatcher, Rs485Env env);

}  // namespace lin_bus_adapter
