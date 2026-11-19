#!/bin/bash
# Prüft die Sprachtabellen (gleiche Texte, gleiche printf-Platzhalter, keine toten Einträge). Siehe docs/LANGUAGE.md.
exec python3 "$(dirname "$0")/check_texts.py" "$@"
