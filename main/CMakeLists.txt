idf_component_register(
    SRCS "main.cpp" "wifi.cpp" "mqtt_esp.cpp" "ota_update.cpp" "truma_bridge.cpp" "truma_bridge_discovery.cpp" "truma_rs485.cpp"
         "role.cpp" "console.cpp" "console_port.cpp" "debug_commands.cpp" "rs485.cpp" "rs485_port.cpp" "master_mqtt.cpp" "adapter_discovery.cpp" "adapter_identity.cpp" "ota_control.cpp" "update_mode.cpp"
         "config.cpp" "config_nvs.cpp" "config_apply.cpp" "config_commands.cpp" "net_control.cpp" "rs485_commands.cpp" "github_asset.cpp" "github_resolve.cpp" "clock_ctl.cpp"
         "pin_control.cpp" "pin_hw.cpp" "boot_guard.cpp" "boot_store_nvs.cpp"
         "master_registry.cpp" "master_devices.cpp" "dometic_fridge.cpp" "dometic_proto.cpp" "dometic_discovery.cpp" "alde_proto.cpp" "alde_bus.cpp" "alde_bus_mqtt.cpp" "alde_tap.cpp" "lin_edge.cpp" "lin_edge_port.cpp" "alde_ci.cpp" "alde_discovery.cpp" "thetford_proto.cpp" "thetford_fridge.cpp" "thetford_discovery.cpp" "dometic_absorber_proto.cpp" "dometic_absorber.cpp" "dometic_absorber_discovery.cpp" "master_commands.cpp"
         "slave_registry.cpp" "slave_devices.cpp" "slave_commands.cpp" "lin_observer.cpp" "lin_observer_port.cpp"
         "bt_types.cpp" "bt_registry.cpp" "bt_host.cpp" "bt_commands.cpp" "bt_devices.cpp" "gas_proto.cpp" "gas_sensor.cpp" "govee.cpp" "lc_proto.cpp" "truma_lc.cpp" "bt_nimble.cpp" "ruuvi.cpp" "ruuvi_proto.cpp" "tpms.cpp" "victron.cpp" "victron_proto.cpp" "tpms_proto.cpp" "bt_cooler.cpp" "bt_cooler_proto.cpp" "freshjet.cpp" "freshjet_proto.cpp" "discovery_memory.cpp" "discovery_memory_nvs.cpp"
    INCLUDE_DIRS "."
    REQUIRES truma_inetbox esphome_compat lin_master lin_slave lba_text esp_wifi esp_netif esp_event nvs_flash mqtt esp-tls esp_timer driver app_update esp_https_ota esp_http_client bt
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error)
target_compile_definitions(${COMPONENT_LIB} PRIVATE PROJECT_VER="${PROJECT_VER}")

# Firmware-Sprache im Build-Log sichtbar machen (ohne Overlay-Datei gilt die Kconfig-Vorgabe, siehe docs/LANGUAGE.md)
message(STATUS "Firmware language: ${CONFIG_LBA_LANGUAGE_CODE} (change: sdkconfig.defaults.<code> overlay or menuconfig, see docs/LANGUAGE.md)")
