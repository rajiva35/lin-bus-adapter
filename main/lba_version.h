#pragma once
// Version des LIN-Bus-Adapters (Firmware als Ganzes). Wird über MQTT als <base>/info/version veröffentlicht.
// Versionen der angeschlossenen Geräte stehen bei den Gerätekomponenten (Truma: TRUMA_INETBOX_VERSION in
// components/truma_inetbox/version.h, Topic <base>/truma/info/version) und kommen mit weiteren Geräten dazu.
// Schema: MAJOR.MINOR.PATCH (SemVer). 0.x = noch an keiner Hardware bestätigt.

namespace lin_bus_adapter {

static constexpr const char *LBA_ADAPTER_VERSION = "0.9.0";

}  // namespace lin_bus_adapter
