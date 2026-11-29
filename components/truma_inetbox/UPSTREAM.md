# Herkunft von components/truma_inetbox

* Upstream: https://github.com/havanti/esphome-truma (Branch main), Dateien aus `components/truma_inetbox`
* Stand: wird von `./update-external.sh` beim nächsten Aktualisieren eingetragen (Datum, Commit)
* Aktualisieren: `./update-external.sh` im Projektordner (lädt, wendet die Patches an, schreibt erst dann)

## Eigene Änderungen

Keine. Alle Dateien in diesem Ordner sind unverändert von Upstream (es gibt keinen Ordner `patches/` mehr). Der Observer (mitgelesene
LIN-Frames als INFO im Log) liegt außerhalb des Kerns: der UART-Shim `components/esphome_compat` reicht die gelesenen Bytes über einen
optionalen Abgriff weiter, `components/lin_slave` wertet sie aus und `main/lin_observer.*` gibt die Zeilen aus.
Bei Bedarf für künftige eigene Änderungen: Änderungen mit `// LBA:` markieren und `./update-external.sh --make-patch` ausführen, das legt
`patches/truma_observer_log.patch` an; `./update-external.sh` wendet vorhandene Patches beim Aktualisieren wieder an.
Bei Konflikten beim Aktualisieren: Hinweise am Anfang von `update-external.sh`.
