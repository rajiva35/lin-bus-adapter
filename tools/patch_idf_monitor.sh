#!/usr/bin/env bash
# =============================================================================
# Patch für esp-idf's idf_monitor.py:
# Erhöht den write_timeout für die interaktive serielle Konsole.
#
# Problem: Die ESP-IDF Extension nutzt idf_monitor.py im Hintergrund.
# Dort ist serial_instance.write_timeout hart auf 0.3 Sekunden gesetzt.
# Wenn du in der Monitor-Konsole Befehle eintippst und der ESP32 nicht
# schnell genug antwortet, wirft pyserial eine SerialTimeoutException und
# du siehst die Warnung:
#   "Writing to serial is timing out. Please make sure that your application
#    supports an interactive console ..."
#
# Lösung: Dieser Patch ersetzt den Wert (egal ob 0.3, 5.0 oder sonst was)
# durch den angegebenen Wert (Default: 5.0 s).
# =============================================================================

set -euo pipefail

# --- Konfiguration -----------------------------------------------------------
NEW_TIMEOUT="${1:-5.0}"  # Standard: 5.0 Sekunden

# Hilfsfunktion: Prüft und patcht eine Datei
patch_if_needed() {
    local filepath="$1"
    if [ ! -f "$filepath" ]; then
        echo "⊘ Datei nicht gefunden: $filepath – übersprungen"
        return 1
    fi

    # Prüfen, ob die Zeile überhaupt existiert (egal mit welchem Wert)
    if grep -q "serial_instance.write_timeout\s*=" "$filepath"; then
        # Aktuellen Wert auslesen
        local current
        current=$(grep "serial_instance.write_timeout\s*=" "$filepath" | head -1 | sed -E 's/.*serial_instance.write_timeout\s*=\s*([0-9.]+).*/\1/')

        if [ "$current" = "$NEW_TIMEOUT" ]; then
            echo "⏭️   Bereits auf ${NEW_TIMEOUT} s gesetzt: $filepath"
            return 0
        fi

        # Backup erstellen, falls noch nicht vorhanden
        local backup="${filepath}.backup_write_timeout"
        if [ ! -f "$backup" ]; then
            cp "$filepath" "$backup"
            echo "💾 Backup erstellt: $backup"
        fi

        # Ersetzen: egal welcher Wert aktuell drinsteht
        sed -i -E "s/(serial_instance.write_timeout\s*=\s*)[0-9.]+/\1${NEW_TIMEOUT}/" "$filepath"
        echo "✅ Geändert: $filepath (war ${current} s, jetzt ${NEW_TIMEOUT} s)"
        return 0
    else
        echo "⚠️   Zeile 'serial_instance.write_timeout =' nicht gefunden in: $filepath"
        return 1
    fi
}

# Ermittelt das .espressif-Stammverzeichnis ausgehend von einem Pfad
find_espressif_root() {
    local p="$1"
    while [ "$p" != "/" ] && [ -n "$p" ]; do
        if [ "$(basename "$p")" = "espressif" ]; then
            echo "$p"
            return 0
        fi
        p="$(dirname "$p")"
    done
    return 1
}

# --- Kandidaten-Stammverzeichnisse sammeln -----------------------------------
ROOTS=()

for var in ESP_IDF_PATH IDF_PATH; do
    val="${!var:-}"
    [ -n "$val" ] || continue
    echo "📁 $var gesetzt: $val"
    if [ -d "$val" ]; then
        if root="$(find_espressif_root "$val")"; then
            echo "   → Stammverzeichnis der Installation: $root"
            ROOTS+=("$root")
        else
            ROOTS+=("$(dirname "$val")")
        fi
    else
        echo "   ⚠️  Pfad existiert nicht – ignoriert"
    fi
done

# Standard-Orte des aktuellen Nutzers
if [ -n "${HOME:-}" ] && [ -d "$HOME/.espressif" ]; then
    ROOTS+=("$HOME/.espressif")
fi

# Duplikate entfernen
UNIQUE_ROOTS=()
for r in "${ROOTS[@]}"; do
    [ -d "$r" ] || continue
    dupe=0
    for u in "${UNIQUE_ROOTS[@]:-}"; do
        [ "$u" = "$r" ] && dupe=1 && break
    done
    [ "$dupe" -eq 0 ] && UNIQUE_ROOTS+=("$r")
done

if [ ${#UNIQUE_ROOTS[@]} -eq 0 ]; then
    echo "❌ Kein ESP-IDF-Installationsverzeichnis gefunden."
    echo "   Setze IDF_PATH oder ESP_IDF_PATH auf dein ESP-IDF."
    exit 1
fi

# --- Alle idf_monitor.py-Dateien im Python-Paket finden ---------------------
FOUND_FILES=()
for root in "${UNIQUE_ROOTS[@]}"; do
    echo "🔍 Durchsuche: $root"
    while IFS= read -r f; do
        [ -n "$f" ] && FOUND_FILES+=("$f")
    done < <(find "$root" -type f -path "*/site-packages/esp_idf_monitor/idf_monitor.py" 2>/dev/null)
done

if [ ${#FOUND_FILES[@]} -eq 0 ]; then
    echo "❌ Keine idf_monitor.py in den Python-Umgebungen gefunden."
    echo "   Durchsuchte Verzeichnisse: ${UNIQUE_ROOTS[*]}"
    echo "   Erwartet: …/site-packages/esp_idf_monitor/idf_monitor.py"
    exit 1
fi

# --- Patch anwenden ----------------------------------------------------------
echo ""
echo "========================================"
echo "Starte Patch für ${#FOUND_FILES[@]} Datei(en)…"
echo "========================================"

for filepath in "${FOUND_FILES[@]}"; do
    patch_if_needed "$filepath" || true
done

echo ""
echo "🔚 Fertig."
echo "   Monitor neu starten (VSCode: ESP-IDF → Monitor neu starten), damit die Änderung wirksam wird."
echo "   Original wiederherstellen: cp <datei>.backup_write_timeout <datei>"