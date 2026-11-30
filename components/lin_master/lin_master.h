// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// LIN-Master: sendet Header (Break + Sync + PID), veröffentlicht Daten oder liest die Antwort eines Slaves.
// Alles zeitkritische (Break, Header-Bytes) läuft in einem Aufruf von execute(); Antworten werden mit Timeout gelesen.
// Wiederverwendbar: keine Abhängigkeit zu anderen Teilen dieses Projekts.
//
// Threading: execute() ist durch einen Mutex serialisiert und darf aus jedem Task aufgerufen werden. Über submit()
// eingereihte Aufträge und die Geräte (MasterDevice::next/on_done, Scheduler in lin_scheduler.cpp) werden im Master-Task abgearbeitet.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <utility>
#include <vector>

#include "esp_err.h"
#include "lin_break.h"

namespace lin {

// Kandidaten für unterstützte Master-Geräte (Analogie zu TRUMA_DEVICE auf der Slave-Seite). Neue Geräte:
// MasterDevice ableiten, hier einen Wert ergänzen und per LinMaster::add_device() anmelden.
enum class MASTER_DEVICE : uint8_t {
  NONE = 0x00,
  DEBUG = 0x01,  // reserviert: der Debugger (USB-Konsole) ruft execute() direkt auf und ist kein angemeldetes Gerät
  SCHEDULED = 0x02,  // zyklisch gesendeter Frame (ScheduledFrame: Break-Test)
  DEVICE = 0x03,     // Gerät der Registry (main/master_registry.*, z. B. Dometic-Kühlschrank)
};

enum class Checksum : uint8_t {
  AUTO,         // Diagnose-IDs 60..63: classic, sonst Standard aus der Konfiguration
  CLASSIC,      // LIN 1.x: nur Datenbytes
  ENHANCED,     // LIN 2.x nach Spezifikation: PID MIT Paritätsbits (Standard des Masters)
  ENHANCED_NP,  // PID OHNE Paritätsbits (Sonderfall, nur für Experimente; kein Gerät des Masters bekannt, das es braucht)
};
const char *checksum_name(Checksum c);

enum class ReqType : uint8_t {
  HEADER_ONLY,  // nur Header senden, nicht auf eine Antwort warten (Timing-Messung)
  PUBLISH,      // Master sendet Daten (Header + Daten + Prüfsumme)
  SUBSCRIBE,    // Master sendet Header, ein Slave antwortet
};

enum class Status : uint8_t {
  OK,
  TIMEOUT,      // keine (vollständige) Antwort innerhalb der Zeit
  CHECKSUM,     // Antwort empfangen, Prüfsumme falsch
  ECHO_ERROR,   // eigenes Signal kam nicht (korrekt) zurück: Kollision, Kurzschluss oder kein Echo-Hardware
  INVALID,      // ungültiger Auftrag
  UART_ERROR,
};
const char *status_name(Status s);

constexpr uint8_t kMaxRawBytes = 64;  // Rohmodus (Request::raw_max): so viele Bytes höchstens

struct Request {
  uint8_t id = 0;                    // Frame-ID 0..63 (ohne Parität)
  ReqType type = ReqType::HEADER_ONLY;
  Checksum checksum = Checksum::AUTO;
  uint8_t len = 0;                   // PUBLISH: 1..8 Datenbytes; SUBSCRIBE: erwartete Datenbytes 1..8, 0 = automatisch
  uint8_t data[8] = {};
  uint32_t timeout_ms = 0;           // 0 = automatisch (Faktor x nominale Antwortzeit + Reserve)
  uint8_t raw_max = 0;               // nur SUBSCRIBE: > 0 = Rohmodus. Alle Bytes nach dem Header bis zur Stille lesen (höchstens raw_max, bis kMaxRawBytes),
                                     // keine Längen- und Prüfsummenauswertung (Debugging/Reverse Engineering). Status OK, wenn mindestens ein Byte kam, sonst TIMEOUT
};

struct Result {
  Status status = Status::INVALID;
  uint8_t id = 0;
  uint8_t pid = 0;                   // geschützte ID (mit Parität)
  ReqType type = ReqType::HEADER_ONLY;
  Checksum checksum_used = Checksum::AUTO;  // bei SUBSCRIBE: Variante, die gepasst hat
  uint8_t len = 0;                   // Datenbytes
  uint8_t data[8] = {};
  uint8_t checksum_rx = 0;           // SUBSCRIBE: empfangene Prüfsumme
  uint8_t checksum_calc = 0;         // berechnete Prüfsumme (bei Fehler: die erwartete)
  uint8_t raw[kMaxRawBytes] = {};    // alle Bytes der Antwortphase, auch bei Fehlern (im Rohmodus bis kMaxRawBytes)
  uint8_t raw_len = 0;
  int8_t rx_level = -1;              // nur bei ECHO_ERROR: Pegel am RX-Pin beim Fehler (0 = low, 1 = high, -1 = nicht erfasst); low ohne Echo = Bus dauerhaft dominant?
  uint32_t duration_us = 0;
};

struct Stats {
  uint32_t ok = 0, timeout = 0, checksum = 0, echo = 0, invalid = 0;
};

struct MasterConfig {
  int uart_num = 2;
  int tx_pin = 17;
  int rx_pin = 16;
  uint32_t baud = 9600;                           // Standardwert der Struktur; die Kconfig setzt 19200 (CI-Bus-Geräte)
  uint8_t stop_bits = 2;                          // Standardwert der Struktur; die Kconfig setzt 1 (8N1, CI-Bus-Geräte)
  BreakConfig brk;                                // uart_num/baud/stop_bits werden aus dieser Struktur übernommen
  Checksum default_checksum = Checksum::ENHANCED;
  bool tx_echo = true;                            // TX wird auf RX zurückgelesen
  float response_factor = 1.4f;
  uint32_t frame_gap_ms = 0;                      // 0 = automatisch (Frame-Maximalzeit)

