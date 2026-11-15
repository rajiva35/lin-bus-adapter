# Herkunft von components/truma_inetbox

* Upstream: https://github.com/havanti/esphome-truma (Branch main), Dateien aus `components/truma_inetbox`
* Stand: wird von `./update-external.sh` beim nächsten Aktualisieren eingetragen (Datum, Commit)
* Aktualisieren: `./update-external.sh` im Projektordner (lädt, wendet die Patches an, schreibt erst dann)

## Eigene Änderungen (Patches)

* `patches/truma_observer_log.patch`: LinBusListener.cpp LinBusListener.h LinBusLog.h
  Observer-Modus (Sniffer) gibt mitgehörte LIN-Frames zur Laufzeit als INFO aus (unabhängig vom Compile-Time-Log-Level),
  `QUEUE_LOG_MSG` hat die Felder immer, Log-Queue 6 → 32 Plätze.

Die geänderten Stellen sind im Code mit `// LBA:` markiert. Alle anderen Dateien sind unverändert von Upstream.
Bei Konflikten beim Aktualisieren: Hinweise am Anfang von `update-external.sh`.
