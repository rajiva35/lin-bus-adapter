// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Home-Assistant-Discovery der Thetford-Kühlschränke: je Modell ein eigenes Gerät (via_device = der Adapter) mit den Entitäten unten.
// Alle Werte kommen aus einem retained JSON (<base>/master/<id>/state), Befehle gehen auf <base>/master/<id>/<name>/set.
// Gemeinsam (9): Power, Night, Fridge level, Freezer level, DC voltage, Online, LIN bus fault, Error code, Error.
// Nur N4000 (4 mehr): Mode, AC voltage, D+ signal, Door heater. Das Rohframe (diagnostics.frame) steht nur im JSON, es hat keine Entität.
#include "json.h"
#include "thetford_fridge.h"

namespace lin_bus_adapter {

namespace {

struct Ctx {
  const AdapterDiscoveryConfig &cfg;
  std::string id;    // thet_t2000 / thet_n4000
  std::string root;  // <base>/master/<id>
  std::string node;  // <node_id>_<id>
  const char *name;  // Anzeigename des Geräts
  const char *model; // T2000 / N4000
  mutable size_t index = 0;  // laufende Nachricht (AdapterDiscoveryConfig::in_part)
};

Json device_block(const Ctx &c) {
  Json dev;
  dev.arr("identifiers", {c.node});
  dev.s("name", c.name).s("manufacturer", "Thetford").s("model", c.model).s("sw_version", ThetfordFridge::kVersion);
  dev.s("via_device", c.cfg.node_id);
  return dev;
}

// Gemeinsame Felder. with_device_availability == false: nur die Verfügbarkeit des Adapters (Entität "Online", Fehlertext, Busfehler).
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
            bool diagnostic, bool device_availability = true) {
  Json j = base(c, object, name, device_availability);
  j.s("value_template", tmpl);
  if (dev_class != nullptr)
    j.s("device_class", dev_class);
  if (diagnostic)
    j.s("entity_category", "diagnostic");
  push(c, out, "binary_sensor", object, j);
}

void sw(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *object, const char *name, const char *path) {
  Json j = base(c, object, name, true);
  j.s("value_template", onoff(path)).s("command_topic", c.root + "/" + object + "/set");
  j.s("payload_on", "ON").s("payload_off", "OFF").s("state_on", "ON").s("state_off", "OFF");
  push(c, out, "switch", object, j);
}

void select(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *object, const char *name, const char *path, const std::vector<std::string> &options) {
  Json j = base(c, object, name, true);
  j.s("value_template", std::string("{{ ") + path + " }}").s("command_topic", c.root + "/" + object + "/set");
  j.arr("options", options);
  push(c, out, "select", object, j);
}

void voltage(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *object, const char *name, const char *path) {
  Json j = base(c, object, name, true);
  j.s("value_template", std::string("{{ ") + path + " }}").s("device_class", "voltage").s("unit_of_measurement", "V").s("state_class", "measurement");
  push(c, out, "sensor", object, j);
}

void discovery(thetford::Variant v, const char *id, const char *name, const char *model, const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
  const Ctx c{cfg, id, cfg.base_topic + "/master/" + id, cfg.node_id + "_" + id, name, model};
  const thetford::Caps caps = thetford::caps(v);

  sw(c, out, "power", "Power", "value_json.status.power_on");
  sw(c, out, "night", "Night mode", "value_json.status.night");
  select(c, out, "fridge_level", "Fridge level", "value_json.status.fridge_level", {"1", "2", "3", "4", "5"});
  select(c, out, "freezer_level", "Freezer level", "value_json.status.freezer_level", {"1", "2", "3", "4", "5"});
  if (caps.mode_select)
    select(c, out, "mode", "Mode", "value_json.status.mode", {"off", "auto", "gas", "dc12", "ac230"});
  voltage(c, out, "dc_voltage", "DC voltage", "value_json.status.dc_voltage");
  if (caps.ac_voltage)
    voltage(c, out, "ac_voltage", "AC voltage", "value_json.status.ac_voltage");
  if (caps.d_plus)
    binary(c, out, "d_plus", "D+ signal", onoff("value_json.status.d_plus"), nullptr, false);
  if (caps.door_heater)
    sw(c, out, "door_heater", "Door heater", "value_json.status.door_heater");
  binary(c, out, "online", "Online", "{{ 'ON' if value_json.diagnostics.alive == 'online' else 'OFF' }}", "connectivity", false, false);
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

}  // namespace

void thetford_t2000_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
  discovery(thetford::Variant::T2000, ThetfordFridge::kIdT2000, ThetfordFridge::kNameT2000, "T2000", cfg, out);
}

void thetford_n4000_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
  discovery(thetford::Variant::N4000, ThetfordFridge::kIdN4000, ThetfordFridge::kNameN4000, "N4000", cfg, out);
}

}  // namespace lin_bus_adapter
