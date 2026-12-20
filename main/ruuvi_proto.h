// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Dekodierung der Werbepakete von Ruuvi-Sensoren (reine Funktionen, host-testbar). Die Sensoren senden ihre Messwerte als Herstellerdaten (AD-Typ 0xFF) mit der
// Firmenkennung 0x0499 (im Paket 0x99 0x04); danach kommt das Datenformat. Unterstützt: Format 5 (RAWv2, aktuelle Tags) und Format 3 (RAWv1, ältere Firmware).
// Quelle der Formate und der Testvektoren: docs.ruuvi.com, Bluetooth Advertisements, „Data format 5 (RAWv2)“ und „Data format 3 (RAWv1)“. Alle Zahlen sind MSB zuerst.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lin_bus_adapter {

constexpr uint16_t kRuuviCompanyId = 0x0499;

struct RuuviRecord {
  uint8_t format = 0;  // 3 oder 5
  // Nicht jeder Wert ist da: Format 3 hat keine Sendeleistung, keinen Bewegungszähler und keine Laufnummer, und Format 5 kennzeichnet einen fehlenden Wert mit dem
  // größten (vorzeichenlos) bzw. kleinsten (vorzeichenbehaftet) Wert.
  bool has_temp = false, has_hum = false, has_press = false, has_acc = false, has_batt = false, has_tx = false, has_move = false, has_seq = false;
  int32_t temp_mc = 0;       // Temperatur in Milli-°C
  uint32_t hum_u = 0;        // Luftfeuchte in 0,0001 % (1000000 = 100 %)
  uint32_t press_pa = 0;     // Luftdruck in Pa
  int16_t acc_mg[3] = {0, 0, 0};  // Beschleunigung X, Y, Z in mG
  uint16_t batt_mv = 0;      // Akkuspannung in mV
  int8_t tx_dbm = 0;         // Sendeleistung in dBm
  uint8_t move = 0;          // Bewegungszähler (läuft über)
  uint16_t seq = 0;          // Laufnummer der Messung
};

// Dekodiert die Nutzdaten ab dem Formatbyte (ohne Firmenkennung). false bei unbekanntem Format oder zu kurzen Daten (Format 3: mindestens 14 Byte, Format 5:
// mindestens 18 Byte, die MAC am Ende wird nicht gebraucht).
bool ruuvi_decode_payload(const uint8_t *p, size_t n, RuuviRecord *out);

// Sucht in den AD-Strukturen eines Werbepakets die Herstellerdaten mit der Firmenkennung 0x0499 und dekodiert sie. false, wenn es keine gibt oder sie sich nicht
// dekodieren lassen (andere Formate, zum Beispiel E1, werden nicht verstanden und ignoriert).
bool ruuvi_decode_adv(const std::vector<uint8_t> &ad, RuuviRecord *out);

// Einheiten der Ausgabe (RS485 und MQTT), mit Rundung auf die nächste Einheit:
int16_t ruuvi_temp_c001(const RuuviRecord &r);   // 0,01 °C
uint16_t ruuvi_hum_c001(const RuuviRecord &r);   // 0,01 %
uint16_t ruuvi_press_dhpa(const RuuviRecord &r); // 0,1 hPa

}  // namespace lin_bus_adapter
