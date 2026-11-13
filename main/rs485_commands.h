#pragma once
// RS485-Befehle (Zuordnung Befehl -> Funktion). Reine Logik, host-testbar: die Aktionen kommen über Rs485Env.
//
// Antwortformat (roh, ohne Rahmen):   [Daten...] 0x13   Erfolg (mit Daten, oder 0x13 allein = einfach ok)
//                                      [Grund]    0x27   Fehler (mit Grund, oder 0x27 allein = Fehler ohne Details)
// Liegt eine Information sofort vor, steht sie in der Antwort. Kann ein Ergebnis erst später abgefragt werden, kommt nur 0x13/0x27 und
// der Status wird mit einem eigenen Befehl abgefragt. Ein bekannter Befehl mit unpassendem Flag oder Wert wird mit 0x01 0x27
// abgewiesen; unbekannte Befehle bleiben ohne Antwort (der Master läuft in seinen Timeout).
//
// Befehle (Flag > = ein/starten, < = aus/abbrechen, kein Flag = Status; ein Wert ist nie erlaubt, außer 0):
//   #:CW>#  WLAN ein (sofort 0x13, Verbindung kommt später; dauerhaft gespeichert, wie "cfg set wifi.enable on" + "cfg save")
//   #:CW<#  WLAN aus (dauerhaft gespeichert); bei laufendem OTA Fehler 0x05
//   #:CW#   WLAN-Status: 0x00 aus | 0x01 an, nicht verbunden | 0x02 an und verbunden, jeweils gefolgt von 0x13
//   #:CO>#  OTA-Update starten (URL fest in der Firmware): <Status> <Prozent> 0x13 | <Grund> 0x27
//   #:CO<#  OTA-Update abbrechen: <Status> <Prozent> 0x13 (auch wenn nichts läuft) | 0x06 0x27 (zu spät)
//   #:CO#   OTA-Status (Polling): <Status> <Prozent> 0x13
//   OTA-Status: 0x00 IDLE | 0x01 RECEIVING | 0x02 FINISHING | 0x03 REBOOTING | 0x04 FAILED (wie OtaState)
//   Prozent:    0..100, 0xFF = unbekannt (Gesamtgröße noch nicht bekannt, z. B. beim Verbindungsaufbau)
// Fehlergründe (Byte vor 0x27), siehe Rs485Reason.
#include <cstdint>
#include <functional>

#include "ota_update.h"
#include "rs485.h"

namespace lin_bus_adapter {

constexpr uint8_t RS485_OK = 0x13;
constexpr uint8_t RS485_ERR = 0x27;

enum Rs485Reason : uint8_t {
  RS485_R_BAD_PARAM = 0x01,         // Flag oder Wert passt nicht zum Befehl
  RS485_R_WIFI_OFF = 0x02,          // WLAN ist nicht eingeschaltet
  RS485_R_WIFI_NOT_CONNECTED = 0x03,  // WLAN ist an, aber nicht verbunden (keine IP)
  RS485_R_NO_SSID = 0x04,           // keine SSID konfiguriert
  RS485_R_OTA_BUSY = 0x05,          // OTA läuft bereits / läuft (blockiert WLAN aus)
  RS485_R_OTA_TOO_LATE = 0x06,      // OTA-Abbruch nicht mehr möglich (Image wird geprüft/umgeschaltet)
  RS485_R_INTERNAL = 0x07,          // interner Fehler (z. B. Task nicht startbar, Speichern fehlgeschlagen)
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
};

// Prozentwert für die Antwort (0xFF = Gesamtgröße unbekannt).
uint8_t rs485_ota_percent(size_t done, size_t total);

void register_rs485_commands(Rs485Dispatcher &dispatcher, Rs485Env env);

}  // namespace lin_bus_adapter
