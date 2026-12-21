# Herkunft von components/truma_inetbox

* Upstream: https://github.com/havanti/esphome-truma (Branch main), Dateien aus `components/truma_inetbox`
* Stand: 2026-12-21, Commit 178b25c1a7432b80b9bdb24e40eac025a76c121c
* Aktualisieren: `./tools/update-external.sh` im Projektordner (lädt, wendet die Patches an, schreibt erst dann)

## Eigene Änderungen (Patches)

Keine. Alle Upstream-Dateien in diesem Ordner sind unverändert (es gibt keinen Ordner `patches/`).
Der Observer liegt außerhalb des Kerns: UART-Shim `components/esphome_compat` (Byte-Abgriff), `components/lin_slave`, `main/lin_observer.*`.
Bei Konflikten beim Aktualisieren: Hinweise am Anfang von `tools/update-external.sh`.
