#!/bin/bash
# update-external.sh
# Lädt Dateien aus dem GitHub-Repository "havanti/esphome-truma" herunter
# und aktualisiert lokale Kopien im lin_bus_adapter/components/truma_inetbox.
# Nach dem Download werden git status und git diff ausgeführt.

set -e

# Skript-Verzeichnis relativ zum Projekt-Root auflösen
PROJECT_DIR="$(cd "$(dirname "$0")" && pwd)"
COMPONENT_DIR="components/truma_inetbox"
GITHUB_REPO="havanti/esphome-truma"
GITHUB_DIR="components/truma_inetbox"
BRANCH="main"

# Liste der Dateien, die heruntergeladen werden sollen (Bei Bedarf erweitern)
FILES=(
    "helpers.cpp"
    "helpers.h"
    "LinBusListener.cpp"
    "LinBusListener_esp_idf.cpp"
    "LinBusListener.h"
    "LinBusLog.h"
    "LinBusProtocol.cpp"
    "LinBusProtocol.h"
    "TrumaEnums.h"
    "TrumaiNetBoxAppAirconAuto.cpp"
    "TrumaiNetBoxAppAirconAuto.h"
    "TrumaiNetBoxAppAirconManual.cpp"
    "TrumaiNetBoxAppAirconManual.h"
    "TrumaiNetBoxAppClock.cpp"
    "TrumaiNetBoxAppClock.h"
    "TrumaiNetBoxAppConfig.cpp"
    "TrumaiNetBoxAppConfig.h"
    "TrumaiNetBoxApp.cpp"
    "TrumaiNetBoxApp.h"
    "TrumaiNetBoxAppHeater.cpp"
    "TrumaiNetBoxAppHeater.h"
    "TrumaiNetBoxAppTimer.cpp"
    "TrumaiNetBoxAppTimer.h"
    "TrumaStatusFrameBuilder.h"
    "TrumaStausFrameResponseStorage.h"
    "TrumaStausFrameStorage.h"
    "TrumaStructs.h"
    "version.h"
)

echo "=== update-external.sh start ==="
echo "Repository: $GITHUB_REPO (Branch: $BRANCH)"
echo "Zielverzeichnis: $COMPONENT_DIR"
echo ""

# Funktion zum Herunterladen einer Datei
download_file() {
    local filename=$1
    local url="https://raw.githubusercontent.com/$GITHUB_REPO/$BRANCH/$GITHUB_DIR/$filename"
    local target="$PROJECT_DIR/$COMPONENT_DIR/$filename"

    echo "Lade herunter: $filename"
    if curl -fL "$url" -o "$target"; then
        echo "  ✓ $filename heruntergeladen/überschrieben"
    else
        echo "  ❌ Fehler beim Herunterladen von $filename (URL: $url)"
        echo "  ! Behalte lokale Version bei."
    fi
}

# Prüfen, ob Git-Repository existiert
if ! git -C "$PROJECT_DIR" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    echo "Achtung: Kein Git-Repository in $PROJECT_DIR gefunden – Git-Checks werden übersprungen."
    SKIP_GIT=1
else
    SKIP_GIT=0
fi

# Alle Dateien herunterladen
for f in "${FILES[@]}"; do
    download_file "$f"
done

echo ""
if [ $SKIP_GIT -eq 0 ]; then
    echo "=== Heruntergeladen. Führe Git-Checks aus ==="
    echo ""

    # Git Status anzeigen
    echo "--- git status ---"
    git -C "$PROJECT_DIR" status "$COMPONENT_DIR"

    # Git Diff anzeigen (nur wenn Dateien geändert wurden)
    echo ""
    echo "--- git diff ---"
    git -C "$PROJECT_DIR" diff "$COMPONENT_DIR"
else
    echo "=== Heruntergeladen. Git-Checks übersprungen. ==="
fi

echo ""
echo "=== update-external.sh fertig ==="