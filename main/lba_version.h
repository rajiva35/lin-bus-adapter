#pragma once
// Version des LIN-Bus-Adapters (Hardware-/Adapter-Version). Steht in Home Assistant als hw_version und in der Ausgabe von "status".
// Die Image-Version (PROJECT_VER aus CMakeLists.txt) steht dagegen auf MQTT unter <base>/info/version und als sw_version.
// Versionen der angeschlossenen Geräte stehen bei den Gerätekomponenten (Truma: TRUMA_INETBOX_VERSION in
// components/truma_inetbox/version.h, Topic <base>/slave/truma/info/version) und kommen mit weiteren Geräten dazu.
// Schema: MAJOR.MINOR.PATCH (SemVer). 0.x = noch an keiner Hardware bestätigt.

namespace lin_bus_adapter {

static constexpr const char *LBA_ADAPTER_VERSION = "1.0.0";

}  // namespace lin_bus_adapter
