# LIN-Bus-Kern und Truma-Anwendungsschicht: UNVERÄNDERT aus dem ESPHome-Projekt übernommen.
idf_component_register(
    SRCS "LinBusListener.cpp" "LinBusListener_esp_idf.cpp" "LinBusProtocol.cpp" "TrumaiNetBoxApp.cpp"
         "TrumaiNetBoxAppAirconAuto.cpp" "TrumaiNetBoxAppAirconManual.cpp" "TrumaiNetBoxAppClock.cpp"
         "TrumaiNetBoxAppConfig.cpp" "TrumaiNetBoxAppHeater.cpp" "TrumaiNetBoxAppTimer.cpp" "helpers.cpp"
    INCLUDE_DIRS "."
    REQUIRES esphome_compat driver soc freertos esp_timer log
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error)
