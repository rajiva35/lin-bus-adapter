# LIN-Slave-Seite ohne Senden: Frame-Parser (Bytes mit Zeitstempel -> Frames mit Prüfung), Ringpuffer für den Byte-Abgriff und Zeilenformat
# für den Observer. Eigenständige Komponente ohne Abhängigkeit zu esphome_compat/truma_inetbox, damit sie auf einem anderen ESP32-Projekt
# wiederverwendbar ist (Gegenstück zu lin_master).
idf_component_register(
    SRCS "lin_frame_parser.cpp" "lin_responder.cpp"
    INCLUDE_DIRS "."
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error)
