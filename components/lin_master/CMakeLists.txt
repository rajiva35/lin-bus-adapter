# LIN-Master (Break-Erzeugung, Frames senden/empfangen, Diagnose-Transport, Break-Testwerkzeug).
# Eigenständige Komponente ohne Abhängigkeit zu esphome_compat/truma_inetbox, damit sie auf einem anderen
# ESP32-Projekt wiederverwendbar ist. Konfiguration: Kconfig dieser Komponente.
idf_component_register(
    SRCS "lin_break.cpp" "lin_master.cpp" "lin_diag.cpp" "lin_break_tester.cpp" "lin_scheduled.cpp" "lin_scheduler.cpp"
    INCLUDE_DIRS "."
    REQUIRES driver esp_timer freertos log lba_text
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error)
