#!/usr/bin/env bash
set -euo pipefail

# Termi-Rex uninstaller for macOS & Linux
CYAN='\033[1;36m'
GREEN='\033[1;32m'
YELLOW='\033[1;33m'
RESET='\033[0m'

INSTALL_DIR="${TERMI_REX_INSTALL_DIR:-${HOME}/.local/share/termi-rex/app}"
BIN_PATH="${TERMI_REX_BIN_DIR:-${HOME}/.local/bin}/termi-rex"
DATA_DIR="${TERMI_REX_DATA_DIR:-${HOME}/.local/share/termi-rex}"
CONFIG_DIR="${XDG_CONFIG_HOME:-${HOME}/.config}/termi-rex"

TTY_IN=""
if [[ -t 0 ]]; then
    TTY_IN="/dev/stdin"
elif [[ -r /dev/tty ]]; then
    TTY_IN="/dev/tty"
fi

confirm() {
    local prompt="$1"
    local ans="n"
    if [[ -n "$TTY_IN" ]]; then
        printf "%b" "${CYAN}›${RESET} ${prompt} [${YELLOW}y/N${RESET}]: " >/dev/tty 2>/dev/null || \
        printf "%b" "${CYAN}›${RESET} ${prompt} [${YELLOW}y/N${RESET}]: "
        IFS= read -r ans <"$TTY_IN" || ans="n"
    fi
    [[ "$ans" =~ ^[Yy]$ ]]
}

if [[ -L "$BIN_PATH" || -f "$BIN_PATH" ]]; then
    rm -f "$BIN_PATH"
    echo -e "${GREEN}✓ Removed ${BIN_PATH}${RESET}"
fi

if [[ -d "$INSTALL_DIR" ]]; then
    rm -rf "$INSTALL_DIR"
    echo -e "${GREEN}✓ Removed ${INSTALL_DIR}${RESET}"
fi

if [[ -d "$CONFIG_DIR" ]] && confirm "Delete your config (${CONFIG_DIR})?"; then
    rm -rf "$CONFIG_DIR"
    echo -e "${GREEN}✓ Removed ${CONFIG_DIR}${RESET}"
fi

if [[ -f "${DATA_DIR}/notes.db" ]] && confirm "Delete your saved notes (${DATA_DIR}/notes.db)?"; then
    rm -f "${DATA_DIR}/notes.db" "${DATA_DIR}/notes.db-wal" "${DATA_DIR}/notes.db-shm"
    rmdir "$DATA_DIR" 2>/dev/null || true
    echo -e "${GREEN}✓ Removed notes database${RESET}"
fi

echo -e "${GREEN}✓ Termi-Rex uninstalled.${RESET}"
