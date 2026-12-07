// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// Observer ohne aktives Slave-Gerät: ein kleiner Task liest den (vorher eingerichteten) LIN-UART und meldet jedes Byte samt Zeitstempel an
// den Abgriff des Observers (lin_observer.h). Nur ESP-IDF; die Logik dahinter ist host-getestet.
#include <cstddef>
#include <cstdint>

namespace lin {
class LinResponder;
}

namespace lin_bus_adapter {

using LinObserverTapFn = void (*)(void *ctx, const uint8_t *data, size_t len, uint32_t t_us);

// Startet den Lese-Task für den UART uart_num (Treiber muss installiert sein). false, wenn der Task nicht angelegt werden konnte.
bool lin_observer_rx_start(int uart_num, LinObserverTapFn tap, void *ctx);

// Wie lin_observer_rx_start, aber der Task antwortet zusätzlich als Debug-Slave: jedes Byte geht zuerst an den Abgriff (der Observer sieht den ganzen Bus
// samt eigener Antwort), dann an resp->on_byte(); liefert es eine Antwort, wird sie sofort geschrieben (der Treiber hat keinen Sendepuffer, das Schreiben
// blockiert bis zum Ende) und resp->on_sent() gemeldet. Höhere Priorität als der reine Beobachter (die Antwort muss im LIN-Zeitfenster beginnen).
bool lin_responder_rx_start(int uart_num, LinObserverTapFn tap, void *ctx, lin::LinResponder *resp);

// Freier Stack des Lese-Tasks in Byte (kleinster Stand seit dem Start, uxTaskGetStackHighWaterMark), -1 wenn der Task nicht läuft.
// Liest nur den Stack-Wasserstand des Tasks (kein Suchen nach dem Namen, kein Anhalten des Schedulers).
int64_t lin_observer_rx_stack_free_min();

}  // namespace lin_bus_adapter
