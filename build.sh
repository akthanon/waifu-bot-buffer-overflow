#!/usr/bin/env bash
# build.sh — compila el binario vulnerable 32-bit explotable.
# Intenta estatico (portable a cualquier maquina i386/x86_64 sin librerias);
# si falla, cae a dinamico. Verifica las defensas apagadas al final.
set -euo pipefail
cd "$(dirname "$0")"

CXX="${CXX:-g++}"
FLAGS=(
    -O0 -g -m32 -Wall
    -fno-stack-protector          # sin canario
    -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
    -fno-pie -no-pie              # sin PIE: direcciones de codigo fijas
    -fcf-protection=none
    -fno-stack-clash-protection
    -z execstack                  # pila ejecutable
    -Wl,-z,norelro                # sin RELRO
)

if "$CXX" "${FLAGS[@]}" -static -o waifu_bot waifu_bot_shell.cpp 2>/tmp/waifu_build_static.err; then
    echo "[build] estatico OK"
else
    echo "[build] estatico no disponible, compilo dinamico:"
    tail -3 /tmp/waifu_build_static.err
    "$CXX" "${FLAGS[@]}" -o waifu_bot waifu_bot_shell.cpp
fi

echo "--- verificacion ---"
file waifu_bot
readelf -lW waifu_bot | grep GNU_STACK || true
readelf -hW waifu_bot | grep -E 'Type:' || true

echo "--- sincronizar constantes del exploit con el binario ---"
python3 sync_offsets.py

echo "[build] listo: $(pwd)/waifu_bot"