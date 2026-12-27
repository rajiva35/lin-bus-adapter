// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Home-Assistant-Discovery des Dometic-Kühlschranks: ein eigenes Gerät (via_device = der Adapter) mit den Entitäten unten.
// Alle Werte kommen aus einem retained JSON (<base>/master/dom_rc10/state), Befehle gehen auf <base>/master/dom_rc10/<name>/set.
// lock, c_mode, sync und page stehen nur im JSON, sie haben keine Entität. Der Fehlercode ist eine Diagnose-Entität, der Fehlertext nicht.
#include "dometic_fridge.h"
#include "json.h"

namespace lin_bus_adapter {

namespace {

struct Ctx {
  const AdapterDiscoveryConfig &cfg;
  std::string root;  // <base>/master/dom_rc10
  std::string node;  // <node_id>_dom_rc10
  mutable size_t index = 0;  // laufende Nachricht (AdapterDiscoveryConfig::in_part)
};

Json device_block(const Ctx &c) {
  Json dev;
  dev.arr("identifiers", {c.node});
  dev.s("name", DometicFridge::kName).s("manufacturer", "Dometic").s("model", "RC 10").s("sw_version", DometicFridge::kVersion);
  dev.s("via_device", c.cfg.node_id);
  return dev;
}

// Gemeinsame Felder. with_device_availability == false: nur die Verfügbarkeit des Adapters (Entität "Online").
Json base(const Ctx &c, const char *object, const char *name, bool with_device_availability, const char *state_suffix = "state") {
  Json j;
  j.s("name", name).s("unique_id", c.node + "_" + object);
  Json a1;
  a1.s("topic", c.cfg.base_topic + "/status").s("payload_available", "online").s("payload_not_available", "offline");
  std::string av = "[" + a1.str();
  if (with_device_availability) {
    Json a2;
    a2.s("topic", c.root + "/availability").s("payload_available", "online").s("payload_not_available", "offline");
    av += "," + a2.str();
  }
  av += "]";
  j.raw("availability", av);
  if (with_device_availability)
    j.s("availability_mode", "all");
  j.s("state_topic", c.root + "/" + state_suffix);
  Json dev = device_block(c);
  j.obj("device", dev);
  return j;
}

DiscoveryMessage msg(const Ctx &c, const char *component, const char *object, const Json &j) {
  return DiscoveryMessage{c.cfg.discovery_prefix + "/" + component + "/" + c.node + "/" + object + "/config", j.str()};
}

// Nur die Nachrichten des verlangten Ausschnitts behalten: so liegt nie der Text aller Entitäten zugleich im RAM.
void push(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *component, const char *object, const Json &j) {
  if (c.cfg.in_part(c.index++))
    out->push_back(msg(c, component, object, j));
}

std::string onoff(const char *path) { return std::string("{{ 'ON' if ") + path + " else 'OFF' }}"; }

void binary(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *object, const char *name, const std::string &tmpl, const char *dev_class,
            bool diagnostic, bool device_availability = true, const char *icon = nullptr) {
  Json j = base(c, object, name, device_availability);
  j.s("value_template", tmpl);
  if (dev_class != nullptr)
    j.s("device_class", dev_class);
  if (icon != nullptr)
    j.s("icon", icon);  // überschreibt das Standardsymbol der Geräteklasse in Home Assistant
  if (diagnostic)
    j.s("entity_category", "diagnostic");
  push(c, out, "binary_sensor", object, j);
}

}  // namespace

void dometic_rc10_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
  const Ctx c{cfg, cfg.base_topic + "/master/" + DometicFridge::kId, cfg.node_id + "_" + DometicFridge::kId};

  {  // Switch Power
    Json j = base(c, "power", "Power", true);
    j.s("value_template", onoff("value_json.status.power_on")).s("command_topic", c.root + "/power/set");
    j.s("payload_on", "ON").s("payload_off", "OFF").s("state_on", "ON").s("state_off", "OFF");
    push(c, out, "switch", "power", j);
  }
  {  // Select Mode
    Json j = base(c, "mode", "Mode", true);
    j.s("value_template", "{{ value_json.status.user_mode }}").s("command_topic", c.root + "/mode/set");
    j.arr("options", {"performance", "silent", "turbo"});
    push(c, out, "select", "mode", j);
  }
  {  // Select Setting (Kühlstufe 1..5)
    Json j = base(c, "setting", "Setting", true);
    j.s("value_template", "{{ value_json.status.set_step }}").s("command_topic", c.root + "/setting/set");
    j.arr("options", {"1", "2", "3", "4", "5"});
    push(c, out, "select", "setting", j);
  }
  binary(c, out, "compressor", "Compressor running", onoff("value_json.status.compressor_on"), "running", false, true, "mdi:fridge-industrial");
  binary(c, out, "door", "Door", onoff("value_json.status.door_status"), "door", false);
  binary(c, out, "condenser_fan", "Condenser fan running", onoff("value_json.status.condenser_fan_on"), "running", false, true, "mdi:fan");
  binary(c, out, "online", "Online", "{{ 'ON' if value_json.diagnostics.alive == 'online' else 'OFF' }}", "connectivity", false, false);
  binary(c, out, "fan1_present", "Fan 1 present", onoff("value_json.diagnostics.fan1_available"), nullptr, true);
  binary(c, out, "fan2_present", "Fan 2 present", onoff("value_json.diagnostics.fan2_available"), nullptr, true);
  {  // Sensor Power source
    Json j = base(c, "power_source", "Power source", true);
    j.s("value_template", "{{ value_json.status.power_source }}").s("device_class", "enum");
    j.arr("options", {"AC", "DC12", "DC24", "unknown"});
    push(c, out, "sensor", "power_source", j);
  }
  {  // Busfehler dieses Geräts (Diagnose): eigenes Topic, unabhängig vom Gerätestatus; der globale Wert steht am Adapter (<base>/lin/bus_fault)
    Json j = base(c, "bus_fault", "LIN bus fault", false, "lin/bus_fault");
    j.s("payload_on", "ON").s("payload_off", "OFF").s("device_class", "problem").s("entity_category", "diagnostic");
    push(c, out, "binary_sensor", "bus_fault", j);
  }
  {  // Sensor Error code
    Json j = base(c, "error_code", "Error code", true);
    j.s("value_template", "{{ value_json.diagnostics.error_code }}").s("entity_category", "diagnostic");
    push(c, out, "sensor", "error_code", j);
  }
  {  // Sensor Error (Text)
    Json j = base(c, "error", "Error", false);  // nur vom Adapter abhängig: zeigt auch bei offline den Text "No response from fridge"
    j.s("value_template", "{{ value_json.diagnostics.error }}");
    push(c, out, "sensor", "error", j);
  }
}

}  // namespace lin_bus_adapter
