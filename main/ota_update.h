// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// OTA-Updater (läuft auf dem ESP, in der App). Es gibt ausschließlich Pull:
//   ota_start_url("https://…/lin_bus_adapter.bin")  -> lädt selbst, schreibt, prüft, startet neu
// Wer das Update auslöst (MQTT-Befehl, RS485-Kommando, …) ist Sache des Aufrufers; die Funktion darf aus jedem
// Task aufgerufen werden, sie kehrt sofort zurück. Der Download läuft in einem eigenen Task (Core 1, Priorität 3).
// Es läuft immer höchstens ein Update. Voraussetzung ist eine bestehende IP-Verbindung (WLAN).
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace lin_bus_adapter {

enum class OtaState {
  IDLE,       // kein Update aktiv; message "abgebrochen" nach einem Abbruch durch ota_cancel()
  RECEIVING,  // Download läuft, Daten werden in den inaktiven Slot geschrieben
  FINISHING,  // Image wird geprüft und der Boot-Slot umgeschaltet
  REBOOTING,  // erfolgreich, Neustart steht unmittelbar bevor
  FAILED      // letzter Versuch fehlgeschlagen (message nennt den Grund); neuer Versuch jederzeit möglich
};

struct OtaStatus {
  OtaState state{OtaState::IDLE};
  size_t bytes_done{0};
  size_t bytes_total{0};  // 0 = unbekannt
  std::string message;
};

// Gesundheitscheck für die Rollback-Bestätigung: true = Firmware läuft sauber.
using OtaHealthCheck = std::function<bool()>;
// Wird bei jedem Zustandswechsel und bei Fortschrittssprüngen (>= 5 %) aufgerufen, aus dem Task, der das Update
// gerade ausführt. Nicht blockieren. Beispiel: Status auf MQTT veröffentlichen.
using OtaStatusCallback = std::function<void(const OtaStatus &)>;

// Einmal beim Start aufrufen (nach dem Hochfahren des LIN-Stacks). Loggt die laufende Firmware. Ist das laufende
// Image "zu prüfen" (frisch per OTA eingespielt), wird nach LBA_OTA_VALIDATE_AFTER_S Sekunden health() geprüft:
// true -> Image endgültig gültig, false -> sofortiger Rollback auf den vorherigen Slot + Neustart.
void ota_init(OtaHealthCheck health);

void ota_set_status_callback(OtaStatusCallback cb);

OtaStatus ota_status();
bool ota_busy();

// Ein Update ist angenommen, der Download läuft noch nicht (Neustart in den Update-Modus bzw. Warten auf WLAN): Zustand RECEIVING, ota_busy() = true.
// cancel wird von ota_cancel() gerufen (false = zu spät). ota_clear_pending() vor dem eigentlichen Start.
void ota_set_pending(std::function<bool()> cancel);
void ota_clear_pending();
// Ergebnis des Updates vor dem Neustart wieder anzeigen (Zustand FAILED, message).
void ota_set_last_failure(const std::string &message);

// Lädt das Image per HTTPS (Zertifikatsprüfung über das CA-Bündel) und startet bei Erfolg neu.
// false = es läuft schon ein Update oder die URL ist ungültig. Das Ergebnis kommt über Status/Callback.
bool ota_start_url(const std::string &url);

// Wie ota_start_url(), aber die URL wird erst im Update-Task bestimmt (z. B. über die GitHub-API, siehe github_resolve.h). Der Resolver darf
// blockieren (Netzwerk), läuft im Update-Task und setzt bei Erfolg *url (https) oder bei Fehler *error. Schlägt er fehl, endet das Update
// mit FAILED und diesem Text. Ein Abbruch (ota_cancel) wirkt nach der Rückkehr des Resolvers.
using OtaUrlResolver = std::function<bool(std::string *url, std::string *error)>;
bool ota_start_resolver(OtaUrlResolver resolver);

// Fordert den Abbruch eines laufenden Updates an. Aus jedem Task aufrufbar, kehrt sofort zurück.
// true  = Abbruch ist angefordert (oder war es schon). Das Update endet dann mit state IDLE und message
//         "abgebrochen"; der aktive Slot und der Boot-Slot bleiben unberührt.
// false = es läuft kein Update, oder es ist zu spät: Sobald der Download vollständig ist und das Image geprüft und
//         der Boot-Slot umgeschaltet wird (state FINISHING), ist ein Abbruch nicht mehr möglich.
// Der Abbruch wirkt zwischen zwei Lesezyklen des Downloads, kann also bis zu einem HTTP-Timeout
// (LBA_OTA_HTTP_TIMEOUT_MS) dauern. Mit ota_busy() bzw. dem Status lässt sich das Ende abwarten.
bool ota_cancel();

// Kleinster freier Stack (Byte) des Update-Tasks seit seinem Start: im letzten oder laufenden Update, -1 = noch kein Update seit dem Start
// (oder gerade erst gestartet). Der Wert bleibt nach dem Ende des Tasks erhalten. Nur für "status".
int32_t ota_stack_free_min();

// Verwirft die laufende Firmware und startet den vorherigen Slot (falls vorhanden).
void ota_rollback_and_reboot();

}  // namespace lin_bus_adapter