  // Werte aus der Kconfig dieser Komponente (bzw. Standardwerte, wenn nicht gesetzt).
  static MasterConfig from_kconfig();
};

uint8_t protected_id(uint8_t id);                 // ID + Paritätsbits (P0 Bit 6, P1 Bit 7)
// LIN-Prüfsumme: Summe mit Übertrag, invertiert. seed = 0 (classic) oder PID (enhanced).
uint8_t checksum_with_seed(const uint8_t *data, size_t n, uint8_t seed);

// Zeitrechnung (µs). len = Datenbytes, 0 zählt als 8.
uint32_t frame_nominal_us(const MasterConfig &c, uint8_t len);
uint32_t frame_max_us(const MasterConfig &c, uint8_t len);
uint32_t response_timeout_ms(const MasterConfig &c, uint8_t len);

// Ein Schritt einer Sequenz: ein Auftrag und die Pause davor (beim ersten Schritt ohne Wirkung).
struct SequenceStep {
  Request rq;
  uint32_t wait_before_ms = 0;
};
constexpr size_t kMaxSequenceSteps = 8;

// Was ein Gerät als Nächstes auf dem Bus will: eine Sequenz aus 1..kMaxSequenceSteps Schritten (läuft in EINEM Bus-Auftrag, ohne fremden
// Verkehr dazwischen), die Priorität (0 = höchste) und den Zeitpunkt, zu dem sie fällig war (für die Verspätungsanzeige).
// Das Interface ist bewusst klein: weitere Felder (Frist, geschätzte Busdauer) lassen sich später ergänzen, ohne die Geräte umzuschreiben.
struct Slot {
  SequenceStep steps[kMaxSequenceSteps];
  uint8_t count = 0;
  uint8_t priority = 128;
  uint32_t due_ms = 0;

