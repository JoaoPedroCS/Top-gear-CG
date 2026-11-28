#!/bin/sh
# Abre o Top Gear (player standalone) diretamente no navegador padrão.
DIR="$(cd "$(dirname "$0")" && pwd)"
FILE="$DIR/dist/topgear.html"
if [ ! -f "$FILE" ]; then
    echo "Arquivo $FILE não encontrado. Rode: python3 scripts/build.py"
    exit 1
fi
echo "Abrindo $FILE ..."
xdg-open "$FILE" >/dev/null 2>&1 || google-chrome "$FILE" >/dev/null 2>&1 &
