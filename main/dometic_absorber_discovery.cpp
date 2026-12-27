// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

// Home-Assistant-Discovery des Dometic-Absorberkühlschranks dom_rm10: ein Gerät (via_device = der Adapter) mit 9 Entitäten, alle nur lesend
// (Version 1 hat keine Befehle). Alle Werte kommen aus einem retained JSON (<base>/master/dom_rm10/state).
// Power, Mode, Active source (Diagnose), Level, Door, Error code (Diagnose), Error, Online, LIN bus fault (Diagnose).
#include "dometic_absorber.h"
#include "json.h"

namespace lin_bus_adapter {

namespace {

struct Ctx {
  const AdapterDiscoveryConfig &cfg;
  std::string root;  // <base>/master/dom_rm10
  std::string node;  // <node_id>_dom_rm10
  mutable size_t index = 0;  // laufende Nachricht (AdapterDiscoveryConfig::in_part)
};

Json device_block(const Ctx &c) {
  Json dev;
  dev.arr("identifiers", {c.node});
  dev.s("name", DometicAbsorber::kName).s("manufacturer", "Dometic").s("model", "RM 10").s("sw_version", DometicAbsorber::kVersion);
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
            bool device_availability = true) {
  Json j = base(c, object, name, device_availability);
  j.s("value_template", tmpl);
  if (dev_class != nullptr)
    j.s("device_class", dev_class);
  push(c, out, "binary_sensor", object, j);
}

void text_sensor(const Ctx &c, std::vector<DiscoveryMessage> *out, const char *object, const char *name, const char *path, bool diagnostic,
                 bool device_availability = true) {
  Json j = base(c, object, name, device_availability);
  j.s("value_template", std::string("{{ ") + path + " }}");
  if (diagnostic)
    j.s("entity_category", "diagnostic");
  push(c, out, "sensor", object, j);
}

}  // namespace

void dometic_rm10_discovery(const AdapterDiscoveryConfig &cfg, std::vector<DiscoveryMessage> *out) {
  const Ctx c{cfg, cfg.base_topic + "/master/" + DometicAbsorber::kId, cfg.node_id + "_" + DometicAbsorber::kId};

  binary(c, out, "power", "Power", onoff("value_json.status.power_on"), "power");
  text_sensor(c, out, "mode", "Mode", "value_json.status.mode", false);
  text_sensor(c, out, "active_source", "Active source", "value_json.status.active_source", true);
  text_sensor(c, out, "level", "Level", "value_json.status.level", false);
  binary(c, out, "door", "Door", onoff("value_json.status.door_open"), "door");
  text_sensor(c, out, "error_code", "Error code", "value_json.diagnostics.error_code", true);
  text_sensor(c, out, "error", "Error", "value_json.diagnostics.error", false, false);  // nur vom Adapter abhängig: zeigt auch bei offline den Text "No response from fridge"
  binary(c, out, "online", "Online", "{{ 'ON' if value_json.diagnostics.alive == 'online' else 'OFF' }}", "connectivity", false);
  {  // Busfehler (Diagnose): eigenes Topic, unabhängig vom Gerätestatus; der globale Wert steht am Adapter (<base>/lin/bus_fault)
    Json j = base(c, "bus_fault", "LIN bus fault", false, "lin/bus_fault");
    j.s("payload_on", "ON").s("payload_off", "OFF").s("device_class", "problem").s("entity_category", "diagnostic");
    push(c, out, "binary_sensor", "bus_fault", j);
  }
}

}  // namespace lin_bus_adapter
