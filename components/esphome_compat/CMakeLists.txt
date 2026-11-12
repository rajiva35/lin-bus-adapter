idf_component_register(
    SRCS "src/component.cpp" "src/gpio_pin.cpp" "src/uart.cpp" "src/uart_component.cpp"
         "src/uart_component_esp_idf.cpp"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "include/esphome/components/uart"
    REQUIRES driver esp_timer log freertos soc
)
# Diese Makros erzeugt unter ESPHome der Build; LinBusListener_esp_idf.cpp prüft sie schon in Zeile 1.
target_compile_definitions(${COMPONENT_LIB} PUBLIC
    USE_ESP32=1 USE_ESP32_FRAMEWORK_ESP_IDF=1 USE_TIME=1 CUSTOM_ESPHOME_UART=1)
# Original-Code (ESPHome-Stil) nicht an -Werror scheitern lassen.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error)
