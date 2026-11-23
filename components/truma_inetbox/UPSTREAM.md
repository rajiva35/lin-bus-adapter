# Herkunft von components/truma_inetbox

* Upstream: https://github.com/havanti/esphome-truma (Branch main), Dateien aus `components/truma_inetbox`
* Stand: 2026-11-23, Commit 4d74a779af3af8f18c38b4e8b3b74d005211a88c
* Aktualisieren: `./tools/update-external.sh` im Projektordner (lädt, wendet die Patches an, schreibt erst dann)

## Eigene Änderungen (Patches)

* `patches/truma_observer_log.patch`: LinBusListener.cpp LinBusListener.h LinBusLog.h 

Die geänderten Stellen sind im Code mit `// LBA:` markiert. Alle anderen Dateien sind unverändert von Upstream.
Bei Konflikten beim Aktualisieren: Hinweise am Anfang von `tools/update-external.sh`.
