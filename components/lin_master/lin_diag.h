// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// LIN-Diagnose-Transportprotokoll aus Mastersicht (Frame 0x3C Anfrage, 0x3D Antwort, immer classic-Prüfsumme).
//   Single Frame:       NAD | 0x0L | Daten (L <= 6) | 0xFF-Füllung
//   First Frame:        NAD | 0x1H | LL | 5 Datenbytes             (Gesamtlänge H:LL bis 4095 Bytes)
//   Consecutive Frame:  NAD | 0x2N | 6 Datenbytes | 0xFF-Füllung   (N = Sequenznummer 1..15, dann 0..15)
// Der Nutzdatenblock beginnt mit der SID (bei Antworten mit der RSID, 0x7F = negative Antwort).
#include <cstdint>
#include <vector>

#include "lin_master.h"

namespace lin {

constexpr uint8_t kDiagMasterRequestId = 0x3C;
constexpr uint8_t kDiagSlaveResponseId = 0x3D;
constexpr size_t kDiagMaxPayload = 4095;

enum class DiagStatus : uint8_t {
  OK,
  TIMEOUT,         // keine (vollständige) Antwort innerhalb der Zeit
  BUS_ERROR,       // Echo/UART-Fehler beim Senden oder Empfangen
  PROTOCOL_ERROR,  // ungültiges PCI, falsche Sequenznummer, ungültige Länge
  TOO_LONG,        // Anfrage länger als 4095 Bytes
};
const char *diag_status_name(DiagStatus s);

struct DiagResult {
  DiagStatus status = DiagStatus::TIMEOUT;
  uint8_t nad = 0;                // NAD der Antwort
  std::vector<uint8_t> payload;   // SID/RSID + Daten
  uint32_t polls = 0;             // Anzahl gesendeter 0x3D-Header
};

// Baut die Anfrage-Frames (je 8 Bytes). Für Tests und für Aufrufer, die selbst senden wollen.
std::vector<std::vector<uint8_t>> diag_build_request(uint8_t nad, const std::vector<uint8_t> &payload);

// Sendet die Anfrage und liest die Antwort (einzeln oder mehrteilig). timeout_ms gilt je erwartetem Frame.
// nad = 0x7F (Broadcast) akzeptiert Antworten von jedem NAD.
DiagResult diag_transact(LinMaster &master, uint8_t nad, const std::vector<uint8_t> &request, uint32_t timeout_ms = 1000);

}  // namespace lin
