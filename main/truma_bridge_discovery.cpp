// Home-Assistant MQTT-Discovery für alle unterstützten Truma-Geräte.
#include <cmath>

#include "truma_bridge.h"
#include "lba_version.h"
#include "version.h"  // TRUMA_INETBOX_VERSION (components/truma_inetbox)

namespace lin_bus_adapter {

using namespace esphome::truma_inetbox;

static const char *const UNKNOWN_TPL = "{{ none if value == 'unknown' else value }}";

static std::string object_id(const std::string &key) {
  std::string o = key;
  for (auto &c : o)
    if (c == '/')
      c = '_';
  return o;
}

void TrumaBridge::disc_push_(const std::string &component, const std::string &key, const std::string &json) {
  if (!this->cfg_.discovery_enabled)
    return;
  Msg m{Msg::PUBLISH,
        this->cfg_.discovery_prefix + "/" + component + "/" + this->disc_node_() + "/" + object_id(key) + "/config",
        json, 1, true};
  this->discovery_.push_back(m);
  if (this->synced_)
    this->queue_(m);
}

void TrumaBridge::disc_base_(Json &j, const std::string &key, const std::string &name, bool has_state, bool has_cmd,
                             bool diagnostic, bool disabled) {
  j.s("name", name).s("unique_id", this->disc_node_() + "_" + object_id(key));
  if (has_state)
    j.s("state_topic", this->disc_adapter_ ? this->ta_(key) : this->t_(key));
  if (has_cmd)
    j.s("command_topic", this->t_(key + "/set"));  // Befehle gibt es nur für die Truma
  j.s("availability_topic", this->ta_("status")).s("payload_available", "online").s("payload_not_available", "offline");
  if (diagnostic)
    j.s("entity_category", "diagnostic");
  if (disabled)
    j.b("enabled_by_default", false);
  Json dev;
  dev.arr("identifiers", {this->disc_node_()});
  if (this->disc_adapter_) {
    // manufacturer und configuration_url sind feste Herkunftsangaben (Zusatzbedingung zur GPL-3.0, siehe README, Abschnitt Lizenz): nicht ändern.
    dev.s("name", this->cfg_.device_name)
        .s("manufacturer", "Rajiva Stevenson")
        .s("model", "ESP32 LIN-Bus-Adapter")
        .s("sw_version", PROJECT_VER)   // Image version (from CMakeLists.txt, matches esp_app_desc_t.version)
        .s("hw_version", LBA_ADAPTER_VERSION)   // Adapter version
        .s("configuration_url", "https://github.com/rajiva35/lin-bus-adapter");
  } else {
    dev.s("name", this->cfg_.truma_device_name)
        .s("manufacturer", "Truma")
        .s("model", "iNet Box (ESP32-Emulation, CP Plus)")
        .s("sw_version", TRUMA_INETBOX_VERSION)  // Truma device version
        .s("via_device", this->cfg_.node_id);
  }
  j.obj("device", dev);
}

void TrumaBridge::disc_sensor_(const std::string &key, const std::string &name, const char *unit,
                               const char *dev_class, bool diag, bool disabled, bool maybe_unknown) {
  Json j;
  this->disc_base_(j, key, name, true, false, diag, disabled);
  if (unit && *unit) {
    j.s("unit_of_measurement", unit);
    j.s("state_class", "measurement");
  }
  if (dev_class && *dev_class)
    j.s("device_class", dev_class);
  if (maybe_unknown)
    j.s("value_template", UNKNOWN_TPL);
  this->disc_push_("sensor", key, j.str());
}

void TrumaBridge::disc_binary_(const std::string &key, const std::string &name, const char *dev_class, bool diag,
                               bool disabled) {
  Json j;
  this->disc_base_(j, key, name, true, false, diag, disabled);
  j.s("payload_on", "ON").s("payload_off", "OFF");
  if (dev_class && *dev_class)
    j.s("device_class", dev_class);
  this->disc_push_("binary_sensor", key, j.str());
}

void TrumaBridge::disc_number_(const std::string &key, const std::string &name, float min, float max, float step,
                               const char *unit, bool disabled) {
  Json j;
  this->disc_base_(j, key, name, true, true, false, disabled);
  j.n("min", min).n("max", max).n("step", step).s("mode", "box");
  if (unit && *unit)
    j.s("unit_of_measurement", unit);
  this->disc_push_("number", key, j.str());
}

void TrumaBridge::disc_select_(const std::string &key, const std::string &name,
                               const std::vector<std::string> &options, bool disabled) {
  Json j;
  this->disc_base_(j, key, name, true, true, false, disabled);
  j.arr("options", options);
  this->disc_push_("select", key, j.str());
}

void TrumaBridge::disc_text_(const std::string &key, const std::string &name, const char *pattern, int min_len, int max_len) {
  Json j;
  this->disc_base_(j, key, name, true, true, false, false);
  j.n("min", min_len).n("max", max_len).s("pattern", pattern);
  this->disc_push_("text", key, j.str());
}

void TrumaBridge::disc_switch_(const std::string &key, const std::string &name) {
  Json j;
  this->disc_base_(j, key, name, true, true, false, false);
  j.s("payload_on", "ON").s("payload_off", "OFF").s("state_on", "ON").s("state_off", "OFF");
  this->disc_push_("switch", key, j.str());
}

void TrumaBridge::disc_button_(const std::string &key, const std::string &name) {
  Json j;
  this->disc_base_(j, key, name, false, true, false, false);
  j.s("payload_press", "PRESS");
  this->disc_push_("button", key, j.str());
}

void TrumaBridge::disc_climate_(const ClimateDef &c) {
  Json j;
  this->disc_base_(j, c.key, c.name, false, false, false, c.disabled);
  j.arr("modes", c.modes)
      .s("mode_state_topic", this->t_(c.mode_key))
      .s("mode_command_topic", this->t_(c.mode_key + "/set"))
      .s("temperature_state_topic", this->t_(c.target_key))
      .s("temperature_command_topic", this->t_(c.target_key + "/set"))
      .s("temperature_state_template",
         "{{ none if value | float(0) < " + std::to_string((int) c.off_below) + " else value }}")
      .s("current_temperature_topic", this->t_(c.current_key))
      .s("current_temperature_template", UNKNOWN_TPL)
      .n("min_temp", c.min)
      .n("max_temp", c.max)
      .n("temp_step", c.step)
      .n("precision", 0.1)
      .s("temperature_unit", "C");
  if (!c.fan_key.empty()) {
    j.arr("fan_modes", c.fan_modes)
        .s("fan_mode_state_topic", this->t_(c.fan_key))
        .s("fan_mode_command_topic", this->t_(c.fan_key + "/set"));
  }
  this->disc_push_("climate", c.key, j.str());
}

// ------------------------------------------------------------------ Gruppen
// Adapter-Gerät: rollenunabhängige Diagnose (<base>/info/...). Die Werte setzt main über set_info().
void TrumaBridge::build_adapter_discovery_() {
  this->disc_adapter_ = true;
  // Keine Firmware-Entität: die Adapter-Version steht schon im Gerät (sw_version). Das Topic <base>/info/version bleibt.
  this->disc_sensor_("info/role", "Role", "", "", true);
  this->disc_sensor_("info/slot", "Boot Slot", "", "", true);
  this->disc_sensor_("info/fw_status", "Firmware Status", "", "", true);
  this->disc_sensor_("info/ip", "IP Address", "", "", true);
  this->disc_sensor_("info/wifi_rssi", "WiFi Signal", "dBm", "signal_strength", true);
  this->disc_sensor_("info/uptime", "Uptime", "s", "duration", true);
  this->disc_adapter_ = false;
}

// Truma-Gerät (<base>/<truma_topic>/...).
void TrumaBridge::build_common_discovery_() {
  this->disc_binary_("lin/cp_plus_connected", "CP Plus Connected", "connectivity");
  this->disc_binary_("lin/bus_fault", "LIN Bus Fault", "problem", true);
  this->disc_sensor_("info/version", "iNet Box Software", "", "", true);
  this->disc_sensor_("info/heater_device", "Heater Device", "", "", true);
  this->disc_binary_("info/aircon_present", "Aircon Present", "", true);
}

void TrumaBridge::build_heater_discovery_() {
  const bool vario = this->is_vario_();
  const bool diesel = this->is_diesel_();
  const std::vector<std::string> fan_opts = {"off", this->fan_label_(1), this->fan_label_(2), "boost"};
  const std::vector<std::string> mix_opts = {this->mix_label_(0), "mix_1", "mix_2", "electric_1", "electric_2"};

  // Klimageräte (Raum / Warmwasser)
  this->disc_climate_({"heater/room", "Room", "heater/room/mode", "heater/room/fan_mode",
                       "heater/room/target_temperature", "heater/room/current_temperature",
                       {"off", "heat"}, {"off", "low", "medium", "high"}, 5, 30, 1, 5});
  this->disc_climate_({"heater/water", "Water", "heater/water/mode", "", "heater/water/target_temperature",
                       "heater/water/current_temperature", {"off", "heat"}, {}, 40, 80, 20, 40});

  this->disc_sensor_("heater/room/current_temperature", "Room Temperature", "°C", "temperature", false, false, true);
  this->disc_sensor_("heater/water/current_temperature", "Water Temperature", "°C", "temperature", false, false, true);
  this->disc_number_("heater/room/target_temperature", "Room Target Temperature", 0, 30, 1, "°C");
  this->disc_number_("heater/water/target_temperature", "Water Target Temperature", 0, 80, 20, "°C");
  this->disc_number_("heater/electric_power_level", "Electric Power Level", 0, 1800, 900, "W");
  this->disc_select_("heater/fan_mode", vario ? "Fan Mode (Vario Heat)" : "Fan Mode", fan_opts);
  this->disc_select_("heater/energy_mix", diesel ? "Energy Mix (Diesel)" : "Energy Mix", mix_opts);

  this->disc_binary_("heater/room_active", "Room Heating", "heat");
  this->disc_binary_("heater/water_active", "Water Heating", "heat");
  this->disc_binary_("heater/has_error", "Heater Error", "problem");
  if (diesel)
    this->disc_binary_("heater/energy_diesel", "Energy: Diesel", "");
  else
    this->disc_binary_("heater/energy_gas", "Energy: Gas", "");
  this->disc_binary_("heater/energy_mix_1", "Energy: Mix 1", "");
  this->disc_binary_("heater/energy_mix_2", "Energy: Mix 2", "");
  this->disc_binary_("heater/energy_electric", "Energy: Electric", "");
  this->disc_binary_("heater/heating_demand", "Heating Demand (experimental)", "heat", true, true);
  this->disc_binary_("heater/mains_power", "230 V Mains (experimental)", "power", true, true);

  this->disc_sensor_("heater/error_code", "Error Code", "", "", true);
  this->disc_sensor_("heater/operating_status", "Operating Status", "", "", true);
  this->disc_sensor_("heater/operating_status_text", "Operating Status Text", "", "", true);
  this->disc_sensor_("heater/heating_mode_raw", "Heating Mode (raw)", "", "", true, true);
  this->disc_sensor_("heater/energy_mix_raw", "Energy Mix (raw)", "", "", true, true);
  this->disc_sensor_("heater/pid22_byte0", "PID 22 Byte 0", "", "", true, true);
  this->disc_sensor_("heater/pid22_byte1", "PID 22 Byte 1", "", "", true, true);
  this->disc_sensor_("heater/vent_mode", "Vent Mode (experimental)", "", "", true, true);

  // Timer
  this->disc_switch_("timer/active", "Timer");
  this->disc_binary_("timer/room_active", "Timer Room Heating", "");
  this->disc_binary_("timer/water_active", "Timer Water Heating", "");
  this->disc_text_("timer/start", "Timer Start", "^([01][0-9]|2[0-3]):[0-5][0-9]$");
  this->disc_text_("timer/stop", "Timer Stop", "^([01][0-9]|2[0-3]):[0-5][0-9]$");
  this->disc_number_("timer/room_temperature", "Timer Room Temperature", 0, 30, 1, "°C");
  this->disc_select_("timer/heating_mode", "Timer Fan Mode",
                     {this->fan_label_(1), this->fan_label_(2), "boost"});
  this->disc_select_("timer/water_temperature", "Timer Water Temperature", {"off", "eco", "high", "boost"});
  this->disc_select_("timer/energy_mix", "Timer Energy Mix", mix_opts);

  // Uhr
  this->disc_sensor_("clock/time", "CP Plus Clock", "", "", true);
  this->disc_button_("clock/sync", "Sync Clock");
  // Uhrzeit setzen (auch ohne WLAN/NTP): Textfeld HH:MM:SS, wirkt auf ESP-Uhr und CP Plus. Richtung: CP Plus -> ESP (statt SNTP).
  this->disc_text_("clock/set_time", "Set Clock", "^([01][0-9]|2[0-3]):[0-5][0-9](:[0-5][0-9])?$", 5, 8);
  this->disc_switch_("clock/from_cp", "Clock From CP Plus");
}

void TrumaBridge::build_aircon_discovery_() {
  this->disc_climate_({"aircon", "Aircon", "aircon/climate_mode", "aircon/climate_fan_mode",
                       "aircon/target_temperature", "aircon/current_temperature",
                       {"off", "cool", "heat", "heat_cool", "fan_only"}, {"auto", "low", "medium", "high"}, 16, 31, 1,
                       16});
  this->disc_select_("aircon/mode", "Aircon Mode", {"off", "ventilation", "cooling", "heating", "auto"});
  this->disc_select_("aircon/vent_mode", "Aircon Vent Mode", {"low", "mid", "high", "night", "auto"});
  this->disc_number_("aircon/target_temperature", "Aircon Target Temperature", 15, 31, 1, "°C");
  this->disc_sensor_("aircon/current_temperature", "Aircon Temperature", "°C", "temperature", false, false, true);
  this->disc_number_("aircon/light", "Aircon Light", 0, 5, 1, "");

  // Klimaautomatik des CP Plus: im Original "experimentell, nicht an Hardware bestätigt" -> standardmäßig deaktiviert.
  this->disc_climate_({"aircon_auto", "Aircon Auto", "aircon_auto/mode", "", "aircon_auto/target_temperature",
                       "aircon_auto/current_temperature", {"off", "auto"}, {}, 18, 25, 1, 18, true});
  this->disc_number_("aircon_auto/target_temperature", "Aircon Auto Target Temperature", 0, 25, 1, "°C", true);
  this->disc_binary_("aircon_auto/active", "Aircon Auto Active", "", false, true);
}

}  // namespace lin_bus_adapter
