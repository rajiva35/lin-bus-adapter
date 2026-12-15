// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Grundtypen der BT-Devices (reine Logik ohne Bluetooth-Stack, host-testbar): Geräteadresse (MAC), Werbepaket, Liste von MACs aus der Konfiguration.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lin_bus_adapter {

// Geräteadresse eines BLE-Geräts. Die Bytes stehen in der Reihenfolge der Textschreibweise (AA:BB:CC:DD:EE:FF -> b[0] = 0xAA).
struct BtAddr {
  uint8_t b[6] = {0, 0, 0, 0, 0, 0};
  uint8_t type = 0;  // BLE-Adresstyp (0 öffentlich, 1 zufällig); nur für den Verbindungsaufbau, nicht Teil des Vergleichs

  bool operator==(const BtAddr &o) const {
    for (int i = 0; i < 6; i++)
      if (b[i] != o.b[i])
        return false;
    return true;
  }
  bool operator!=(const BtAddr &o) const { return !(*this == o); }
  bool is_zero() const {
    for (int i = 0; i < 6; i++)
      if (b[i] != 0)
        return false;
    return true;
  }
};

// "AA:BB:CC:DD:EE:FF" (genau 17 Zeichen, Groß- oder Kleinbuchstaben). false bei jedem anderen Text.
bool bt_addr_parse(const std::string &s, BtAddr *out);
// Immer in Großbuchstaben: "AA:BB:CC:DD:EE:FF".
std::string bt_addr_str(const BtAddr &a);

// Ergebnis der Prüfung einer MAC-Liste
enum class BtListErr : uint8_t { OK, FORMAT, DUPLICATE, TOO_MANY };
// Liste aus der Konfiguration: MACs mit "," getrennt, Leerzeichen um die Einträge erlaubt, leer = keine (Ergebnis OK, out leer). FORMAT bei einer ungültigen
// MAC, DUPLICATE bei derselben MAC zweimal, TOO_MANY bei mehr als max Einträgen. out nur bei OK gesetzt.
BtListErr bt_addr_list_parse(const std::string &s, size_t max, std::vector<BtAddr> *out);

// Ein empfangenes Werbepaket (passiver Scan) oder eine Scan-Antwort.
struct BtAdvert {
  BtAddr addr;
  int8_t rssi = 0;
  bool connectable = false;
  std::vector<uint8_t> data;  // rohe AD-Strukturen (Länge, Typ, Daten ...)
};

// Sucht in den AD-Strukturen eines Werbepakets die erste mit dem Typ und liefert Zeiger und Länge der Nutzdaten (ohne Länge- und Typbyte). nullptr, wenn es
// keine gibt oder die Strukturen abgeschnitten sind. Typ 0xFF = Herstellerdaten (die ersten zwei Bytes sind die Firmenkennung, little endian).
const uint8_t *bt_ad_find(const std::vector<uint8_t> &data, uint8_t type, size_t *len);
// Name des Geräts aus den AD-Strukturen (Typ 0x09 vollständig, sonst 0x08 gekürzt), leer = kein Name.
std::string bt_ad_name(const std::vector<uint8_t> &data);

}  // namespace lin_bus_adapter