  static Slot single(const Request &rq, uint8_t priority, uint32_t due_ms) {
    Slot s;
    s.steps[0].rq = rq;
    s.count = 1;
    s.priority = priority;
    s.due_ms = due_ms;
    return s;
  }
};

// Zähler je Gerät (Scheduler). Verspätung = Start der Sequenz minus Fälligkeit; Busdauer = gemessene Dauer der ganzen Sequenz.
struct DeviceStats {
  uint32_t executed = 0;    // ausgeführte Sequenzen
  uint32_t failed = 0;      // davon mit mindestens einem Schritt ungleich OK
  uint32_t max_late_ms = 0;
  uint32_t last_late_ms = 0;
  uint32_t max_bus_ms = 0;
  uint32_t interval_ms = 0; // Länge des Zeitraums, für den die Zähler oben gelten (seit dem letzten Zurücksetzen); nur beim Lesen gefüllt
};

// Gerät am Master. Der Master-Task fragt alle angemeldeten Geräte regelmäßig mit next(); ein Gerät blockiert nie selbst auf dem Bus.
class LinMaster;
class MasterDevice {
 public:
  virtual ~MasterDevice() = default;
  virtual MASTER_DEVICE type() const = 0;
  virtual const char *name() const = 0;
  // Will das Gerät jetzt auf den Bus? true + *out gefüllt (Priorität, Fälligkeit). Muss idempotent sein: ohne dazwischenliegendes on_done()
  // liefert ein erneuter Aufruf dieselbe Sequenz. Läuft im Master-Task, nur kurze Aktionen, nicht blockieren.
  virtual bool next(uint32_t now_ms, Slot *out) { (void) now_ms; (void) out; return false; }
  // Nach der Ausführung der Sequenz, die next() geliefert hat (im Master-Task, ohne gehaltene Sperre des Masters). results[0..n) in Schrittreihenfolge.
  virtual void on_done(const Slot &slot, const Result *results, size_t n, uint32_t now_ms) {
    (void) slot; (void) results; (void) n; (void) now_ms;
  }
  // Busfehler dieses Geräts: gesetzt, wenn eine Sequenz mit einem Busfehler endete (LinMaster::is_bus_fault), gelöscht durch die nächste vollständig
  // erfolgreiche Sequenz DESSELBEN Geräts. Von jedem Thread lesbar. Nur Geräte vom Typ DEVICE führen das Flag (nicht der Break-Test).
  bool bus_fault() const { return bus_fault_.load(std::memory_order_relaxed); }

 private:
  friend class LinMaster;
  std::atomic<bool> bus_fault_{false};
};

// Auswahl des Scheduler: Unter allen bereiten Kandidaten gewinnt die kleinste Priorität; bei Gleichstand der Kandidat, der ab rr_start
// (reihum) als Erster kommt. -1 = keiner bereit. Reine Logik, host-testbar.
struct Candidate {
  bool ready = false;
  uint8_t priority = 128;
};
int pick_candidate(const Candidate *c, size_t n, size_t rr_start);

using ResultCallback = std::function<void(const Result &)>;
using TraceCallback = std::function<void(const Request &, const Result &)>;

class LinMaster {
 public:
  explicit LinMaster(const MasterConfig &cfg = MasterConfig::from_kconfig());

  // UART-Treiber installieren/entfernen (kein Event-Queue; Master liest synchron).
  esp_err_t setup();
  void teardown();

  // Führt einen Auftrag sofort aus (blockierend, thread-sicher).
  Result execute(const Request &rq);

  // Zwei Aufträge unmittelbar nacheinander, ohne dass dazwischen ein anderer Auftrag auf den Bus kommt (z. B. Daten senden,
  // wait_ms warten, Antwort-Frame lesen). Der zweite Auftrag läuft auch, wenn der erste fehlschlägt (so sieht man, ob das Gerät
  // trotzdem antwortet). Gibt beide Ergebnisse zurück.
  std::pair<Result, Result> execute_pair(const Request &first, uint32_t wait_ms, const Request &second);

  // Mehrere Aufträge unmittelbar nacheinander in EINEM Bus-Auftrag (der Mutex wird die ganze Zeit gehalten, kein anderer Verkehr dazwischen).
  // wait_before_ms = Pause vor diesem Schritt (beim ersten Schritt ohne Wirkung). Jeder Schritt läuft, auch wenn ein früherer fehlschlägt.
  // Typisch: Frame mit Flag senden, Pause, Frame ohne Flag senden, danach den Status lesen. Höchstens kMaxSequenceSteps Schritte.
  using SequenceStep = lin::SequenceStep;
  static constexpr size_t kMaxSequenceSteps = lin::kMaxSequenceSteps;
  std::vector<Result> execute_sequence(const std::vector<SequenceStep> &steps);

  // Baudrate und Stoppbits zur Laufzeit ändern (Break-Berechnung folgt). ESP_ERR_INVALID_ARG bei unzulässigen Werten.
  // Vor setup() wirkt die Änderung beim nächsten setup().
  esp_err_t set_line(uint32_t baud, uint8_t stop_bits);
  // Reiht einen Auftrag ein; Master-Task führt ihn aus. false = Queue voll.
  bool submit(const Request &rq, ResultCallback cb = nullptr);
  size_t run_pending();  // arbeitet die Queue synchron ab (vom Task und in Tests benutzt)
  // Name und Stack-Größe des Master-Tasks (start_task); der Konsolenbefehl "status" liest den freien Stack über den Namen.
  static constexpr const char *kTaskName = "lin_master";
  // 6144 statt 4096: am Gerät lag der Tiefstwert bei 1104 von 4096 Byte frei (73 % belegt, mit Kühlschrank-Gerät), die übrigen Tasks unter 50 %.
  static constexpr uint32_t kTaskStack = 6144;
  bool start_task(int core = 0, int priority = 24);

