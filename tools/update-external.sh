#!/bin/bash
# update-external.sh
# Lädt Dateien aus dem GitHub-Repository "havanti/esphome-truma" herunter, wendet die eigenen Patches aus patches/*.patch an
# und aktualisiert erst danach die lokalen Kopien in components/truma_inetbox.
#
# Aufruf (aus dem Projekt-Hauptverzeichnis):
#   ./tools/update-external.sh                 aktualisieren (Standard)
#   ./tools/update-external.sh --check         nur prüfen: laden, Patches anwenden, anzeigen was sich ändern würde, nichts schreiben
#   ./tools/update-external.sh --make-patch    patches/truma_observer_log.patch neu erzeugen: Unterschied zwischen Upstream und den lokalen Dateien
#                                        (nur nötig, wenn im Kern wieder eigene Änderungen stehen; ohne Unterschied entsteht keine Datei)
#
# Stand: Der Kern ist unverändert von Upstream, es gibt keinen Ordner patches/ (der Observer liegt außerhalb des Kerns, siehe
# components/truma_inetbox/UPSTREAM.md). Der Ablauf unten behandelt das: ohne *.patch wird nichts angewendet.
#
# Ablauf: Alles wird zuerst in ein temporäres Verzeichnis geladen und dort gepatcht. Nur wenn alle Patches sauber passen, werden die
# Projektdateien überschrieben. Bei einem Konflikt bleibt das Projekt unverändert, und die frischen Upstream-Dateien liegen in
# .upstream-new/ zum manuellen Zusammenführen. Danach: ./tools/update-external.sh --make-patch
# Voraussetzung: git (für "git apply"), curl.

set -e

PROJECT_DIR="$(cd "$(dirname "$0")/.." && pwd)"   # Projektordner = Elternordner von tools/
COMPONENT_DIR="components/truma_inetbox"
PATCH_DIR="$PROJECT_DIR/patches"
PATCH_FILE="$PATCH_DIR/truma_observer_log.patch"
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

MODE=update
case "${1:-}" in
    ""|--update) MODE=update ;;
    --check) MODE=check ;;
    --make-patch) MODE=make-patch ;;
    *) echo "Aufruf: tools/update-external.sh [--check | --make-patch]"; exit 1 ;;
esac

command -v git  > /dev/null 2>&1 || { echo "Fehler: git wird für das Anwenden der Patches gebraucht."; exit 1; }
command -v curl > /dev/null 2>&1 || { echo "Fehler: curl wird zum Herunterladen gebraucht."; exit 1; }

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/upstream"

echo "=== update-external.sh start ($MODE) ==="
echo "Repository: $GITHUB_REPO (Branch: $BRANCH)"
echo "Zielverzeichnis: $COMPONENT_DIR"
echo ""

# --- 1. Upstream-Dateien laden (noch nichts im Projekt verändern) ---
FAILED=()
for f in "${FILES[@]}"; do
    url="https://raw.githubusercontent.com/$GITHUB_REPO/$BRANCH/$GITHUB_DIR/$f"
    echo "Lade herunter: $f"
    if curl -fsSL "$url" -o "$STAGE/upstream/$f"; then
        echo "  ✓ $f"
    else
        rm -f "$STAGE/upstream/$f"
        FAILED+=("$f")
        echo "  ❌ Fehler beim Herunterladen von $f (URL: $url)"
    fi
done
echo ""

# --- 2. Welche Dateien werden von Patches verändert? ---
PATCHED=()
if [ -d "$PATCH_DIR" ]; then
    for p in "$PATCH_DIR"/*.patch; do
        [ -f "$p" ] || continue
        while IFS= read -r line; do
            PATCHED+=("$line")
        done < <(sed -n 's#^+++ b/##p' "$p" | sed 's/[[:space:]].*//')
    done
fi

is_patched() { local x; for x in "${PATCHED[@]}"; do [ "$x" = "$1" ] && return 0; done; return 1; }

# Fehlgeschlagener Download einer gepatchten Datei = Abbruch (sonst passen Patch und Datei nicht zusammen)
for f in "${FAILED[@]}"; do
    if is_patched "$f" || [ "$MODE" = "make-patch" ]; then
        echo "Abbruch: $f konnte nicht geladen werden, das Projekt bleibt unverändert."
        exit 1
    fi
