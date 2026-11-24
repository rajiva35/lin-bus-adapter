#!/bin/bash
# Prüft, ob die Anleitungen die Konsolenmeldungen der jeweiligen Sprache zeigen (deutsch in *.md, englisch in *.en.md). Siehe docs/LANGUAGE.md.
exec python3 "$(dirname "$0")/check_doc_language.py" "$@"
