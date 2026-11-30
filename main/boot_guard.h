// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Start-Schutz: zählt aufeinanderfolgende Fehlstarts (Neustart durch Absturz) und meldet nach einer einstellbaren Anzahl "Safe Mode".
// Im Safe Mode ignoriert der Start die gespeicherte Konfiguration und die gespeicherte Rolle (es gelten die Standardwerte);
// gelöscht wird nichts. Reine Logik ohne ESP-IDF (host-testbar), der Zähler liegt hinter BootStore (NVS).
//
// Ablauf:
//  * begin(): einmal früh beim Start. War der letzte Neustart ein Absturz, zählt der Zähler um 1 hoch, sonst wird er auf 0 gesetzt.
//    Erreicht der Zähler die Grenze, ist dies ein Safe-Mode-Start; der Zähler wird dann auf 0 gesetzt (der Safe Mode gilt nur für
//    diesen Start, stürzt auch er ab, zählt es von vorn).
//  * stable(): nach der Stabilitätszeit (LBA_BOOT_STABLE_S) aufrufen: der Start gilt als gelungen, der Zähler wird auf 0 gesetzt.
//  * Der Zähler wird nur geschrieben, wenn er sich ändert: im Normalbetrieb (Zähler 0) gibt es keinen einzigen Schreibzugriff.
//  * Grenze 0 = Funktion aus (der Zähler wird nicht angefasst).
#include <cstdint>

namespace lin_bus_adapter {

class BootStore {
 public:
  virtual ~BootStore() = default;
  virtual bool read_count(uint8_t *count) = 0;  // false = nicht vorhanden (gilt als 0)
  virtual bool write_count(uint8_t count) = 0;
};

class BootGuard {
 public:
  BootGuard(BootStore *store, int limit) : store_(store), limit_(limit) {}

  // crash = der letzte Neustart war ein Absturz (Panic, Watchdog, Brownout). Rückgabe true = Safe Mode.
  bool begin(bool crash);
  void stable();

  bool safe_mode() const { return safe_; }
  int count() const { return count_; }  // Wert nach begin(), bevor ein Safe-Mode-Start ihn zurücksetzt: so viele Fehlstarts in Folge
  int limit() const { return limit_; }

 private:
  void write_(uint8_t v);

  BootStore *store_;
  int limit_;
  bool safe_{false};
  int count_{0};
  uint8_t stored_{0};  // Stand im Speicher (damit nur bei Änderung geschrieben wird)
};

}  // namespace lin_bus_adapter