done
[ ${#FAILED[@]} -gt 0 ] && echo "Hinweis: nicht geladen, lokale Version bleibt: ${FAILED[*]}" && echo ""

# --- Modus: Patch aus dem Unterschied Upstream <-> lokale Dateien erzeugen ---
if [ "$MODE" = "make-patch" ]; then
    mkdir -p "$PATCH_DIR"
    {
        echo "# LBA: Aenderungen an den Truma-Quellen fuer den Observer (Sniffer), siehe components/truma_inetbox/UPSTREAM.md"
        echo "# Anwenden im Ordner components/truma_inetbox:  git apply -p1 -C1 --ignore-whitespace <diese Datei>"
        for f in "${FILES[@]}"; do
            cmp -s "$STAGE/upstream/$f" "$PROJECT_DIR/$COMPONENT_DIR/$f" && continue
            diff -u --strip-trailing-cr --label "a/$f" --label "b/$f" "$STAGE/upstream/$f" "$PROJECT_DIR/$COMPONENT_DIR/$f" || true
        done
    } > "$PATCH_FILE.new"
    if ! grep -q '^+++ b/' "$PATCH_FILE.new"; then
        rm -f "$PATCH_FILE.new"
        rmdir "$PATCH_DIR" 2>/dev/null || true
        echo "Keine Unterschiede zu Upstream: kein Patch nötig."
        echo "=== update-external.sh fertig ==="
        exit 0
    fi
    mv "$PATCH_FILE.new" "$PATCH_FILE"
    echo "Patch geschrieben: $PATCH_FILE"
    echo "Geänderte Dateien: $(sed -n 's#^+++ b/##p' "$PATCH_FILE" | sed 's/[[:space:]].*//' | tr '\n' ' ')"
    echo "=== update-external.sh fertig ==="
    exit 0
fi

# --- 3. Patches auf die frischen Upstream-Dateien anwenden ---
cp -r "$STAGE/upstream" "$STAGE/patched"
PATCH_OK=1
if [ -d "$PATCH_DIR" ]; then
    for p in "$PATCH_DIR"/*.patch; do
        [ -f "$p" ] || continue
        echo "Wende Patch an: $(basename "$p")"
        if (cd "$STAGE/patched" && git apply -p1 -C1 --ignore-whitespace "$p"); then
            echo "  ✓ passt"
        else
            echo "  ❌ Konflikt (siehe Meldung oben)"
            PATCH_OK=0
        fi
    done
fi

if [ $PATCH_OK -eq 0 ]; then
    rm -rf "$PROJECT_DIR/.upstream-new"
    cp -r "$STAGE/upstream" "$PROJECT_DIR/.upstream-new"
    echo ""
    echo "Die Patches passen nicht mehr auf die neuen Upstream-Dateien. Das Projekt wurde NICHT verändert."
    echo "Die frischen Upstream-Dateien liegen in .upstream-new/ . Vorgehen:"
    echo "  1. Die mit '// LBA:' markierten Stellen aus components/truma_inetbox in die neuen Dateien übernehmen"
    echo "     (die Patch-Datei zeigt, welche Stellen das sind), und die Dateien nach $COMPONENT_DIR kopieren."
    echo "  2. ./tools/update-external.sh --make-patch    (erzeugt patches/truma_observer_log.patch neu)"
    echo "  3. .upstream-new/ wieder löschen."
    exit 1
fi

# --- 4. Prüfen / übernehmen ---
CHANGED=()
for f in "${FILES[@]}"; do
    [ -f "$STAGE/patched/$f" ] || continue
    if [ ! -f "$PROJECT_DIR/$COMPONENT_DIR/$f" ] || ! cmp -s "$STAGE/patched/$f" "$PROJECT_DIR/$COMPONENT_DIR/$f"; then
        CHANGED+=("$f")
    fi
done

echo ""
if [ ${#CHANGED[@]} -eq 0 ]; then
    echo "Keine Änderungen: das Projekt entspricht Upstream + Patches."
else
    echo "Geänderte Dateien (${#CHANGED[@]}): ${CHANGED[*]}"
fi

if [ "$MODE" = "check" ]; then
    echo "=== update-external.sh fertig (nur geprüft, nichts geschrieben) ==="
    exit 0
fi

for f in "${CHANGED[@]}"; do
    cp "$STAGE/patched/$f" "$PROJECT_DIR/$COMPONENT_DIR/$f"
    echo "  ✓ $f aktualisiert"
done

# --- 5. UPSTREAM.md festhalten ---
SHA="$(curl -fsSL "https://api.github.com/repos/$GITHUB_REPO/commits/$BRANCH" 2>/dev/null | sed -n 's/^  "sha": "\([0-9a-f]*\)".*/\1/p' | head -1 || true)"
{
    echo "# Herkunft von components/truma_inetbox"
    echo ""
    echo "* Upstream: https://github.com/$GITHUB_REPO (Branch $BRANCH), Dateien aus \`$GITHUB_DIR\`"
    echo "* Stand: $(date +%Y-%m-%d)${SHA:+, Commit $SHA}"
    echo "* Aktualisieren: \`./tools/update-external.sh\` im Projektordner (lädt, wendet die Patches an, schreibt erst dann)"
    echo ""
    echo "## Eigene Änderungen (Patches)"
    echo ""
    if ls "$PATCH_DIR"/*.patch > /dev/null 2>&1; then
        for p in "$PATCH_DIR"/*.patch; do
            echo "* \`patches/$(basename "$p")\`: $(sed -n 's#^+++ b/##p' "$p" | sed 's/[[:space:]].*//' | tr '\n' ' ')"
        done
        echo ""
        echo "Die geänderten Stellen sind im Code mit \`// LBA:\` markiert. Alle anderen Upstream-Dateien sind unverändert."
    else
        echo "Keine. Alle Upstream-Dateien in diesem Ordner sind unverändert (es gibt keinen Ordner \`patches/\`)."
    fi
    echo "Bei Konflikten beim Aktualisieren: Hinweise am Anfang von \`tools/update-external.sh\`."
} > "$PROJECT_DIR/$COMPONENT_DIR/UPSTREAM.md"

echo ""
if git -C "$PROJECT_DIR" rev-parse --is-inside-work-tree > /dev/null 2>&1; then
    echo "=== Aktualisiert. Führe Git-Checks aus ==="
    echo ""
    echo "--- git status ---"
    git -C "$PROJECT_DIR" status "$COMPONENT_DIR"
    echo ""
    echo "--- git diff ---"
    git -C "$PROJECT_DIR" diff "$COMPONENT_DIR"
else
    echo "=== Aktualisiert. Kein Git-Repository gefunden, Git-Checks übersprungen. ==="
fi

echo ""
echo "=== update-external.sh fertig ==="
