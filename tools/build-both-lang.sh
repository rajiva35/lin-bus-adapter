#!/bin/bash
# Baut beide Firmware-Sprachen (en + de) lokal, genau wie der Release-Workflow.
# Pro Sprache: sauberes sdkconfig, Sprach-Overlay per -DSDKCONFIG_DEFAULTS, idf.py build,
# dann OTA-Image und Gesamtimage (full) in dist/ erzeugen.
#
# Deine bestehende sdkconfig wird gesichert (weggeschoben nach sdkconfig.user.bak) und
# am Ende - egal ob Erfolg, Fehler oder Ctrl+C (Trap auf EXIT/INT/TERM) - wiederhergestellt.
# Die Quelldateien (sdkconfig.defaults, sdkconfig.defaults.<code>) bleiben unverändert.
#
# Voraussetzung: ESP-IDF ist geladen (. $IDF_PATH/export.sh) und idf.py auf dem PATH.
#
# Ausgabe:
#   dist/lin_bus_adapter-en.bin      (OTA-Image, Englisch)
#   dist/lin_bus_adapter-full-en.bin (Gesamtimage für USB-Flash @ 0x0, Englisch)
#   dist/lin_bus_adapter-de.bin      (OTA-Image, Deutsch)
#   dist/lin_bus_adapter-full-de.bin (Gesamtimage für USB-Flash @ 0x0, Deutsch)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST="$ROOT/dist"
LANGUAGES=(en de)
BACKUP="$ROOT/sdkconfig.user.bak"

# --- Sicherung der bestehenden sdkconfig ---
restore() {
    # Wird bei EXIT, INT und TERM aufgerufen. Stellt die originale sdkconfig wieder her.
    local exit_code=$?
    if [[ -f "$BACKUP" ]]; then
        mv -f "$BACKUP" "$ROOT/sdkconfig"
        echo ">>> sdkconfig aus Backup wiederhergestellt"
    fi
    if [[ $exit_code -ne 0 ]]; then
        echo ">>> Skript abgebrochen (Exit-Code $exit_code), sdkconfig wiederhergestellt"
    fi
    exit "$exit_code"
}
trap restore EXIT INT TERM

if [[ -f "$ROOT/sdkconfig" ]]; then
    # Falls noch ein Backup von einem früheren Absturz existiert: das ist die Waise,
    # aber sicherer ist es, das aktuelle sdkconfig zu sichern und zu warnen.
    if [[ -f "$BACKUP" ]]; then
        echo "WARNUNG: sdkconfig.user.bak existiert bereits (von einem abgebrochenen Lauf)."
        echo "         Bitte prüfe sie, bevor du fortfährst. Ich nehme die aktuelle sdkconfig."
    fi
    mv "$ROOT/sdkconfig" "$BACKUP"
    echo ">>> Bestehende sdkconfig gesichert (wird am Ende wiederhergestellt)"
fi

mkdir -p "$DIST"

for lang in "${LANGUAGES[@]}"; do
    echo "============================================================"
    echo "Baue Sprache: $lang"
    echo "============================================================"

    cd "$ROOT"

    OVERLAY="sdkconfig.defaults.$lang"
    if [[ ! -f "$OVERLAY" ]]; then
        echo "FEHL: $OVERLAY nicht gefunden" >&2
        exit 1
    fi

    # Altes sdkconfig der vorigen Sprache löschen, damit die Defaults neu angewendet werden.
    # (Das ist die generierte Datei, nicht deine gesicherte sdkconfig.user.bak.)
    rm -f sdkconfig

    echo ">>> idf.py build ($lang)"
    # Overlay per Kommandozeile einbinden -> Quelldateien bleiben unverändert.
    idf.py -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;$OVERLAY" build

    # Sprachcode im Build prüfen
    if ! grep -q "^CONFIG_LBA_LANGUAGE_CODE=\"$lang\"\$" sdkconfig; then
        echo "FEHL: Sprachcode im Build ist nicht '$lang'" >&2
        grep LBA_LANGUAGE sdkconfig || true
        exit 1
    fi

    echo ">>> Images erzeugen ($lang)"
    cp build/lin_bus_adapter.bin "$DIST/lin_bus_adapter-$lang.bin"

    # Gesamtimage: Bootloader, Partitionstabelle, otadata und App in einer Datei (flashen bei 0x0)
    # flash_args enthält Adressen, Dateien und Flash-Parameter (Pfade relativ zu build/).
    (cd build && esptool.py --chip esp32 merge_bin -o "../dist/lin_bus_adapter-full-$lang.bin" @flash_args)

    echo "Fertig $lang: $(ls -lh "$DIST/lin_bus_adapter-$lang.bin" "$DIST/lin_bus_adapter-full-$lang.bin")"
done

echo "============================================================"
echo "Alle Sprachen gebaut. Dateien in $DIST:"
ls -lh "$DIST"
echo "============================================================"
# restore() läuft automatisch am Ende (EXIT-Trap) und stellt sdkconfig wieder her.
