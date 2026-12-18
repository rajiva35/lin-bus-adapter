#!/bin/bash
# Prüft, dass jede main/*.cpp in main/CMakeLists.txt steht (und umgekehrt jede dort genannte Datei existiert). Ein fehlender Eintrag fällt weder im Host-Test
# noch im Syntaxcheck auf, sondern erst als „undefined reference“ beim Linken des ESP-IDF-Builds.
cd "$(dirname "$0")/.." || exit 1
RC=0
for f in main/*.cpp; do
  b=$(basename "$f")
  if ! grep -q "\"$b\"" main/CMakeLists.txt; then
    echo "FEHLER: $b fehlt in main/CMakeLists.txt (SRCS)"; RC=1
  fi
done
for b in $(grep -o '"[A-Za-z0-9_]*\.cpp"' main/CMakeLists.txt | tr -d '"'); do
  [ -f "main/$b" ] || { echo "FEHLER: main/CMakeLists.txt nennt $b, die Datei gibt es nicht"; RC=1; }
done
[ $RC = 0 ] && echo "check_cmake_sources: ok ($(ls main/*.cpp | wc -l) Dateien in main/CMakeLists.txt)"
exit $RC
