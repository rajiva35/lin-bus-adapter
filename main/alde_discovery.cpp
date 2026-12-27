// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Home-Assistant-Discovery der Alde-Heizung: ein eigenes Gerät (via_device = der Adapter), je Variante (alde_3020, alde_3030p) mit den Entitäten unten.
// Alle Werte kommen aus einem retained JSON (<base>/master/<id>/state), Befehle gehen auf <base>/master/<id>/<name>/set.
// Ungültige Temperaturen sind im JSON null (HA zeigt "unbekannt"). Die Entitäten der 3020 für Zone 2 und AC-Automatik gibt es bei der 3030 Plus nicht.
#include "alde_ci.h"
#include "json.h"

namespace lin_bus_adapter {

namespace {

struct Ctx {
  const AdapterDiscoveryConfig &cfg;
  std::string root;  // <base>/master/<id>
  std::string node;  // <node_id>_<id>
  const char *name;
  const char *model;
  alde::Caps caps;
  mutable size_t index = 0;  // laufende Nachricht (AdapterDiscoveryConfig::in_part)
};

Json device_block(const Ctx &c) {
  Json dev;
  dev.arr("identifiers", {c.node});
  dev.s("name", c.name).s("manufacturer", "Alde").s("model", c.model).s("sw_version", AldeCi::kVersion);
  dev.s("via_device", c.cfg.node_id);
  return dev;
}

// with_device_availability == false: nur die Verfügbarkeit des Adapters (Entität "Online", Busfehler).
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
    j.s("icon", icon);
  if (diagnostic)
    j.s("entity_category", "diagnostic");
  push(c, out, "binary_sensor", object, j);
}

void sw(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *object, const char *name, const char *path, const char *cmd) {
  Json j = base(c, object, name, true);
  j.s("value_template", onoff(path)).s("command_topic", c.root + "/" + cmd);
  j.s("payload_on", "ON").s("payload_off", "OFF").s("state_on", "ON").s("state_off", "OFF");
  push(c, out, "switch", object, j);
}

void temperature(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *object, const char *name, const char *path) {
  Json j = base(c, object, name, true);
  j.s("value_template", std::string("{{ ") + path + " }}").s("device_class", "temperature").s("unit_of_measurement", "°C").s("state_class", "measurement");
  push(c, out, "sensor", object, j);
}

void setpoint(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *object, const char *name, const char *path, const char *cmd) {
  Json j = base(c, object, name, true);
  j.s("value_template", std::string("{{ ") + path + " }}").s("command_topic", c.root + "/" + cmd);
  j.n("min", 5).n("max", 30).n("step", 0.5).s("mode", "box").s("device_class", "temperature").s("unit_of_measurement", "°C");
  push(c, out, "number", object, j);
}

void alde_discovery(const Ctx &c, std::vector<DiscoveryMessage> *out) {
  sw(c, out, "panel", "Panel", "value_json.status.panel_on", "panel/set");
  setpoint(c, out, "setpoint", "Setpoint", "value_json.status.zone1_setpoint", "setpoint/set");
  temperature(c, out, "temperature", "Temperature", "value_json.status.zone1_temp");
  temperature(c, out, "outdoor", "Outdoor temperature", "value_json.status.outdoor_temp");
  sw(c, out, "gas", "Gas", "value_json.status.gas_on", "gas/set");
  {  // Select Electric power
    Json j = base(c, "electric", "Electric power", true);
    j.s("value_template", "{{ value_json.status.electric_power }}").s("command_topic", c.root + "/electric/set");
    j.arr("options", {"off", "1kW", "2kW", "3kW"});
    push(c, out, "select", "electric", j);
  }
  {  // Select Water mode
    Json j = base(c, "water", "Water mode", true);
    j.s("value_template", "{{ value_json.status.water_mode }}").s("command_topic", c.root + "/water/set");
    if (c.caps.water_auto)
      j.arr("options", {"off", "normal", "boost", "auto"});
    else
      j.arr("options", {"off", "normal", "boost"});
    push(c, out, "select", "water", j);
  }
  if (c.caps.zone2) {
    setpoint(c, out, "setpoint2", "Setpoint zone 2", "value_json.status.zone2_setpoint", "setpoint2/set");
    temperature(c, out, "temperature2", "Temperature zone 2", "value_json.status.zone2_temp");
  }
  if (c.caps.ac_auto)
    sw(c, out, "ac_auto", "AC auto", "value_json.status.ac_auto", "ac_auto/set");
  binary(c, out, "gas_valve", "Gas valve open", onoff("value_json.status.gas_valve_open"), nullptr, false, true, "mdi:valve");
  binary(c, out, "pump", "Pump running", onoff("value_json.status.pump_running"), "running", false, true, "mdi:pump");
  binary(c, out, "ac_power", "AC power available", onoff("value_json.status.ac_available"), "power", false);
  binary(c, out, "error", "Error", onoff("value_json.status.error"), "problem", false);
  binary(c, out, "panel_busy", "Panel busy", onoff("value_json.diagnostics.panel_busy"), nullptr, true);
  binary(c, out, "online", "Online", "{{ 'ON' if value_json.diagnostics.alive == 'online' else 'OFF' }}", "connectivity", false, false);
  {  // Busfehler dieses Geräts (Diagnose): eigenes Topic, unabhängig vom Gerätestatus; der globale Wert steht am Adapter (<base>/lin/bus_fault)
    Json j = base(c, "bus_fault", "LIN bus fault", false, "lin/bus_fault");
    j.s("payload_on", "ON").s("payload_off", "OFF").s("device_class", "problem").s("entity_category", "diagnostic");
    push(c, out, "binary_sensor", "bus_fault", j);
  }
}

}  // namespace

void alde_3020_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
  const Ctx c{cfg, cfg.base_topic + "/master/" + AldeCi::kId3020, cfg.node_id + "_" + AldeCi::kId3020, AldeCi::kName3020, "Compact 3020",
              alde::caps(alde::Variant::A3020)};
  alde_discovery(c, out);
}

void alde_3030p_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
  const Ctx c{cfg, cfg.base_topic + "/master/" + AldeCi::kId3030P, cfg.node_id + "_" + AldeCi::kId3030P, AldeCi::kName3030P, "Compact 3030 Plus",
              alde::caps(alde::Variant::A3030P)};
  alde_discovery(c, out);
}

}  // namespace lin_bus_adapter
