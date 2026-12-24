// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Abstraktion der MQTT-Verbindung. Die Bridge (truma_bridge.*) kennt nur dieses Interface;
// die echte Implementierung (esp-mqtt) steht in mqtt_esp.cpp, im Host-Test ein Fake.
#include <string>

#include <cstddef>
#include <cstdint>

namespace lin_bus_adapter {

// Puffergrößen des esp-mqtt-Clients (mqtt_esp.cpp). Eingehend: nur kurze Befehle (alle Befehlsnutzlasten sind winzig; längere Nachrichten kommen
// fragmentiert an und werden verworfen). Ausgehend: muss die größte Discovery-Nachricht (Topic + Nutzlast, gemessen 1305 Byte beim Truma-Klima) plus
// Kopf aufnehmen; test_bridge prüft das gegen die tatsächlichen Nachrichten.
constexpr size_t kMqttInBufferBytes = 512;
constexpr size_t kMqttOutBufferBytes = 1536;
// Solange die Outbox des Clients (noch nicht bestätigte Nachrichten) größer ist, nimmt publish() nichts Neues an (false = später erneut, die Aufrufer
// behalten die Reihenfolge). Ohne diese Grenze stellt die Discovery nach dem Verbinden alle Nachrichten auf einmal in den Heap.
constexpr int kMqttOutboxLimitBytes = 2048;
// Unter diesem freien Heap nimmt publish() nichts mehr an (false = später erneut; nichts geht verloren, es wartet in den Warteschlangen der Aufrufer).
// Lieber ein Stau als der Absturz, wenn dem WLAN der Speicher für seine Puffer ausgeht (Meldung "wifi: m f null", danach abort()).
constexpr uint32_t kMqttMinFreeHeapBytes = 10240;
// QoS 0 wird nie gesendet: esp-mqtt versendet wartende QoS-0-Nachrichten nur eine je Durchlauf seines Tasks und wartet dazwischen bis zu 1 s auf Daten (es
// kommt keine Bestätigung zurück, die ihn weckt). Bei etwa 13 Nachrichten alle 10 s bildete sich eine Warteschlange von rund 20 s, überzählige Einträge löscht
// esp-mqtt nach 30 s ohne Meldung. QoS 1 wird vom Broker sofort bestätigt (etwa 25 ms je Nachricht). Alle Werte sind ohnehin retained.
constexpr int mqtt_effective_qos(int qos) { return qos <= 0 ? 1 : qos; }

// Empfänger der MQTT-Ereignisse (TrumaBridge im Slave-Betrieb, MasterMqtt im Master-Betrieb).
// Die Methoden werden aus dem MQTT-Task aufgerufen und dürfen nur Flags/Queues setzen (nicht selbst publizieren).
class MqttListener {
 public:
  virtual ~MqttListener() = default;
  virtual void on_mqtt_connected() = 0;
  virtual void on_mqtt_disconnected() = 0;
  virtual void on_mqtt_message(const std::string &topic, const std::string &payload, bool retained) = 0;
};

class MqttTransport {
 public:
  virtual ~MqttTransport() = default;
  virtual bool connected() const = 0;
  // Nicht blockierend. Rückgabe false = nicht angenommen (dann später erneut versuchen).
  virtual bool publish(const std::string &topic, const std::string &payload, int qos, bool retain) = 0;
  virtual bool subscribe(const std::string &topic, int qos) = 0;
  // Noch nicht bestätigte Bytes (Outbox); 0 = alles beim Broker.
  virtual int pending_bytes() const { return 0; }
  // false: eine Discovery-Löschung für dieses Topic würde nie gesendet, der Aufrufer braucht sie nicht aufzuheben.
  virtual bool removal_needed(const std::string &) { return true; }
  virtual bool published_before(const std::string &) { return true; }
};

}  // namespace lin_bus_adapter
