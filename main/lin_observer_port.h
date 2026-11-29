#pragma once
// Observer ohne aktives Slave-Gerät: ein kleiner Task liest den (vorher eingerichteten) LIN-UART und meldet jedes Byte samt Zeitstempel an
// den Abgriff des Observers (lin_observer.h). Nur ESP-IDF; die Logik dahinter ist host-getestet.
#include <cstddef>
#include <cstdint>

namespace lin_bus_adapter {

using LinObserverTapFn = void (*)(void *ctx, const uint8_t *data, size_t len, uint32_t t_us);

// Startet den Lese-Task für den UART uart_num (Treiber muss installiert sein). false, wenn der Task nicht angelegt werden konnte.
bool lin_observer_rx_start(int uart_num, LinObserverTapFn tap, void *ctx);

}  // namespace lin_bus_adapter
