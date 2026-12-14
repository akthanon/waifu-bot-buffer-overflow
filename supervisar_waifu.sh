#!/usr/bin/env bash
# supervisar_waifu.sh — mantiene waifu_bot vivo en todo momento:
#
#   * Relanza el binario si muere: despues de un exploit exitoso el proceso
#     queda reemplazado por /bin/sh (execve) y al salir la sesion muere;
#     el supervisor lo relanza en ~1s.
#   * flock: garantiza una sola instancia del supervisor.
#   * Log en waifu_bot.log junto al binario.
#
# Arranque en reinicios: cron @reboot (sin root; lo instala
# setup_persistencia.sh):
#   @reboot /home/debian/buffer_overflow/supervisar_waifu.sh
set -u
DIR="$(cd "$(dirname "$0")" && pwd)"
LOCK="$DIR/.waifu_bot.lock"
LOG="$DIR/waifu_bot.log"

exec 200>"$LOCK"
if ! flock -n 200; then
    echo "ya hay un supervisor de waifu_bot corriendo; salgo" >&2
    exit 0
fi

echo "[$(date -Is)] supervisor iniciado (pid $$)" | tee -a "$LOG"
while true; do
    "$DIR/waifu_bot" >> "$LOG" 2>&1
    rc=$?
    echo "[$(date -Is)] waifu_bot salio (rc=$rc); relanzando en 1s" | tee -a "$LOG"
    sleep 1
done