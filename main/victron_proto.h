#pragma once
// Victron "Instant Readout" (BLE-Werbepakete), reine Funktionen ohne Bluetooth-Stack.
// Feldlayouts nach keshavdv/victron-ble (Unlicense) und Fabian-Schmidt/esphome-victron_ble (GPL-3.0), neu geschrieben.
//
// Herstellerdaten (Firmenkennung 0x02E1), danach:
//   [0] 0x10, [1] frei, [2..3] Modell (LE), [4] Record-Typ, [5..6] Zähler = IV (LE), [7] erstes Byte des Schlüssels,
//   [8..] mit AES-128-CTR verschlüsselte Daten (Zähler little endian).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lin_bus_adapter {

constexpr uint16_t kVictronCompany = 0x02E1;
constexpr size_t kVictronMaxData = 24;

enum class VicKind : uint8_t {
  SKIP,      // Bits ohne Ausgabe
  U,         // vorzeichenlos
  S,         // vorzeichenbehaftet
  STATE,     // Betriebszustand, als Text ausgegeben
  AUX,       // 16-Bit-Zusatzeingang; Bedeutung steht in den folgenden 2 Bits
};

struct VicField {
  const char *key;  // MQTT-Unterthema und object_id
  VicKind kind;
  uint8_t bits;
  uint32_t na;      // Rohwert "nicht verfügbar"; kVicNoNa = keiner
  double scale, offset;
  const char *name;  // Name in Home Assistant
  const char *unit, *device_class, *state_class;
  uint8_t decimals;
};
constexpr uint32_t kVicNoNa = 0xFFFFFFFFu;

struct VicType {
  uint8_t record;
  const char *name;
  const VicField *fields;
  size_t n;
};

struct VicValue {
  const VicField *field;  // bei AUX: das Ersatzfeld (starter_voltage, midpoint_voltage, temperature)
  bool valid;
  double number;
  const char *text;  // nur STATE
};

struct VicHeader {
  uint16_t model;
  uint8_t record;
  uint16_t counter;
  uint8_t key_check;
};

const VicType *victron_type(uint8_t record);      // nullptr = Record-Typ unbekannt
const VicType *victron_types(size_t *n);
// Sucht die Instant-Readout-Daten in den AD-Strukturen. data zeigt auf das Byte 0x10.
bool victron_find(const std::vector<uint8_t> &adv, const uint8_t **data, size_t *len, VicHeader *h);
void victron_aes128_encrypt(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);
// false = Schlüssel passt nicht (Prüfbyte) oder Paket zu kurz.
bool victron_decrypt(const uint8_t *data, size_t len, const uint8_t key[16], uint8_t *out, size_t *out_len);
// Felder, für die das Paket zu kurz ist, fehlen im Ergebnis.
void victron_decode(const VicType &t, const uint8_t *plain, size_t len, std::vector<VicValue> *out);
bool victron_key_parse(const std::string &hex, uint8_t key[16]);
// Alle Feldnamen, die irgendein Typ liefern kann (ohne Dubletten), zum Entfernen in Home Assistant.
std::vector<const VicField *> victron_all_fields();

}  // namespace lin_bus_adapter