  // Geräte VOR start_task() anmelden: der Master-Task liest die Liste ohne Sperre.
  void add_device(MasterDevice *dev);
  const std::vector<MasterDevice *> &devices() const { return devices_; }

  // Scheduler (lin_scheduler.cpp): fragt alle Geräte mit next(), führt die Sequenz des Gewinners (Priorität, bei Gleichstand reihum) aus und
  // meldet das Ergebnis mit on_done(). Führt höchstens EINE Sequenz aus; Rückgabe: 1 = ausgeführt, 0 = nichts fällig. Läuft im Master-Task.
  size_t run_devices(uint32_t now_ms);
  // Dasselbe nur für dieses eine Gerät (auch wenn es nicht angemeldet ist, dann ohne Zähler). Für Tests und Sonderfälle.
  bool service(MasterDevice &dev, uint32_t now_ms);
  // Zähler eines angemeldeten Geräts (nach Name); false = unbekannt. reset = true: danach beginnen alle Zähler und der Zeitraum von vorn
  // (die Anzeige in "master list <id>" gilt so immer für das Intervall seit der letzten Anzeige und bleibt lesbar).
  bool device_stats(const char *name, DeviceStats *out, bool reset = false);

  // Globaler Busfehler (Fault-Pin, MQTT <base>/lin/bus_fault, RS485 CL): gesetzt, solange mindestens ein Gerät (MasterDevice::bus_fault) einen Fehler
  // meldet. Er geht erst aus, wenn kein Gerät mehr einen Fehler meldet.
  bool bus_fault() const { return fault_devices_.load(std::memory_order_relaxed) > 0; }
  // Zählt als Busfehler: TIMEOUT, CHECKSUM, ECHO_ERROR, UART_ERROR. Nicht: OK und INVALID (ungültiger Auftrag, der Bus wurde nicht berührt).
  static bool is_bus_fault(Status s) { return s == Status::TIMEOUT || s == Status::CHECKSUM || s == Status::ECHO_ERROR || s == Status::UART_ERROR; }

  // Lauscht listen_ms auf dem Bus und liefert die Zahl empfangener Bytes (>0: ein anderer Master/Störung aktiv).
  uint32_t probe_bus(uint32_t listen_ms);

  void set_trace(TraceCallback cb) { trace_ = std::move(cb); }
  bool trace_enabled() const { return static_cast<bool>(trace_); }  // für "lin status"
  MasterConfig &config() { return cfg_; }
  const MasterConfig &config() const { return cfg_; }
  BreakConfig &break_config() { return cfg_.brk; }
  Stats stats() const { return stats_; }
  void clear_stats();  // setzt die Zähler (ok, timeout, checksum, echo, invalid) auf 0; wartet ggf. auf den laufenden Frame
  bool is_up() const { return up_; }

 private:
  struct Job {
    Request rq;
    ResultCallback cb;
  };
  Result execute_locked(const Request &rq);  // exec_mutex_ muss gehalten werden
  void run_slot_(MasterDevice &dev, const Slot &slot, int stat_index, uint32_t now_ms);
  void update_fault_(MasterDevice &dev, const std::vector<Result> &res);
  Checksum resolve_checksum(const Request &rq) const;
  void wait_frame_gap();
  void finish(const Request &rq, Result &r, int64_t t0_us);
  static void task_entry(void *arg);

  MasterConfig cfg_;
  Stats stats_;
  TraceCallback trace_;
  std::atomic<int> fault_devices_{0};  // Anzahl der Geräte mit gesetztem Busfehler
  bool up_{false};
  int64_t next_allowed_us_{0};
  std::mutex exec_mutex_;
  std::mutex queue_mutex_;
  std::deque<Job> queue_;
  std::vector<MasterDevice *> devices_;
  std::vector<Slot> slot_buf_;           // je Gerät ein Platz für die Anfrage des aktuellen Durchlaufs (nur der Master-Task benutzt ihn)
  std::vector<Candidate> cand_buf_;
  size_t rr_{0};                         // Reihum-Start für Gleichstand
  mutable std::mutex dev_stats_mutex_;
  std::vector<DeviceStats> dev_stats_;   // je Gerät, gleiche Reihenfolge wie devices_
  std::vector<int64_t> dev_stats_start_us_;  // Beginn des aktuellen Zeitraums je Gerät
};

}  // namespace lin
