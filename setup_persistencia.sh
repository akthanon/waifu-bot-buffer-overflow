#!/usr/bin/env bash
# setup_persistencia.sh — instala el arranque automatico SIN root.
#
# Añade (o refresca) la entrada @reboot al crontab del usuario debian, que
# lanza supervisar_waifu.sh en cada reinicio. Tambien deja el supervisor
# corriendo AHORA MISMO en segundo plano.
#
# Es idempotente: ejecutarlo varias veces no duplica entradas.
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
CRON_LINE="$DIR/supervisar_waifu.sh"
MARKER="# waifu-bot-vulnerable"

chmod +x "$DIR/supervisar_waifu.sh" "$DIR/waifu_bot"

# --- 1) entrada @reboot en el crontab del usuario -------------------------
tmp="$(mktemp)"
crontab -l 2>/dev/null | grep -v -F "$MARKER" > "$tmp" || true
echo "@reboot $CRON_LINE $MARKER" >> "$tmp"
crontab "$tmp"
rm -f "$tmp"
echo "[ok] crontab actualizado:"
crontab -l | grep -F "$MARKER"

# --- 2) arrancar el supervisor ya (si no hay ninguno) ---------------------
if pgrep -f "$DIR/supervisar_waifu.sh" >/dev/null; then
    echo "[ok] supervisor ya en marcha"
else
    nohup "$DIR/supervisar_waifu.sh" >/dev/null 2>&1 &
    disown
    echo "[ok] supervisor lanzado en segundo plano"
fi

sleep 1
pgrep -af waifu_bot | grep -v grep || { echo "[!] waifu_bot no aparece en ps"; exit 1; }
echo "[ok] persistencia activa (sobrevive reinicios via cron @reboot)"